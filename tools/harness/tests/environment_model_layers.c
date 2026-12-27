#include "harness.h"
enum { GL_ARRAY_BUFFER, GL_ELEMENT_ARRAY_BUFFER, GL_TRIANGLES, GL_UNSIGNED_SHORT, GL_FLOAT, GL_FALSE,
    GL_NO_ERROR = 0, GL_TEXTURE0 = 100, GL_TEXTURE9 = 109, GL_TEXTURE_2D = 50, GL_FRAMEBUFFER, GL_DEPTH_BUFFER_BIT };
#include "caster_gl.h"
/* Reads each record as the layered vertex shader does (LAYERED_POSITION). */
static int unit, texture, used_program, target, viewport, state_set, alpha_sampler=7;
static int glGetError(void) { int error=caster_gl_error; caster_gl_error=0; return error; }
static void platform_log(const char *format,...) {}
static void glActiveTexture(int value) { unit=value-GL_TEXTURE0; }
static void glBindTexture(GLenum t,GLuint value) {
    if(t==GL_TEXTURE_2D) { CHECK(unit==9,"masks are bound where they are sampled");texture=value; }
}
static void glBindSampler(int slot,int sampler) { CHECK(slot==9 && sampler==alpha_sampler,"the masks' sampler"); }
static void glBindVertexArray(GLuint value) {}
static void glDeleteTextures(int n,const GLuint *id) {}
static void glUseProgram(GLuint value) { used_program=value; }
static int glGetUniformLocation(GLuint program,const char *name) { return 0; }
static void glUniform1i(int location,int value) {}
static void glUniform2f(int location,float value,float amount) {}
static void glUniform4fv(int location,int count,const float *p) {}
static void glBindFramebuffer(GLenum t,GLuint value) { target=value; }
static void glViewport(int x,int y,int w,int h) { viewport=w; }
static void glClear(int bits);
static struct { int size, window; GLuint framebuffer; float frames[32], radius; } environment_model={1024,1,900};
static struct { int order[1024]; } environment;
static int layered_resources(void);
static void environment_depth_state(void) { state_set=1; }
static int environment_order_casters(void);
#include "under_test.inc"

enum { LAYERS = 2 * MODEL_MAPS, OPAQUE = 501, CUTOUT = 502 };
struct expected { int mesh,nodes;GLuint alpha;float camouflage,uv[8],first,last,frame,radius; };
static struct expected expected[LAYERS][SUN_DRAWS];
static int expected_count[LAYERS], drawn_count[LAYERS], cleared[LAYERS], works=1, layered_multi_draws;
static int layered_resources(void) { layered.opaque=OPAQUE;layered.cutout=CUTOUT;return works; }
/* the solid ones first, last to first */
static int environment_order_casters(void)
{
    int i,n=0;
    for(i=draw_count-1;i>=0;i--) if(!draws[i].alpha && draws[i].camouflage==0.f) environment.order[n++]=i;
    int solid=n;
    if(!solid) return 0;
    for(i=0;i<draw_count;i++) if(draws[i].alpha || draws[i].camouflage!=0.f) environment.order[n++]=i;
    return solid;
}
static void glClear(int bits)
{
    int layer=target-1000;
    CHECK(state_set && layer>=0 && layer<LAYERS,"a map is cleared through its own framebuffer");
    CHECK(drawn_count[layer]==expected_count[layer] || !cleared[layer],"a map is not cleared before it is complete");
    cleared[layer]++;
    drawn_count[layer]=0;
}
static void caster_drawn(const struct caster_gl_command *command,const float *record)
{
    int pose=(int)record[8], frame=(int)record[9], layer, i;
    const float *matrix=caster_gl_read(frame), *map=caster_gl_read(frame+1);
    layer=(int)map[1];
    CHECK(target==900 && viewport==1024 && cleared[layer],"draws go to the cleared array");
    /* any order within a map: only the nearest depth stays */
    for(i=0;i<expected_count[layer];i++) {
        const struct expected *e=&expected[layer][i];
        const struct shadow_mesh *mesh=&meshes[e->mesh];
        if(e->mesh<0 || e->first!=caster_gl_matrix(pose)[0]) continue;
        caster_gl_read(pose);
        CHECK(caster_gl_read(pose+e->nodes-1)[15]==e->last,"its whole pose");
        CHECK(command->count==(GLuint)mesh->count && command->first_index==(GLuint)mesh->first_index && command->first_vertex==mesh->first_vertex,"its mesh");
        CHECK(matrix[12]==e->frame && map[0]==e->radius,"its map's frame");
        CHECK((record[10]!=0)==(e->alpha!=0) && record[11]==e->camouflage,"its coverage");
        CHECK(!e->alpha || (texture==(int)e->alpha && !memcmp(record,e->uv,32)),"its mask and coordinates");
        CHECK(used_program==(e->alpha || e->camouflage!=0.f ? CUTOUT : OPAQUE),"its program");
        expected[layer][i].mesh=-1-e->mesh;
        drawn_count[layer]++;
        return;
    }
    CHECK(0,"layer %d: a draw it was not given, or drawn twice",layer);
}

