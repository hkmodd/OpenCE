#include <math.h>
#include "harness.h"
#define SHADOW_DRAWS 256
#define SUN_DRAWS (2 * SHADOW_DRAWS)
#define GL_FALSE 0
typedef unsigned GLuint;
typedef int GLint;
typedef unsigned GLenum;
enum { GL_TEXTURE9, GL_TEXTURE_2D, GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT,
 GL_FLOAT, GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER, GL_NEAREST,
 GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE, GL_FRAMEBUFFER,
 GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT, GL_NONE, GL_FRAMEBUFFER_COMPLETE, GL_NO_ERROR,
 GL_UPPER_LEFT, GL_ZERO_TO_ONE, GL_TEXTURE8, GL_TEXTURE_2D_ARRAY, GL_R32F, GL_RED, GL_MAX_TEXTURE_SIZE, GL_MAX_VIEWPORT_DIMS };
static int sun_detail_caster, sun_detail_in_batch;
static int drawing, environment_drawing, draw_count, failed, ready=1, scale=8;
static int deletion_calls, error_queries, next_error = GL_NO_ERROR;
static int allocations, deletions, checks, attachments, depth_calls, handoffs, fail_fbo, fail_draw;
static unsigned program=1, next_id=10;
static int fail_at_check;
static int max_dimension=32768, atlas_width, atlas_height;
static void glGetIntegerv(GLenum token, GLint *value) {
    value[0]=max_dimension;
    if(token==GL_MAX_VIEWPORT_DIMS)value[1]=max_dimension;
}
#define platform_log(...) ((void)0)
static GLuint targets[2], last_target;
static int target_changes;
static int xgpu_gl_ready(void) { return ready; }
static float halo_shadow_resolution_scale(void) { return (float)scale; }
static void xgpu_gl_end_external_pass(void) { handoffs++; }
static void glDeleteTextures(int n, const GLuint *v) { deletion_calls++;while(n--) if(v[n]) deletions++; }
static void glDeleteFramebuffers(int n, const GLuint *v) { deletion_calls++;while(n--) if(v[n]) deletions++; }
static void glDeleteProgram(GLuint p) {}
static void glGenTextures(int n, GLuint *v) { while(n--) {v[n]=next_id++;allocations++;} }
static void glGenFramebuffers(int n, GLuint *v) { while(n--) {v[n]=next_id++;allocations++;} }
static int spot_binds, flash_slot, flash_mask, projector_mask, xgpu_reversed_depth;
static GLuint spot_texture;
static int modern_spot_flash_slot(int slot) { return slot==flash_slot; }
static void glUniform1i(int location,int value) { if(location==12) flash_mask=value; if(location==13) projector_mask=value; }
static void glUniform4fv(int location,int n,const float *v) {}
static void glUniformMatrix4fv(int location,int n,int transpose,const float *v) {}
static int submissions;
static GLuint sun_texture, submitted_sun;
static void glFlush(void) { submissions++; submitted_sun=sun_texture; }
static void glBindTextures(int unit,int n,const GLuint *tex) {
 if(unit==15 && n==1) sun_texture=*tex;
 if(unit==13) { spot_binds++;spot_texture=*tex; }
}
static void glBindSampler(int unit,GLuint sampler) {}
static void glActiveTexture(GLenum t) {}
static void glBindTexture(GLenum t,GLuint v) {}
static void glTexImage2D(GLenum t,int l,int f,int w,int h,int b,GLenum e,GLenum s,const void *p) {
    atlas_width=w; atlas_height=h;
    if(w>max_dimension || h>max_dimension) next_error=GL_NO_ERROR+1;
}
static void glTexParameteri(GLenum t,GLenum p,int v) {}
static void glBindFramebuffer(GLenum t,GLuint v) {}
static void glFramebufferTexture2D(GLenum t,GLenum a,GLenum d,GLuint v,int l) { attachments++; }
static void glDrawBuffers(int n,const GLenum *p) {}
static void glReadBuffer(GLenum b) {}
static int glCheckFramebufferStatus(GLenum t) { checks++;return fail_fbo || checks==fail_at_check ? -1:GL_FRAMEBUFFER_COMPLETE; }
static int glGetError(void) { int error=next_error; next_error=GL_NO_ERROR; error_queries++; return error; }
static void glClipControl(GLenum a,GLenum b) {}
static int environment_resources(void);
static int environment_draw_depth(GLuint target) {
 if(last_target!=target) target_changes++;
 last_target=targets[depth_calls++%2]=target;
 return !fail_draw;
}
#define SHADOW_NODES 64
#define COMMAND_SECTION 4096
struct caster_command { int unused; };
/* a stand-in for the video memory: what each layer's framebuffer is attached to */
static int memory_layers=1000, array_layers, array_copies, copied_layers, whole_attachments;
static void glTexStorage3D(GLenum t,int levels,GLenum f,int w,int h,int layers) {
    array_layers=layers;atlas_width=w;
    if(layers>memory_layers) next_error=GL_NO_ERROR+1;
}
static void glFramebufferTexture(GLenum t,GLenum a,GLuint v,int l) { whole_attachments++; }
static void glFramebufferTextureLayer(GLenum t,GLenum a,GLuint v,int l,int layer) {
    CHECK(layer<array_layers,"a layer that exists");attachments++;
}
static void glCopyImageSubData(GLuint from,GLenum a,int l,int x,int y,int z,GLuint to,GLenum b,int m,int u,int v,int w,int width,int height,int depth) {
    CHECK(from && to && from!=to && width==atlas_width && depth<array_layers,"the old array into a larger one");
    array_copies++;copied_layers=depth;
}
/* The layered pass has a test of its own (environment_model_layers.c). */
static int layered_works, layered_queued, layered_passes;
struct model_map;
static int layered_add(const struct model_map *map,int mask);
static void layered_flush(void);
static unsigned long xgpu_texture_lookup_serial(void) { return 5; }
static struct { unsigned alpha; float camouflage; int mesh,nodes,sun_detail,pose; unsigned long opacity_serial, revision;
    float uv_transform[8]; } draws[SUN_DRAWS];
