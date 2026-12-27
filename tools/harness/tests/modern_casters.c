#include "harness.h"
enum { GL_ARRAY_BUFFER, GL_ELEMENT_ARRAY_BUFFER, GL_TRIANGLES, GL_UNSIGNED_SHORT, GL_FLOAT, GL_FALSE,
    GL_NO_ERROR = 0, GL_TEXTURE0 = 100, GL_TEXTURE_2D = 50 };
#include "caster_gl.h"
static int unit, texture, tested, pose_unit_bound, sampler_units[2];
static float fade, transform[8];
static int glGetError(void) { int error=caster_gl_error; caster_gl_error=0; return error; }
static void platform_log(const char *format,...) {}
static void glActiveTexture(int value) { unit=value-GL_TEXTURE0; }
static void glBindTexture(GLenum target,GLuint value) {
    if(target==GL_TEXTURE_BUFFER) { CHECK(unit==16,"poses have a unit of their own"); pose_unit_bound=value==400; }
    else { CHECK(unit==9,"masks are bound where they are sampled"); texture=value; }
}
static void glBindVertexArray(GLuint value) {}
static void glDeleteTextures(int n,const GLuint *id) {}
static void glUseProgram(GLuint value) {}
static int glGetUniformLocation(GLuint program,const char *name) { return !strcmp(name,"alpha_map") ? 0 : 1; }
static void glUniform1i(int location,int value) { sampler_units[location]=value; }
static void glUniform2f(int location,float value,float amount) { CHECK(location==2,"coverage");tested=(int)value;fade=amount; }
static void glUniform4fv(int location,int count,const float *p) { CHECK(location==1,"texture coordinates");memcpy(transform,p,32); }
#include "under_test.inc"

static int expected[SUN_DRAWS], expected_count, next_expected, cutouts;
static void caster_drawn(const struct caster_gl_command *command,const float *pose)
{
    int draw=expected[next_expected++];
    const struct shadow_mesh *mesh=&meshes[draws[draw].mesh];
    CHECK(next_expected<=expected_count,"no draw is sent twice");
    CHECK(command->count==(GLuint)mesh->count && command->first_index==(GLuint)mesh->first_index &&
          command->first_vertex==mesh->first_vertex,"the mesh of draw %d, in the order of submission",draw);
    CHECK(!memcmp(pose,draw_pose(draw),draws[draw].nodes*64),"its whole pose");
    if(!cutouts) return;
    CHECK(tested==!!draws[draw].alpha && fade==draws[draw].camouflage,"its coverage");
    CHECK(!tested || (texture==(int)draws[draw].alpha && !memcmp(transform,draws[draw].uv_transform,32)),"its mask and coordinates");
}

static void check_creation(void)
{
    caster_gl_texels=65536;
    CHECK(!create_casters() && !caster_gl_live,"a texture too small for the poses is refused");
    caster_gl_texels=1<<27;caster_gl_no_memory=1;
    CHECK(!create_casters() && !caster_gl_live && !casters.array,"a failed mapping leaves nothing behind");
    caster_gl_no_memory=caster_gl_error=0;
    CHECK(create_casters() && create_casters() && caster_gl_live==3,"and may be tried again, once");
    set_caster_samplers(1);
    CHECK(sampler_units[0]==9 && sampler_units[1]==16,"both samplers of a caster have their units");
    for(int i=0;i<POSE_STREAM;i++)
        CHECK(((int *)caster_gl_buffers[casters.sequence].data)[i]==i,"instance %d reads pose %d",i,i);
}

