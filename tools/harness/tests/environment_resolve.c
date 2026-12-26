/* An error query makes the game wait for the driver's thread: resolve_world_depth
   may ask once for each multisampled target and depth view, not every frame. */
#include "harness.h"
#include <string.h>
typedef unsigned GLuint;
typedef int GLint;
typedef unsigned GLenum;
#define SHADOW_DRAWS 16
#define SUN_DRAWS (2 * SHADOW_DRAWS)
enum { GL_NO_ERROR, GL_NONE, GL_FRAMEBUFFER_COMPLETE };
static int queries, error, draws, views=1;
static GLuint sample_depth=8;
static int xgpu_reversed_depth, vao;
static const char receiver_vertex[]="";
static int glGetError(void) { int result=error; error=0; queries++; return result; }
#define glDrawArrays(...) (++draws)
#define create_resources() 1
#define environment_program(...) 5
#define xgpu_gl_scene_sample_views(target,depth,stencil) (*(depth)=sample_depth,*(stencil)=sample_depth+1,views)
#define glGetUniformLocation(...) 1
#define glCheckFramebufferStatus(...) GL_FRAMEBUFFER_COMPLETE
#define glUseProgram(...) ((void)0)
#define glUniform1i(...) ((void)0)
#define glUniform1f(...) ((void)0)
#define glUniform4fv(...) ((void)0)
#define glGenTextures(n,out) (*(out)=30)
#define glGenFramebuffers(n,out) (*(out)=31)
#define glActiveTexture(...) ((void)0)
#define glBindTexture(...) ((void)0)
#define glTexStorage2DMultisample(...) ((void)0)
#define glTextureView(...) ((void)0)
#define glTexParameteri(...) ((void)0)
#define glBindFramebuffer(...) ((void)0)
#define glFramebufferTexture2D(...) ((void)0)
#define glDrawBuffers(...) ((void)0)
#define glReadBuffer(...) ((void)0)
#define glGetMultisamplefv(...) ((void)0)
#define glDisable(...) ((void)0)
#define glEnable(...) ((void)0)
#define glBlitFramebuffer(...) ((void)0)
#define glBindTextures(...) ((void)0)
#define glBindSampler(...) ((void)0)
#define glViewport(...) ((void)0)
#define glPolygonMode(...) ((void)0)
#define glDepthFunc(...) ((void)0)
#define glDepthMask(...) ((void)0)
#define glDepthRange(...) ((void)0)
#define glBindVertexArray(...) ((void)0)
enum { COMMAND_SECTION = 1 };
struct caster_command { int unused; };
#include "under_test.inc"

int main(void)
{
    int i;
    environment.destination=3;
    environment.scene_size[0]=environment.scene_size[1]=64;
    sun.checked_receiver_target=environment.checked_handoff_target=3;
    CHECK(resolve_world_depth(4) && draws==1 && queries==1,"check the first resolve");
    CHECK(!sun.checked_receiver_target && !environment.checked_handoff_target,"a new target's receivers are checked");
    sun.checked_receiver_target=environment.checked_handoff_target=3;
    for (i=0;i<10;i++) CHECK(resolve_world_depth(4),"repeat resolve");
    CHECK(draws==11 && queries==1,"later frames resolve without a query");
    CHECK(sun.checked_receiver_target==3 && environment.checked_handoff_target==3,"and leave the receivers queued");
    sample_depth++;
    CHECK(resolve_world_depth(4) && queries==2 && !sun.checked_receiver_target,"check another depth view");
    environment.destination++;
    CHECK(resolve_world_depth(4) && queries==3,"check another target");
    environment.destination++; error=1;
    CHECK(!resolve_world_depth(4),"report a rejected resolve");
    CHECK(resolve_world_depth(4) && queries==5,"and check its retry");
    views=0;
    CHECK(resolve_world_depth(4) && queries==6,"check the copy a driver without views needs");
    CHECK(resolve_world_depth(4) && queries==6,"once");
    CHECK(!resolve_world_depth(1) && !resolve_world_depth(16) && queries==6,"refuse other sample counts");
    return 0;
}