static float poses[2][16];
static const float *draw_pose(int draw) { return poses[draws[draw].pose]; }
static void order_sun_casters(int *order,int count,const float *frame) {
 CHECK(count>1 && count<=draw_count,"order only the posed solid prefix");
}
#include "under_test.inc"
static int layered_add(const struct model_map *map,int mask) {
    if(!layered_works) return 0;
    layered.count+=draw_count;layered_queued++;
    return 1;
}
static void layered_flush(void) { if(layered.count) layered_passes++;layered.count=0; }
static int environment_resources(void) { environment.caster=1;environment.size=128*scale;return 1; }
/* one family's maps in a window; how many depth passes it took */
static int model_family(long owner, float x, int mask)
{
 float frames[32]={0};
 int before=depth_calls;
 frames[12]=x;
 CHECK(modern_environment_model_begin(owner,frames,2,0),"family begins");
 draw_count=2;
 draws[0].nodes=draws[1].nodes=1;draws[0].mesh=1;draws[1].mesh=2;draws[1].pose=1;
 modern_environment_model_end(1,mask);
 CHECK(!drawing && !environment_drawing,"the pass ends, drawn or not");
 return depth_calls-before;
}
static void model_reuse(void)
{
 int i,passes;
 int first;
 modern_environment_dispose();
 memset(draws,0,sizeof(draws));
 scale=8;ready=1;
 CHECK(model_family(1,0,3)==2,"a family's first maps are drawn");
 first=environment_model.pair;
 CHECK(model_family(2,5,3)==2 && environment_model.pair!=first,"another family has its own maps");
 modern_environment_window();
 CHECK(!model_family(1,0,3) && environment_model.pair==first &&
       modern_environment_model_active(),"an unchanged family is not drawn again in the next frame");
 CHECK(!model_family(2,5,3) && environment_model.pair!=first,"nor is the other");
 CHECK(environment_model.frames[12]==5,"the receivers get the family's own projection");

 /* all that the depth depends on */
 poses[1][12]=1;
 CHECK(model_family(1,0,3)==2 && environment_model.pair==first,"a moved bone draws the family's own maps again");
 CHECK(!model_family(1,0,3),"and only once");
 CHECK(model_family(1,1,3)==2,"a new projection is drawn");
 CHECK(model_family(1,1,1)==1,"another set of lights is drawn");
 draws[0].camouflage=.5f;
 CHECK(model_family(1,1,3)==2,"a fading model is drawn");
 draws[0].camouflage=0;
 draws[0].alpha=40;draws[0].revision=9;
 CHECK(model_family(1,1,3)==2 && !model_family(1,1,3),"a cutout whose pixels are known is kept");
 draws[0].uv_transform[3]=.25f;
 CHECK(model_family(1,1,3)==2,"a scrolled cutout is drawn");
 draws[0].revision=10;
 CHECK(model_family(1,1,3)==2,"new pixels under the same texture name are drawn");
 draws[0].revision=0;
 CHECK(model_family(1,1,3)==2 && model_family(1,1,3)==2,"a cutout of unknown pixels is always drawn");
 draws[0].alpha=0;
 CHECK(model_family(1,1,3)==2 && !model_family(1,1,3),"depth to keep");
 environment_model_forget();
 CHECK(model_family(1,1,3)==2,"another map's meshes never meet the old keys");
 fail_draw=1;poses[1][12]=2;model_family(1,1,3);fail_draw=0;
 CHECK(!modern_environment_model_active() && model_family(1,1,3)==2,"a failed depth pass is not kept");
 {
  /* a large family: its parts share a pose, which the key holds once */
  static unsigned int key[MODEL_KEY_WORDS], other[MODEL_KEY_WORDS];
  int words;
  for(i=0;i<500;i++) { memset(&draws[i],0,sizeof(draws[i]));draws[i].nodes=2;draws[i].mesh=i+1; }
  draw_count=500;words=environment_model_key(3,key);
  CHECK(words>0,"a family of many parts has a key");
  poses[1][12]+=1;CHECK(environment_model_key(3,other)==words && memcmp(key,other,words*4),"with every bone of the pose");
  poses[1][12]-=1;CHECK(environment_model_key(3,other)==words && !memcmp(key,other,words*4),"and nothing else");
  draws[1].nodes=1;draws[1].pose=1;draw_count=2;
  words=environment_model_key(3,key);poses[1][13]+=1;
  CHECK(environment_model_key(3,other)==words && memcmp(key,other,words*4),"a part with a pose of its own has it in the key");
  poses[1][13]-=1;memset(draws,0,sizeof(draws));
 }
 next_error=GL_NO_ERROR+1;
 CHECK((environment_model_release(),environment_model.allocated)==0 && model_family(1,1,3)==2 && environment_model.allocated==4,
       "an earlier call's error is not the allocation's");

 /* more families than maps: the ones that fit stay */
 modern_environment_dispose();
 scale=16;
 for(i=0;i<12;i++) model_family(i,i,3);
 CHECK(environment_model.allocated==8,"the memory limit holds");
 for(i=passes=0;i<12*50;i++) {
    if(i%12==0) modern_environment_window();
    passes+=model_family(i%12,i%12,3);
 }
 CHECK(passes<=2*5*50,"with 8 pairs for 12 families, 7 are kept every frame for as long as they stay in view");
 for(i=0;i<=MODEL_MAP_RECENT;i++) modern_environment_window();
 for(i=0;i<8;i++) model_family(100+i,i+.5f,3);
 modern_environment_window();
 for(i=passes=0;i<8;i++) passes+=model_family(100+i,i+.5f,3);
 CHECK(!passes,"families gone from view give their maps up");

 /* the array grows, and keeps the maps there are */
 modern_environment_dispose();
 scale=8;array_copies=0;
 for(i=0;i<4;i++) model_family(i,i,3);
 CHECK(environment_model.allocated==4 && !array_copies,"four pairs fit in the first array");
 model_family(4,4,3);
 CHECK(environment_model.allocated==8 && environment_model.pair==4 && array_copies==1 && copied_layers==8,"the fifth is in a larger one, with the four copied");
 for(i=passes=0;i<5;i++) passes+=model_family(i,i,3);
 CHECK(!passes,"where none is drawn again");
 for(i=5;i<48;i++) { modern_environment_window();model_family(i,i,3); }
 CHECK(environment_model.allocated==32 && array_layers==64,"256 MB of maps at the most");
 modern_environment_dispose();
 memory_layers=22;
 for(i=0;i<12;i++) model_family(i,i,3);
 for(i=passes=0;i<11;i++) passes+=model_family(i,i,3);
 CHECK(environment_model.allocated==11,"as many pairs as there is memory for, not %d",environment_model.allocated);
 memory_layers=1000;

 /* no memory for more: today's one pair */
 modern_environment_dispose();
 memory_layers=2;
 model_family(1,0,3);
 CHECK(model_family(2,1,3)==2 && modern_environment_model_active() && environment_model.allocated==1,"one pair serves every family");
 passes=allocations;
 CHECK(model_family(3,2,3)==2 && allocations==passes,"a failed allocation is not tried again");
 memory_layers=1000;
 memset(draws,0,sizeof(draws));
}
/* the family drawn with its object, from the maps drawn ahead if they fit */
static int model_object(long owner, float x, float radius, int mask)
{
 float frames[32]={0};
 frames[12]=x;
 return modern_environment_model_prepared(owner,frames,radius,1,mask);
}
static void model_prepare(void)
{
 int i,passes;
 int first;
 modern_environment_dispose();
 memset(draws,0,sizeof(draws));
 scale=8;ready=1;
 modern_environment_window();
 modern_environment_models_begin();
 passes=model_family(1,0,3);
 first=environment_model.pair;
 passes+=model_family(2,5,3);
 modern_environment_models_end();
 CHECK(passes==4 && !environment_model.count,"maps drawn ahead do not count until their object is drawn");
 CHECK(!modern_environment_model_active() && !modern_environment_model_reuse(),"nor shade what is drawn before it");
 passes=depth_calls;
 CHECK(model_object(1,0,2,3) && environment_model.pair==first &&
       modern_environment_model_active() && environment_model.count==1 && environment_model.soft==1,"an object gets its own family's");
 CHECK(model_object(2,5,2,3) && environment_model.pair!=first && environment_model.frames[12]==5,"and the next its own");
 CHECK(model_object(1,0,2,3) && environment_model.count==3 && depth_calls==passes,"nothing is drawn with them");
 CHECK(!model_object(1,1,2,3) && !model_object(1,0,3,3) && !model_object(1,0,2,1) && !model_object(3,0,2,3),
       "another light, radius, set of lights or family is not what was drawn ahead");
 environment_model.count=32;
 CHECK(!model_object(1,0,2,3),"the window's limit of families is the same");
 environment_model.count=0;
 scale=16;CHECK(!model_object(1,0,2,3),"nor maps of another resolution");scale=8;
 modern_environment_window();
 CHECK(!model_object(1,0,2,3),"another window has its own poses");
 CHECK(!model_family(1,0,3) && !model_object(1,0,2,3),"maps drawn with their object were not drawn ahead");

 /* what cannot be told apart is drawn with its object */
 draws[0].alpha=40;
 modern_environment_window();
 modern_environment_models_begin();
 CHECK(!model_family(1,0,3),"a cutout of unknown pixels is not drawn ahead");
 modern_environment_models_end();
 CHECK(!model_object(1,0,2,3) && model_family(1,0,3)==2,"but with its object");
 draws[0].alpha=0;

 /* more families than pairs: none of those drawn ahead is drawn over */
 modern_environment_dispose();
 scale=16;
 modern_environment_window();
 modern_environment_models_begin();
 for(i=passes=0;i<12;i++) passes+=model_family(i,i,3);
 modern_environment_models_end();
 CHECK(passes==16 && environment_model.allocated==8,"as many as there are pairs are drawn ahead");
 for(i=passes=0;i<12;i++) {
    if(!model_object(i,i,2,3)) { CHECK(i>=8,"the first families keep theirs"); passes+=model_family(i,i,3); }
    CHECK(modern_environment_model_active(),"every family has its maps");
 }
 CHECK(passes==8,"the rest are drawn with their objects");

 /* the state goes back to the renderer whatever a family came to */
 modern_environment_dispose();
 scale=8;memory_layers=2;
 modern_environment_window();
 modern_environment_models_begin();
 model_family(1,0,3);
 passes=handoffs;
 CHECK(!model_family(2,1,3) && handoffs>passes,"after a failed allocation too");
 memory_layers=1000;
 modern_environment_models_end();
 CHECK(model_object(1,0,2,3) && !model_object(2,1,2,3),"the pair there is stays");
 modern_environment_window();
 modern_environment_models_begin();
 fail_draw=1;poses[1][12]=3;model_family(1,0,3);fail_draw=0;
 modern_environment_models_end();
 CHECK(!model_object(1,0,2,3) && model_family(1,0,3)==2,"a failed pass ahead is drawn again with the object");

 /* in one pass, sent after the last family */
 modern_environment_dispose();
 layered_works=1;
 modern_environment_window();
 modern_environment_models_begin();
 for(i=passes=0;i<3;i++) passes+=model_family(i,i,3);
 CHECK(!passes && layered_queued==3 && !layered_passes,"the families are queued");
 handoffs=0;modern_environment_models_end();
 CHECK(layered_passes==1 && handoffs==1,"and drawn together, and the state goes back");
 for(i=0;i<3;i++) CHECK(model_object(i,i,2,3) && environment_model.pair==i,"each has its own maps");
 CHECK(model_family(9,9,3)==2 && layered_queued==3,"a map drawn with its object is a pass of its own");
 handoffs=0;modern_environment_window();modern_environment_models_begin();
 CHECK(!model_family(1,1,3) && layered_queued==3,"an unchanged one is not queued");
 handoffs=0;modern_environment_models_end();
 CHECK(layered_passes==1 && !handoffs,"without any there is no pass");
 modern_environment_models_begin();
 model_family(1,2,3);modern_environment_dispose();
 modern_environment_models_end();
 CHECK(layered_passes==1,"what was queued goes with its maps");
 layered_works=0;
 memset(draws,0,sizeof(draws));
}
int main(int argc,char **argv)
{
 float frames[32]={0};int allocated,checked;
 draw_count=1;draws[0].nodes=1;draws[0].sun_detail=sun_detail_in_batch=1;
 CHECK(!sun_unchanged_object_tiles(),"first pose initializes every map");
 sun.valid_pose_tiles=POSED_ALL;
 CHECK(sun_unchanged_object_tiles()==POSED_ALL,"same projection and opaque pose retains depth");
 draws[0].camouflage=.5f;
 CHECK(!(sun_unchanged_object_tiles() & POSED_WIDE) && !(sun_unchanged_object_tiles() & POSED_WIDE),
       "a stationary fading caster without an alpha texture must redraw");
 draws[0].camouflage=0;
 CHECK(!(sun_unchanged_object_tiles() & POSED_WIDE),"solid caster replaces masked depth");
 poses[0][12]=1;
 CHECK(sun_unchanged_object_tiles()==(POSED_CLOSE|POSED_CONTACT),"moving caster invalidates every occupied tile");
 sun.close_frame[12]=1;
 CHECK(!(sun_unchanged_object_tiles() & POSED_CLOSE),"changed projection invalidates its own tile");
 draws[0].alpha=12;
 CHECK(!(sun_unchanged_object_tiles() & POSED_WIDE) && !(sun_unchanged_object_tiles() & POSED_WIDE),
       "animated cutouts always redraw");
 draw_count=sun_detail_in_batch=0;
 CHECK(!sun_unchanged_object_tiles(),"the final detail caster leaves its old atlas region clear");
 draws[0].alpha=0;
 modern_environment_dispose();modern_environment_dispose();
 CHECK(!deletion_calls && !handoffs,"unused feature cleanup never calls the driver");
 ready=0;CHECK(!modern_environment_model_begin(7,frames,2,0) && !allocations,"unready GPU stays idle");ready=1;
 CHECK(modern_environment_model_begin(7,frames,2,1),"allocate pair");
 CHECK(allocations==10 && environment_model.allocated==4 && checks==1 && whole_attachments==1 && attachments==8,"one array for the first pairs, checked once");
 draw_count=1;modern_environment_model_end(1,3);
 CHECK(environment_model.enabled==3 && depth_calls==2 && targets[0]!=targets[1],"independent distant depth maps");
 allocated=allocations;checked=checks;
 modern_environment_model_clear();CHECK(!modern_environment_model_active() && modern_environment_model_reuse(),"consecutive family retains maps");
 CHECK(modern_environment_model_begin(7,frames,2,0),"reuse storage");draw_count=1;modern_environment_model_end(1,1);
 CHECK(allocations==allocated && checks==checked && attachments==8,"steady state does not reattach or revalidate storage");
 modern_environment_window();CHECK(!modern_environment_model_reuse(),"new window invalidates previous pose");
 CHECK(modern_environment_model_begin(7,frames,2,0),"draw failure fixture");draw_count=1;fail_draw=1;modern_environment_model_end(1,3);
 CHECK(!modern_environment_model_active() && !drawing && handoffs,"failed depth cannot leak stale visibility");fail_draw=0;
 scale=16;fail_fbo=1;CHECK(!modern_environment_model_begin(7,frames,2,0),"failed resized allocation falls back");
 allocated=allocations;CHECK(!modern_environment_model_begin(7,frames,2,0) && allocations==allocated,"allocation failure is latched");
 fail_fbo=0;scale=8;CHECK(modern_environment_model_begin(7,frames,2,0),"new resolution can recover");draw_count=1;modern_environment_model_end(1,3);
 model_reuse();
 model_prepare();
 modern_environment_dispose();CHECK(!environment_model.maps && !environment_model.framebuffer && !environment_model.allocated && !model_maps[0].words && !modern_environment_model_active(),"dispose clears maps and receiver state");
 CHECK(deletions>=8,"old and final depth/framebuffer resources released");
 float tint[3]={.5f,.4f,.3f}, no_tint[3]={0};
 sun.projecting=sun.writing=drawing=environment_drawing=1;
 draw_count=SHADOW_DRAWS;environment.depth_fbo=43;sun.object_fbo=44;sun.object_depth=45;
 environment.sample_count=2;
 CHECK(sun_draw_batch() && sun.partial && !draw_count && targets[(depth_calls-1)%2]==43,"full BSP batch flushed into static depth");
 draw_count=2;
 CHECK(modern_environment_sun_static(1) && !sun.partial && !sun.writing,"last BSP batch keeps depth; object map starts clear");
 draw_count=0;
 next_error=GL_NO_ERROR+1;
 CHECK(!modern_environment_sun_finish(1,tint,0.f) && !sun.object_checked,"first draw failure leaves the target retryable");
 CHECK(!submissions,"rejected sun depth is not submitted");
 sun.projecting=drawing=environment_drawing=1;
 CHECK(modern_environment_sun_finish(1,tint,0.f) && targets[(depth_calls-1)%2]==44 && !drawing,"empty object map still publishes static-only sunlight");
 CHECK(submissions==1 && submitted_sun && submitted_sun==sun.object_depth,"submit the ready sun map before scene draws");
 int queries=error_queries, before=depth_calls;
 sun.projecting=drawing=environment_drawing=1;
 CHECK(modern_environment_sun_finish(1,no_tint,.4f) && error_queries==queries,"validated posed target draws without a driver round trip");
 CHECK(submissions==2,"submit once for the next ready view");
 environment.sample_count=1;
 sun.projecting=drawing=environment_drawing=1;
 CHECK(modern_environment_sun_finish(1,no_tint,.4f) && submissions==2,"single-sample depth needs no early submission");
 environment.sample_count=4;
 CHECK(depth_calls==before,"consecutive empty views reuse the cleared object atlas");
 CHECK(sun.untinted_strength==.4f && !memcmp(sun.tint,no_tint,sizeof(no_tint)),"untinted view publishes shadow strength and zero added light");
 sun_detail_caster=1;
 sun.projecting=drawing=environment_drawing=sun_detail_in_batch=1;sun.atlas_tiles=2;
 draw_count=1;before=depth_calls;sun_texture=submitted_sun=0;
 CHECK(modern_environment_sun_finish(1,tint,0.f) && depth_calls==before+2 && sun.detail_drawn && !sun.drawing_detail,"overlapping families draw into both sun tiles");
 CHECK(submissions==3 && submitted_sun==sun.object_depth,"submit both tiles together after binding the posed map");
 CHECK(sun.untinted_strength==0.f && !memcmp(sun.tint,tint,sizeof(tint)),"tinted view replaces neutral strength and publishes its sky colour");
 CHECK(!sun_detail_caster,"finishing sunlight clears detail eligibility");
 sun.projecting=drawing=environment_drawing=1;sun_detail_in_batch=3;sun.atlas_tiles=3;sun.close_radius=.5f;
 environment.opaque_caster=2;
 draw_count=2;before=depth_calls;
 draws[0].opacity_serial=0;draws[1].opacity_serial=5;
 CHECK(modern_environment_sun_finish(1,tint,0.f) && depth_calls==before+3 && sun.detail_drawn==3 && !sun.drawing_detail,"close player and radial tiles share the posed batch");
 CHECK(sun.opaque_count==1 && environment.order[0]==1 && environment.order[1]==0,"posed sun tiles share the ordered batch");
 draw_count=3;draws[2].opacity_serial=4;
 CHECK(environment_order_casters()==1 && environment.order[0]==1 && environment.order[1]==0 && environment.order[2]==2,
    "self and spot depth keep cutouts and stale opacity on the material shader");
 sun.writing=SUN_TILE_FAR;
 CHECK(!environment_order_casters(),"signed BSP depth keeps the original draw order");
 sun.writing=0;environment.opaque_caster=0;
 CHECK(!environment_order_casters(),"all materials use the regular shader when the solid program is unavailable");
 environment.opaque_caster=2;draws[2].opacity_serial=0;
 sun.projecting=drawing=environment_drawing=sun.far_available=1;
 sun.far_fbo=45;sun.valid|=SUN_TILE_FAR;sun.contact[2]=1.f;sun_detail_in_batch=11;
 before=depth_calls;target_changes=0;last_target=0;
 CHECK(modern_environment_sun_finish(1,tint,0.f) && depth_calls==before+5 && target_changes==2 &&
    targets[before%2]==45 && targets[(before+1)%2]==45,"clear and draw each posed atlas before switching to the other");
 sun.far_available=0;sun.valid&=~SUN_TILE_FAR;sun.contact[2]=0.f;
 draws[1].opacity_serial=0;
 sun.projecting=drawing=environment_drawing=1;
 before=depth_calls;
 CHECK(modern_environment_sun_finish(1,tint,0.f) && depth_calls==before+1,"the last caster leaving clears its old depth");
 sun.projecting=drawing=environment_drawing=1;
 draw_count=SHADOW_DRAWS;
 CHECK(sun_draw_batch() && !draw_count && sun.partial,"flush a full posed batch");
 CHECK(modern_environment_sun_finish(1,tint,0.f),"publish the flush with an empty tail");
 sun.projecting=drawing=environment_drawing=1;
 before=depth_calls;
 CHECK(modern_environment_sun_finish(1,tint,0.f) && depth_calls==before+1,"a flushed caster still needs clearing next view");
 CHECK(environment_resize_texture(&sun.object_depth,&sun.object_fbo,512,512,0),"replace the empty atlas");
 sun.projecting=drawing=environment_drawing=1;
 before=depth_calls;
 CHECK(modern_environment_sun_finish(1,tint,0.f) && depth_calls==before+1,"new depth storage must be cleared before sampling");
 modern_environment_sun_model(1);CHECK(modern_environment_model_active(),"prepared sun reaches models independently");
 modern_environment_window();modern_environment_sun_model(1);
 CHECK(!modern_environment_model_active(),"next view cannot sample stale sun");
 spots.rendering=drawing=environment_drawing=1;spots.layer=4;spots.fbo=19;
 draw_count=256;checked=depth_calls;
 CHECK(flush_spot_batch() && !draw_count && spots.spot_partial && depth_calls==checked+1,
       "full flashlight batch is written before collecting further casters");
 draw_count=1;
 CHECK(modern_spot_end(1) && depth_calls==checked+2 && !spots.spot_partial && !spots.rendering,
       "final flashlight batch shares the layer and the next frame starts clean");
 spots.rendering=drawing=environment_drawing=1;spots.layer=2;draw_count=256;
 CHECK(flush_spot_batch() && spots.spot_partial,"crowded static BSP continues in the same fixture layer");
 CHECK(modern_spot_end(1) && !(spots.valid_static & 1),"a partial static batch cannot certify the entire layer as opaque");
 {
    struct modern_shadow_uniforms u={0};
    u.spot_flash_slots=12;
    u.spot_mask=13;
    modern_environment_window();
    spots.mask=4;
    spots.depth=17;
    spot_bind(&u);
    CHECK(spot_binds==1 && spot_texture==17 && flash_mask==1,"bind the window's projector texture");
    flash_slot=1;
    spot_bind(&u);
    CHECK(spot_binds==1 && flash_mask==2,"changing the flashlight slot does not rebind the texture");
    modern_environment_window();
    spots.mask=5;
    spots.depth=18;
    spot_bind(&u);
    CHECK(spot_binds==2 && spot_texture==18 && projector_mask==5,"a new window can replace the projector array");
    modern_environment_window();
    flash_slot=-1;
    spot_bind(&u);
    CHECK(!projector_mask && !flash_mask && spot_binds==2,"empty views clear both masks without rebinding the array");
    spots.depth=0;
 }
 /* Both tiles use the same fixed sky and depth extent. Move their two
    origins independently, then invalidate a cutout in just the far tile. */
 {
  float near_frame[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
  float far_origin[3]={0},region[16]={0},close[4]={0},detail_radius;
  sun.detail_scale=1;sun.size=128*scale;sun.static_depth=46;sun.object_depth=47;
  int both=SUN_TILE_NEAR|SUN_TILE_FAR;
  sun.valid=0; sun.far_available=1; sun.far_fbo=45;
  for(int phase=0;phase<7;phase++){
   int previous_submissions=submissions;
   int reusable=phase==4 ? SUN_TILE_NEAR : both;
   int want[]={3,SUN_TILES_CACHED,1,2,2,3,3};
   if(phase==2) near_frame[12]+=1.5f;
   if(phase==3) far_origin[1]+=4.5f;
   int dirty=modern_environment_sun_begin(near_frame,far_origin,12,region,close,&detail_radius,far_origin,close,close,reusable,phase>=5,0);
   CHECK(detail_radius==4,"default object detail radius");
   CHECK(dirty==want[phase],"cache key, retry or per-tile dependency incorrect");
   if(dirty!=SUN_TILES_CACHED){
    before=depth_calls;fail_draw=phase==5;
    CHECK(modern_environment_sun_static(1)==!fail_draw,"failed draw cannot publish a static tile");
    if(!fail_draw){
     CHECK(depth_calls-before==((dirty&SUN_TILE_NEAR)!=0)+((dirty&SUN_TILE_FAR)!=0),"clean tile redrawn");
     CHECK(targets[(depth_calls-1)%2]==((dirty&SUN_TILE_FAR)?45u:43u),"wrong static framebuffer");
    }
    fail_draw=0;
   }
   before=depth_calls;sun_texture=submitted_sun=0;
   CHECK(modern_environment_sun_finish(phase!=5,tint,0.f)==(phase!=5),"incomplete sunlight sampled");
   CHECK(submissions==previous_submissions+(phase!=5) && submitted_sun==(phase!=5 ? sun.object_depth : 0),
    "only a complete sun pass submits its bound maps");
   if(dirty!=SUN_TILES_CACHED && phase!=5)
    CHECK(depth_calls==before+2,"rewriting BSP depth invalidates the clear state of the posed maps");
  }
 }
 modern_environment_dispose();
 for (int stage=1;stage<=3;stage++)
 {
    environment.depth_fbo=1;sun.size=1024;sun.valid=SUN_TILE_NEAR;
    fail_at_check=stage<=2 ? checks+stage : 0;
    int old_allocations=allocations,old_deletions=deletions;
    CHECK(modern_environment_sun_outer_radius(12)==12,"near-only by default");
    sun_prepare_far();
    CHECK(modern_environment_sun_outer_radius(12)==(stage==3?36:12),"incomplete outer pair falls back to near");
    CHECK(sun.valid==SUN_TILE_NEAR && environment.depth_fbo==1,"far preparation preserves near cache");
    sun_release_far();
    CHECK(!sun.far_fbo && !sun.far_objects && !sun.far_bsp && !sun.far_available,"no far resources survive cleanup");
    CHECK(allocations-old_allocations==deletions-old_deletions,"release partial and complete allocations exactly once");
 }
 for(int limit=1;limit<=6;limit++){
    const int fallback_scale[]={1,1,2,2,3,4};
    modern_environment_dispose();
    scale=32;environment.size=4096;
    max_dimension=limit*4096;
    CHECK(sun_depth_resources(4) && sun.atlas_tiles==(limit<3?limit:3),"prepare supported default atlas");
    allocated=allocations;
    sun_prepare_detail_range(4);
    sun_prepare_detail_range(7);
    sun_prepare_detail_range(18);
    sun_prepare_detail_range(24);
    CHECK(allocations==allocated,"four units and invalid ranges allocate nothing extra");
    GLuint original=sun.object_depth;
    if(limit>=4) fail_at_check=checks+1;
    sun_prepare_detail_range(20);
    CHECK(sun.detail_scale==fallback_scale[limit-1],"size and allocation failure fall back to a supported range");
    if(limit<3) CHECK(sun.object_depth==original,"original texture survives fallback");
    else CHECK(atlas_width==(sun.detail_scale+1)*4096 && atlas_height==sun.detail_scale*4096,"fallback keeps texel density");
    if(limit>=4){
        sun_prepare_detail_range(20);
        CHECK(sun.detail_scale==limit-1 && atlas_width==limit*4096 && atlas_height==(limit-1)*4096,
              "use the widest detail tile that fits at full density");
    }
    {
        float frame[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        float origin[3]={0},region[16]={0},close[4]={0,0,1,1},radius;
        int resident=sun.detail_scale;
        float near_radius;
        for(int selected=4;selected<=20;selected+=4){
            sun.requested_detail_range=selected;
            near_radius=modern_environment_sun_detail_radius();
            CHECK(near_radius==selected,"caster and receiver share the selected radius at every tier");
            float bounds[16]={0};
            bounds[14]=.85f*selected;
            CHECK(modern_environment_sun_interior(bounds,.01f),"full sun replaces the stock shadow");
            bounds[12]=.6f*selected;
            CHECK(!modern_environment_sun_interior(bounds,.01f),"stock shadow returns in the radial transition");
        }
        near_radius+=4.f;
        CHECK(modern_environment_sun_outer_radius(near_radius)==near_radius,"near fade works by itself");
        sun.far_available=1;
        CHECK(modern_environment_sun_outer_radius(near_radius)==36,"extension preserves distant coverage");
        sun.far_available=0;
        if(sun.atlas_tiles>1){
            GLuint wide=sun.static_depth, posed=sun.object_depth;
            fail_at_check=checks+1;
            sun_prepare_static_detail();
            CHECK(!sun.static_detail && sun.static_depth==wide && sun.object_depth==posed,
                  "unavailable BSP detail preserves both usable shadow maps");
        }
        sun_prepare_static_detail();
        CHECK(sun.static_detail==(sun.atlas_tiles>1),"signed BSP detail shares the available posed tile");
        int near_tiles=SUN_TILE_NEAR|(sun.static_detail?SUN_TILE_DETAIL:0);
        CHECK(modern_environment_sun_begin(frame,origin,near_radius,region,close,&radius,origin,close,close,0,0,1)==near_tiles,
              "detail range also works with distant sunlight disabled");
        CHECK(radius==20 && sun.eye[3]==1.f/(radius*radius),"caster and receiver use the selected range even on a smaller texture");
        CHECK(sun.region[14]==resident && sun.detail_radius==modern_sun_detail_extent(radius) && sun.close_radius==1,
              "radial projection covers the selected radius independently of the player tile");
        CHECK(sun.detail[3]==1.f/(resident==1?sun.atlas_tiles:resident+1),"receiver addresses the resident atlas");
        CHECK(modern_environment_sun_static(1) && modern_environment_sun_finish(1,tint,0.f),"publish both static and posed details");
        CHECK(!!(sun.valid_pose_tiles & POSED_WIDE)==!sun.static_detail,
            "only a joint detail projection can replace wide posed depth");
        if(sun.static_detail){
            float step=sun.detail_radius/128.f;
            sun.eye[0]=step; sun.eye[1]=-step;
            CHECK(sun_detail_covers_near(),"half a grid step still fits the entire near fade");
            sun.eye[1]=-2*step;
            CHECK(!sun_detail_covers_near(),"crossing the detail rim on one axis needs wide depth");
            CHECK(!(sun_unchanged_object_tiles() & POSED_WIDE),"a wider view cannot reuse missing depth");
            sun.eye[1]=0;
            sun.frame[0]=1.02f;
            CHECK(!sun_detail_covers_near(),"account for the actual light axis length");
            sun.frame[0]=1;
            sun.eye[0]=0;
            sun.projecting=drawing=environment_drawing=1;
            draw_count=SUN_DRAWS;
            CHECK(modern_environment_sun_finish(1,tint,0.f) && !sun.valid_pose_tiles,
                  "a large posed batch does not overrun or publish the smaller retained list");
            sun.projecting=drawing=environment_drawing=1;
            draw_count=SUN_DRAWS;
            CHECK(sun_draw_batch() && sun.detail_covers_near,"first full batch sees the fine projection");
            draw_count=1;
            CHECK(modern_environment_sun_finish(1,tint,0.f) && !sun.detail_covers_near && !sun.valid_pose_tiles,
                "the tail of a split batch cannot publish reusable or missing depth");
        }
        close[0]=.125f;
        CHECK(modern_environment_sun_begin(frame,origin,near_radius,region,close,&radius,origin,close,close,near_tiles,0,1)==
            (sun.static_detail?SUN_TILE_DETAIL:SUN_TILES_CACHED),"moving the fine projection preserves the wide cache");
        if(sun.static_detail){
            CHECK(modern_environment_sun_static(1) && modern_environment_sun_finish(1,tint,0.f),"cache the moved fine tile");
            CHECK(modern_environment_sun_begin(frame,origin,near_radius,region,close,&radius,origin,close,close,SUN_TILE_NEAR,0,1)==SUN_TILE_DETAIL,
                  "animated cutout invalidates fine BSP depth with both projections stationary");
        }
        modern_environment_sun_finish(0,tint,0.f);
    }
 }
 /* The intermediate tile is useful on its own and beside a distant map.
    Turning the camera never changes its projection's texel density. */
 max_dimension=16384;sun.size=2048;sun.atlas_tiles=3;sun.detail_scale=5;
 for(int distant=0;distant<=1;distant++){
    float inner=.69f, extent;
    int previous_allocations=allocations;
    sun.far_available=distant;
    sun_prepare_contact(1);
    CHECK(!sun.contact_side && !modern_environment_sun_contact_extent(inner,20) &&
          allocations==previous_allocations,"Cheaper skips intermediate depth allocation and projection");
    sun_prepare_contact(0);
    CHECK(sun.contact_side==6144 && atlas_height==6144+2048*distant,"expanded depth has room for both projections");
    extent=modern_environment_sun_contact_extent(inner,20);
    CHECK(extent>5 && extent<6,"fine-to-radial handoff extends across several world units");
    CHECK(inner/sun.size<extent/sun.contact_side && extent/sun.contact_side<modern_sun_detail_extent(20)/(5*sun.size),
          "contact texel pitch lies between the inner and radial projections");
    CHECK(modern_environment_sun_contact_extent(inner,4)<=4,"contact does not extend the selected range");
 }
 {
    unsigned saved=sun.far_objects;
    fail_fbo=1;sun.contact_side=0;sun_prepare_contact(0);fail_fbo=0;
    CHECK(!sun.contact_side && sun.far_objects==saved,"failed contact allocation keeps distant sunlight");
    sun.projecting=drawing=environment_drawing=1;sun.partial=sun.writing=0;
    sun.far_available=0;sun.contact[2]=1;sun_detail_in_batch=8;draw_count=1;
    before=depth_calls;
    CHECK(sun_draw_batch() && depth_calls==before+2 && (sun.detail_drawn&8) &&
          targets[(depth_calls-1)%2]==sun.far_fbo,"a near-only view renders casters overlapping only the outer contact map");
 }
 modern_environment_dispose();
 CHECK(!sun.detail_scale && !sun.object_depth,"map unload releases extended coverage");
 return 0;
}