static struct modern_shadow_vertex vertices[65536];
static unsigned short indices[90000];
static void make(int seed,int vertex_count,int index_count)
{
    for(int i=0;i<vertex_count;i++) { vertices[i].position[0]=(float)(seed+i);vertices[i].uv[1]=(float)(seed-i); }
    for(int i=0;i<index_count;i++) indices[i]=(unsigned short)((seed+i)%vertex_count);
}
static int append(int seed,int vertex_count,int index_count)
{
    make(seed,vertex_count,index_count);
    return append_caster_mesh(&meshes[mesh_count],vertices,vertex_count,indices,index_count);
}
static void check_mesh(int mesh,int seed,int vertex_count,int index_count)
{
    make(seed,vertex_count,index_count);
    CHECK(!memcmp(caster_gl_buffers[casters.vertices.buffer].data+meshes[mesh].first_vertex*sizeof(vertices[0]),vertices,
                  vertex_count*sizeof(vertices[0])),"vertices of mesh %d",mesh);
    CHECK(!memcmp(caster_gl_buffers[casters.indices.buffer].data+meshes[mesh].first_index*2,indices,index_count*2),
          "indices of mesh %d",mesh);
}
static void check_meshes(void)
{
    static const int sizes[4][2]={{60000,90000},{9000,300},{65536,60000},{4,6}};
    caster_gl_no_memory=1;
    CHECK(!append(5,30,60) && !caster_gl_attributes[0].buffer,"no buffer, no mesh, nothing to point at");
    caster_gl_no_memory=caster_gl_error=0;
    for(;mesh_count<4;mesh_count++) {
        caster_gl_error=1;  /* an earlier call's, not this mesh's */
        CHECK(append(1000*mesh_count,sizes[mesh_count][0],sizes[mesh_count][1]),"mesh %d is kept",mesh_count);
        meshes[mesh_count].count=sizes[mesh_count][1];
    }
    for(int i=0;i<4;i++) check_mesh(i,1000*i,sizes[i][0],sizes[i][1]);
    CHECK(caster_gl_live==5,"a buffer that was outgrown is released");
    /* neither buffer has room and no memory is left */
    int vertex_room=casters.vertices.capacity, index_room=casters.indices.capacity;
    caster_gl_no_memory=1;
    casters.vertices.capacity=casters.vertices.count;
    CHECK(!append(7,3,3) && caster_gl_live==5,"a mesh that finds no room for its vertices is refused");
    casters.vertices.capacity=vertex_room;casters.indices.capacity=casters.indices.count;
    CHECK(!append(7,3,3) && caster_gl_live==5,"nor does one without room for its indices leave a buffer behind");
    casters.indices.capacity=index_room;
    caster_gl_no_memory=caster_gl_error=0;
    for(int i=0;i<4;i++) {
        check_mesh(i,1000*i,sizes[i][0],sizes[i][1]);
        CHECK(caster_gl_attributes[i].buffer==(int)casters.vertices.buffer &&
              caster_gl_attributes[i].stride==sizeof(struct modern_shadow_vertex),"attribute %d reads the buffer in use",i);
    }
    CHECK(caster_gl_elements==(int)casters.indices.buffer,"so do the indices");
}

static void pose_draw(int i,int nodes,float value)
{
    draws[i].nodes=nodes;draws[i].pose=pose_count;
    for(int j=0;j<nodes*16;j++) poses[pose_count][j]=value+j;
    pose_count+=nodes;
}
static void check_state(void)
{
    int previous=-1,i;
    pose_count=casters.uploaded=0;
    for(i=0;i<8;i++) {
        pose_draw(i,i<3?1:2,100.f*i);
        draws[i].mesh=i%4;
        draws[i].alpha=(i==0 || i==4) ? 0 : (i==3 ? 30 : 20);
        draws[i].uv_transform[5]=i>=3 ? 4.f : 2.f;
        draws[i].camouflage=i==2 ? .25f : 0.f;
        expected[i]=i;
    }
    expected_count=8;next_expected=cutouts=0;
    bind_casters();
    CHECK(pose_unit_bound,"the poses are bound");
    for(i=0;i<8;i++) queue_caster(i,0,meshes[draws[i].mesh].count);
    flush_casters();flush_casters();
    CHECK(next_expected==8 && caster_gl_multi_draws==1,"solid casters are one draw");
    /* another pass over the same queue */
    i=casters.poses.next;bind_casters();
    CHECK(casters.poses.next==i,"which is not uploaded again");
    next_expected=caster_gl_multi_draws=0;cutouts=1;
    glActiveTexture(GL_TEXTURE0+9);
    for(i=0;i<8;i++) { bind_cutout(i,&previous,1,2);queue_caster(i,0,meshes[draws[i].mesh].count); }
    flush_casters();
    CHECK(next_expected==8 && caster_gl_multi_draws==6,"a cutout is sent apart only when its state changed, not %d times",caster_gl_multi_draws);
    cutouts=0;
}

/* Thousands of queues of all sizes, with a card that is as late as it may be. */
static void check_streams(void)
{
    unsigned random=1;
    for(int round=0;round<3000;round++) {
        int count,passes;
        random=random*1103515245+12345;
        count=round%50==7 ? SUN_DRAWS : 1+(random>>16)%40;
        passes=1+(random>>8)%4;
        pose_count=casters.uploaded=0;
        for(int i=0;i<count;i++) {
            pose_draw(i,round%50==7 ? SHADOW_NODES : 1+(random>>20)%SHADOW_NODES,(float)(round*1000+i));
            draws[i].mesh=i%4;expected[i]=i;
        }
        expected_count=count;
        while(passes--) {
            next_expected=0;bind_casters();
            for(int i=0;i<count;i++) queue_caster(i,0,meshes[draws[i].mesh].count);
            flush_casters();
            CHECK(next_expected==count,"every caster of round %d is drawn",round);
        }
    }
    CHECK(caster_gl_waits>10 && caster_gl_fences<=2*STREAM_SECTIONS,"sections are written again, each behind one fence");
    caster_gl_finish();
}

int main(void)
{
    check_creation();
    check_meshes();
    check_state();
    check_streams();
    dispose_casters();
    CHECK(!caster_gl_live && !caster_gl_fences && !casters.array,"everything is released");
    return 0;
}
