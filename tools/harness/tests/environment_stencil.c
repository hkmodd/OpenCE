/* Drive world receiver marking and ordinary draws through one GL state cache. */
#include "harness.h"
#include <string.h>

typedef unsigned int DWORD, GLenum, GLuint;
typedef int GLint, BOOL;
enum { GL_ZERO, GL_NEVER, GL_ALWAYS, GL_KEEP, GL_REPLACE, GL_EQUAL, GL_STENCIL_TEST };
enum { D3DRS_STENCILENABLE, D3DRS_STENCILFUNC, D3DRS_STENCILREF, D3DRS_STENCILMASK,
	D3DRS_STENCILWRITEMASK, D3DRS_STENCILFAIL, D3DRS_STENCILZFAIL, D3DRS_STENCILPASS };
static DWORD D3D__RenderState[8] = {1, GL_NEVER, 3, 255, 3, GL_KEEP, GL_REPLACE, GL_KEEP};
static struct {
	unsigned char stencil_test;
	GLenum stencil_function, stencil_operations[3];
	GLint stencil_reference;
	GLuint stencil_value_mask, stencil_write_mask;
} gl_state;
static int enabled, changes;
#ifndef HALO_GLES
static int marking, vr_screen_hull;
#endif
static GLint reference;
static GLenum function, operations[3];
static GLuint compare_mask, write_mask;
#define modern_environment_marking() marking
static void glEnable(GLenum cap) { enabled = 1; changes++; }
static void glDisable(GLenum cap) { enabled = 0; changes++; }
static void glStencilFunc(GLenum fn, GLint ref, GLuint mask)
{
	function = fn; reference = ref; compare_mask = mask; changes++;
}
static void glStencilMask(GLuint mask) { write_mask = mask; changes++; }
static void glStencilOp(GLenum fail, GLenum zfail, GLenum pass)
{
	operations[0] = fail; operations[1] = zfail; operations[2] = pass; changes++;
}
#include "under_test.inc"

int main(void)
{
	int first;
	memset(&gl_state, 0xff, sizeof(gl_state));

#ifndef HALO_GLES
	marking = 1;
	apply_stencil_state(1);
	CHECK(enabled && function == GL_NEVER && reference == 131 && compare_mask == 127 && write_mask == 128,
		"world draw compares stock bits and writes only the receiver bit");
	CHECK(operations[0] == GL_KEEP && operations[1] == GL_KEEP && operations[2] == GL_REPLACE,
		"passing world fragments mark coverage");
	first = changes;
	apply_stencil_state(1);
	CHECK(changes == first, "consecutive world draws reuse state");
	D3D__RenderState[D3DRS_STENCILENABLE] = 0;
	apply_stencil_state(1);
	CHECK(enabled && function == GL_ALWAYS && compare_mask == 0 && write_mask == 128, "world-only coverage");
	D3D__RenderState[D3DRS_STENCILENABLE] = 1;
	marking = 0;
#endif
	apply_stencil_state(1);
	CHECK(enabled && function == GL_NEVER && reference == 3 && compare_mask == 255 && write_mask == 3,
		"ordinary drawing restores the game's stencil values");
	CHECK(operations[0] == GL_KEEP && operations[1] == GL_REPLACE && operations[2] == GL_KEEP,
		"ordinary drawing restores the game's operations");
	first = changes;
	memset(&gl_state, 0xff, sizeof(gl_state));
	apply_stencil_state(1);
	CHECK(changes == first + 4, "an external pass invalidates all stencil state");
	apply_stencil_state(0);
	CHECK(!enabled, "ordinary drawing without depth disables the stencil test");
#ifndef HALO_GLES
	/* A hull with a glass in it (vr_screen_gl.c) keeps off the glass's bit. */
	vr_screen_hull = 1;
	D3D__RenderState[D3DRS_STENCILENABLE] = 0;
	apply_stencil_state(1);
	CHECK(enabled && function == GL_EQUAL && reference == 0 && compare_mask == VR_SCREEN_STENCIL && write_mask == 0,
		"a hull is drawn where the glass is not, and marks nothing");
	D3D__RenderState[D3DRS_STENCILENABLE] = 1;
	D3D__RenderState[D3DRS_STENCILREF] = 0;
	D3D__RenderState[D3DRS_STENCILMASK] = 3;
	apply_stencil_state(1);
	CHECK(function == GL_EQUAL && reference == 0 && compare_mask == (3 | VR_SCREEN_STENCIL) && write_mask == 0,
		"a hull keeps the game's own test for what is not marked");
	D3D__RenderState[D3DRS_STENCILREF] = 3;
	apply_stencil_state(1);
	CHECK(function == GL_NEVER && reference == 3 && compare_mask == 3 && write_mask == 3,
		"a hull drawn with a mark of the game's is the game's");
	apply_stencil_state(0);
	CHECK(!enabled, "a hull without depth disables the stencil test");
	/* The arms, with a shell drawn round them later (vr_hatch_gl.c), mark the glass's bit where they are seen. */
	vr_screen_hull = VR_SCREEN_HULL_MARKS;
	D3D__RenderState[D3DRS_STENCILENABLE] = 0;
	apply_stencil_state(1);
	CHECK(enabled && function == GL_ALWAYS && reference == VR_SCREEN_STENCIL && write_mask == VR_SCREEN_STENCIL,
		"the arms mark the glass's bit and no other");
	CHECK(operations[0] == GL_KEEP && operations[1] == GL_KEEP && operations[2] == GL_REPLACE,
		"where they are seen");
	/* (as the game draws them: with its own mark, bit 1) */
	D3D__RenderState[D3DRS_STENCILENABLE] = 1;
	D3D__RenderState[D3DRS_STENCILFUNC] = GL_ALWAYS;
	D3D__RenderState[D3DRS_STENCILREF] = D3D__RenderState[D3DRS_STENCILMASK] = D3D__RenderState[D3DRS_STENCILWRITEMASK] = 1;
	D3D__RenderState[D3DRS_STENCILZFAIL] = GL_KEEP;
	D3D__RenderState[D3DRS_STENCILPASS] = GL_REPLACE;
	apply_stencil_state(1);
	CHECK(function == GL_ALWAYS && reference == (1 | VR_SCREEN_STENCIL) && write_mask == (1 | VR_SCREEN_STENCIL) &&
		operations[2] == GL_REPLACE, "the arms with the game's own mark have both");
	D3D__RenderState[D3DRS_STENCILFUNC] = GL_EQUAL;
	D3D__RenderState[D3DRS_STENCILREF] = D3D__RenderState[D3DRS_STENCILWRITEMASK] = 0;
	D3D__RenderState[D3DRS_STENCILPASS] = GL_KEEP;
	apply_stencil_state(1);
	CHECK(function == GL_EQUAL && reference == 0 && compare_mask == 1 && write_mask == 0,
		"what tests the game's mark is the game's");
	D3D__RenderState[D3DRS_STENCILENABLE] = 0;
	vr_screen_hull = 0;
	apply_stencil_state(1);
	CHECK(!enabled, "and what follows marks nothing");
#endif
	return 0;
}
