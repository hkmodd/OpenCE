/*
VR_TANK_GL.C

The marks a tank's driver aims by (display.vr), drawn in each eye's picture
at the place they are about, over everything: the hatch's rim is not in the
way of what it hides. Sizes are in degrees, as the reticle's are.

About the reticle, where the shell lands, a ring fills clockwise from the top
while the next shell is loaded, and flashes once when it is. A thin broken
ring is where the arm asks the gun to be: a turret of tons follows an arm late
(90 degrees a second at most), and without that ring its lag looks like an
error of the aim. They come together as the gun arrives, and only one is left.
The machine gun beside the barrel has four short arcs where its bullets land,
as wide apart as they stray, which opens as it fires.
*/

#ifndef HALO_GLES

#include "platform.h"
#include "gl.h"
#include "xgpu.h"
#include "vr_tank_gl.h"

/* half the square each is drawn in, degrees */
#define VR_TANK_MARK_HALF 7.0f

static struct
{
	int tried;
	GLuint program, array;
} marks;

/* (the corners by their number, as the array has nothing in it) */
static const char mark_vertex[] =
	"#version 330 core\n"
	"uniform vec4 middle;\n"
	"uniform vec4 right;\n"
	"uniform vec4 up;\n"
	"uniform float reach;\n"
	"out vec2 at;\n"
	"void main()\n"
	"{\n"
	"	at = vec2((gl_VertexID & 1) == 0 ? -reach : reach, (gl_VertexID & 2) == 0 ? -reach : reach);\n"
	"	gl_Position = middle + right * at.x + up * at.y;\n"
	"	gl_Position.z = gl_Position.w * 0.5;\n"
	"}\n";

/* (at: degrees to the right and up of the middle) */
static const char mark_fragment[] =
	"#version 330 core\n"
	"in vec2 at;\n"
	"uniform int kind;\n"
	"uniform float shown;\n"
	"uniform float loaded;\n"
	"uniform float ready;\n"
	"uniform float target;\n"
	"uniform float spread;\n"
	"out vec4 colour;\n"
	/* a line this far from here, this wide each way, no thinner than a pixel */
	"float line(float away, float wide, float pixel)\n"
	"{\n"
	"	float most = max(wide, pixel * 0.6);\n"
	"	return (1.0 - smoothstep(most - pixel * 0.5, most + pixel * 0.5, abs(away))) * wide / most;\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	float pixel = max(length(vec2(dFdx(at.x), dFdy(at.x))), 0.001), away = length(at);\n"
	"	vec3 ink = mix(vec3(0.42, 0.78, 1.0), vec3(1.0, 0.16, 0.10), target);\n"
	"	float light, dark;\n"
	"	if (kind == 0)\n"
	"	{\n"
	/* (from the top, clockwise, 0 to 1) */
	"		float turn = fract(atan(at.x, at.y) / 6.2831853 + 1.0);\n"
	"		float full = 1.0 - smoothstep(loaded - 0.004, loaded + 0.004, turn);\n"
	"		float grown = 3.6 + 0.9 * (1.0 - ready) * step(0.001, ready);\n"
	"		light = loaded < 1.0 ? line(away - 3.6, 0.13, pixel) * mix(0.16, 0.95, full) : line(away - grown, 0.16, pixel) * ready;\n"
	"		dark = loaded < 1.0 ? line(away - 3.6, 0.24, pixel) : 0.0;\n"
	"	}\n"
	"	else if (kind == 2)\n"
	"	{\n"
	/* (four short arcs on the diagonals, between the lines of a cross, out
	   where the bullets stray to) */
	"		float side = abs(abs(at.x) - abs(at.y)) * 0.7071;\n"
	"		light = line(away - spread, 0.09, pixel) * (1.0 - smoothstep(0.42, 0.48, side));\n"
	"		dark = line(away - spread, 0.18, pixel) * (1.0 - smoothstep(0.50, 0.56, side));\n"
	"	}\n"
	"	else\n"
	"	{\n"
	/* (four arcs, open where the lines of a cross would be) */
	"		float open = min(abs(at.x), abs(at.y));\n"
	"		light = line(away - 1.5, 0.07, pixel) * smoothstep(0.38, 0.44, open);\n"
	"		dark = line(away - 1.5, 0.16, pixel) * smoothstep(0.30, 0.36, open);\n"
	"	}\n"
	"	light *= shown;\n"
	"	dark *= shown * 0.35;\n"
	"	if (light + dark <= 0.0)\n"
	"		discard;\n"
	"	colour = vec4(ink * light, max(light, dark));\n"
	"}\n";

static int vr_tank_gl_ready(void)
{
	GLuint vertex, fragment;

	if (marks.tried)
		return marks.program != 0;
	if (!xgpu_gl_ready())
		return 0;
	marks.tried = 1;
	vertex = xgpu_compile_shader(GL_VERTEX_SHADER, mark_vertex, "tank");
	fragment = xgpu_compile_shader(GL_FRAGMENT_SHADER, mark_fragment, "tank");
	marks.program = vertex && fragment ? xgpu_link_program(vertex, fragment, "tank") : 0;
	if (marks.program)
		glGenVertexArrays(1, &marks.array);
	return marks.program != 0;
}

void vr_tank_gl_mark(const struct vr_tank_mark *mark)
{
	unsigned int framebuffer, depth_format, copy_source;
	int size[2], viewport[4];
	float pixel_center[2];
	GLuint program;

	/* (behind the eye: nothing to draw) */
	if (!(mark->shown > 0.0f) || !(mark->middle[3] > 0.0f) || !vr_tank_gl_ready() ||
		!xgpu_gl_scene_target(&framebuffer, size, &depth_format, &copy_source, viewport, pixel_center))
	{
		return;
	}
	program = marks.program;
	glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
	glDepthRange(0.0, 1.0);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);
	glEnable(GL_BLEND);
	glBlendEquation(GL_FUNC_ADD);
	glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	glUseProgram(program);
	glUniform4fv(glGetUniformLocation(program, "middle"), 1, mark->middle);
	glUniform4fv(glGetUniformLocation(program, "right"), 1, mark->right);
	glUniform4fv(glGetUniformLocation(program, "up"), 1, mark->up);
	glUniform1f(glGetUniformLocation(program, "reach"), VR_TANK_MARK_HALF);
	glUniform1i(glGetUniformLocation(program, "kind"), mark->kind);
	glUniform1f(glGetUniformLocation(program, "shown"), mark->shown);
	glUniform1f(glGetUniformLocation(program, "loaded"), mark->loaded);
	glUniform1f(glGetUniformLocation(program, "ready"), mark->ready);
	glUniform1f(glGetUniformLocation(program, "spread"), mark->spread);
	glUniform1f(glGetUniformLocation(program, "target"), mark->target ? 1.0f : 0.0f);
	glBindVertexArray(marks.array);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	xgpu_gl_end_external_pass();
}

#endif
