/* The lightmaps' second output: asking whether a framebuffer is complete makes
   the game wait for the driver's thread, so ask once for each pair. */
#include "harness.h"
typedef int BOOL;
typedef unsigned GLuint;
typedef unsigned GLenum;
typedef int GLsizei;
typedef unsigned char GLboolean;
enum { GL_NONE, GL_FRAMEBUFFER, GL_FRAMEBUFFER_COMPLETE, GL_RENDERBUFFER, GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1,
 GL_TEXTURE_2D, GL_R8, GL_RED, GL_SCISSOR_TEST, GL_COLOR_BUFFER_BIT };
#define GL_TRUE 1
static GLuint next_name=20;
static int status_checks, refuse, detached, logs;
static int glCheckFramebufferStatus(int target) { status_checks++; return refuse ? 0 : GL_FRAMEBUFFER_COMPLETE; }
#define texture_new(...) (next_name++)
#define framebuffer_new(texture) (next_name++)
#define glGenRenderbuffers(n,out) (*(out)=next_name++)
#define glDeleteFramebuffers(...) ((void)0)
#define glDeleteRenderbuffers(...) ((void)0)
#define glDeleteTextures(...) ((void)0)
#define glBindRenderbuffer(...) ((void)0)
#define glRenderbufferStorageMultisample(...) ((void)0)
#define glBindFramebuffer(...) ((void)0)
#define glFramebufferRenderbuffer(a,b,c,name) (detached=!(name))
#define glFramebufferTexture2D(...) (detached=0)
#define glDrawBuffers(...) ((void)0)
#define glDisable(...) ((void)0)
#define glColorMask(...) ((void)0)
#define glClearColor(...) ((void)0)
#define glClear(...) ((void)0)
#define platform_log(...) (++logs)
#include "under_test.inc"

int main(void)
{
	int i;

	for (i = 0; i < 10; i++)
		CHECK(xgpu_post_surface_bloom_begin(7, 960, 540, 0), "start the mask");
	CHECK(status_checks == 1, "check a framebuffer and its mask once");
	CHECK(xgpu_post_surface_bloom_begin(8, 960, 540, 0) && status_checks == 2, "check another framebuffer");
	CHECK(xgpu_post_surface_bloom_begin(8, 1280, 720, 0) && status_checks == 3, "check a new mask");
	CHECK(xgpu_post_surface_bloom_begin(8, 1280, 720, 4) && status_checks == 5, "check a multisampled mask and its resolve");
	CHECK(xgpu_post_surface_bloom_begin(8, 1280, 720, 4) && status_checks == 5, "once");
	xgpu_post_surface_bloom_dispose();
	CHECK(xgpu_post_surface_bloom_begin(8, 1280, 720, 4) && status_checks == 7, "check again after a reset");
	refuse = 1;
	CHECK(!xgpu_post_surface_bloom_begin(9, 1280, 720, 4) && detached && logs == 1,
		"an incomplete framebuffer keeps the ordinary output");
	return 0;
}