static float serial;
static struct model_map *map(int pair)
{
    for(int i=0;i<2;i++) model_maps[pair].framebuffer[i]=1000+2*pair+i;
    return &model_maps[pair];
}
static void family(int count,int nodes,unsigned random)
{
    pose_count=casters.uploaded=0;
    draw_count=count;
    for(int i=0;i<count;i++) {
        int kind=(random>>(i%16))&3;
        draws[i].nodes=nodes;draws[i].mesh=i%4;
        draws[i].alpha=kind==1 ? 20+i%3 : 0;
        draws[i].camouflage=kind==2 ? .25f : 0.f;
        draws[i].uv_transform[3]=(float)i;
        draws[i].pose=pose_count;
        poses[pose_count][0]=++serial;poses[pose_count+nodes-1][15]=-serial;
        if(nodes==1) poses[pose_count][15]=-serial;
        pose_count+=nodes;
    }
}
static void finish(void)
{
    layered_flush();
    for(int i=0;i<LAYERS;i++) CHECK(drawn_count[i]==expected_count[i],"map %d has all its draws: %d of %d",i,drawn_count[i],expected_count[i]);
}
static void add(int pair,int mask)
{
    environment_model.radius=1.f+pair;
    environment_model.frames[12]=serial+.25f;environment_model.frames[28]=serial+.5f;
    for(int view=0;view<2;view++) if(mask&(1<<view)) {
        int layer=2*pair+view;
        /* what the map was given before must be drawn by the time it is given more */
        if(map(pair)->prepared!=(unsigned long)environment_model.window) {
            expected_count[layer]=drawn_count[layer]=cleared[layer]=0;
            for(int i=0;i<draw_count;i++) {
                struct expected *e=&expected[layer][expected_count[layer]++];
                e->mesh=draws[i].mesh;e->nodes=draws[i].nodes;e->alpha=draws[i].alpha;e->camouflage=draws[i].camouflage;
                memcpy(e->uv,draws[i].uv_transform,32);
                e->first=draw_pose(i)[0];e->last=poses[draws[i].pose+draws[i].nodes-1][15];
                e->frame=environment_model.frames[12+16*view];e->radius=environment_model.radius;
            }
        }
    }
    CHECK(layered_add(map(pair),mask),"family of pair %d is queued",pair);
    map(pair)->prepared=environment_model.window;
}

static void check_state(void)
{
    family(6,2,0x1b1);
    works=0;CHECK(!layered_add(map(0),3) && !layered.count,"without the extension nothing is queued");works=1;
    add(0,3);family(5,1,0x6c);add(1,1);family(3,3,0);add(5,2);
    CHECK(!caster_gl_draws,"nothing is drawn before the last family");
    finish();
    CHECK(cleared[0]==1 && cleared[1]==1 && cleared[2]==1 && !cleared[3] && !cleared[10] && cleared[11]==1,"only the maps drawn are cleared");
    CHECK(caster_gl_multi_draws<=5,"one draw for the solid ones, one a mask: %d",caster_gl_multi_draws);
    CHECK(!layered.count && !layered.target_count,"the queue is empty");
    state_set=0;layered_flush();CHECK(!state_set,"an empty queue leaves the driver alone");
}
/* A family drawn again for another light: its first maps are complete first. */
static void check_repeat(void)
{
    environment_model.window++;
    family(4,1,0);add(3,1);
    family(4,1,0);
    CHECK(layered_add(map(3),1) && drawn_count[6]==4,"layer 6 was drawn twice into the same map");
    layered.count=layered.target_count=0;expected_count[6]=drawn_count[6]=0;
}
/* Windows of all sizes, with a card that is as late as it may be. */
static void check_streams(void)
{
    unsigned random=1;
    for(int round=0;round<300;round++) {
        int families=1+round%MODEL_MAPS;
        memset(expected_count,0,sizeof(expected_count));memset(drawn_count,0,sizeof(drawn_count));memset(cleared,0,sizeof(cleared));
        environment_model.window++;
        for(int i=0;i<families;i++) {
            random=random*1103515245+12345;
            family(round%100==99 ? SHADOW_DRAWS : 1+(random>>16)%24,round%100==99 ? SHADOW_NODES : 1+(random>>20)%SHADOW_NODES,random>>8);
            add(i,1+(random>>12)%3);
        }
        finish();
    }
    CHECK(caster_gl_waits>10,"sections are written again");
    caster_gl_finish();
}
int main(void)
{
    CHECK(create_casters(),"casters");
    for(mesh_count=0;mesh_count<4;mesh_count++) {
        meshes[mesh_count].count=3+mesh_count;meshes[mesh_count].first_index=10*mesh_count;meshes[mesh_count].first_vertex=100*mesh_count;
    }
    check_state();
    check_repeat();
    check_streams();
    family(SUN_DRAWS,SHADOW_NODES,0);
    CHECK(!layered_add(map(0),3) && !layered.count,"a family too large for a section has passes of its own");
    return 0;
}
