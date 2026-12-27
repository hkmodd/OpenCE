/*
VR_SCREEN_GL.C

A Ghost's screen drawn (display.vr, vr.vehicle_screen): the glass
port/linux/game/vr_screen.c lays inside its hood.

Twice in each eye's picture. Before the vehicle's hull is drawn, the glass
is marked in the stencil (VR_SCREEN_STENCIL, a bit neither the game nor the
modern shadows use), and the hull is kept out of what is marked
(d3d8_gl.c, halo_vr_screen_hull): the world drawn already and still to be
drawn is seen there. Once the world is, what the screen shows is drawn over
it, behind what is nearer than the glass.

What it shows is little: its rim, a compass along its top, a level line on
each side of the aim and the speed along its foot. All but the rim is at
infinity, by the direction from the eye and not by the place on the glass:
the glass is a third of a metre away, and lines on it would be seen double
by eyes that look at the ground ahead. The level line is the world's own:
it stays with the ground as the vehicle pitches and rolls.
*/

#ifndef HALO_GLES

#include "platform.h"
#include "gl.h"
#include "xgpu.h"
#include "vr_screen_gl.h"

#include <string.h>

enum
{
	_screen_mark,
	_screen_picture,
	NUMBER_OF_SCREEN_PROGRAMS
};

static struct
{
	int tried;
	GLuint programs[NUMBER_OF_SCREEN_PROGRAMS];
	GLuint array, buffers[2];
	int glass_indices, indices;
} screen;

static const char vertex_text[] =
	"#version 330 core\n"
	"layout(location = 0) in vec3 place;\n"
	"layout(location = 1) in vec2 rim;\n"
	"uniform mat4 clip;\n"
	"uniform float reversed;\n"
	"out vec3 at;\n"
	"out vec2 glass;\n"
	"void main()\n"
	"{\n"
	"	at = place;\n"
	"	glass = rim;\n"
	"	gl_Position = clip * vec4(place, 1.0);\n"
	"	if (reversed > 0.5)\n"
	"		gl_Position.z = gl_Position.w - gl_Position.z;\n"
	"}\n";

/* (glass: the degrees inside the edge, and 0 at the middle to 1 at it) */
static const char mark_text[] =
	"#version 330 core\n"
	"in vec3 at;\n"
	"in vec2 glass;\n"
	"uniform float open;\n"
	"out vec4 colour;\n"
	"void main()\n"
	"{\n"
	"	if (glass.y > open)\n"
	"		discard;\n"
	"	colour = vec4(0.0);\n"
	"}\n";

static const char picture_text[] =
	"#version 330 core\n"
	"in vec3 at;\n"
	"in vec2 glass;\n"
	"uniform float open;\n"
	"uniform vec4 eye;\n"
	"uniform vec4 up;\n"
	"uniform float heading;\n"
	"uniform float speed;\n"
	"out vec4 colour;\n"
	"const vec3 rim = vec3(0.42, 0.66, 1.0);\n"
	"const vec3 ink = vec3(0.50, 0.86, 1.0);\n"
	"const vec3 tint = vec3(0.32, 0.22, 0.75);\n"
	/* a line this far from here, this wide each way (degrees), no thinner
	   than a pixel */
	"float line(float away, float wide, float pixel)\n"
	"{\n"
	"	float most = max(wide, pixel * 0.6);\n"
	"	return (1.0 - smoothstep(most - pixel * 0.5, most + pixel * 0.5, abs(away))) * wide / most;\n"
	"}\n"
	"float within(float value, float low, float high, float soft)\n"
	"{\n"
	"	return smoothstep(low - soft, low + soft, value) * (1.0 - smoothstep(high - soft, high + soft, value));\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	vec3 way = normalize(at - eye.xyz);\n"
	"	float right = degrees(atan(-way.y, way.x)), high = degrees(asin(clamp(way.z, -1.0, 1.0)));\n"
	"	float level = degrees(asin(clamp(dot(way, up.xyz), -1.0, 1.0)));\n"
	"	float pixel = max(length(vec2(dFdx(high), dFdy(high))), 0.001);\n"
	"	float opened = smoothstep(0.80, 1.0, open);\n"
	"	float inside = smoothstep(-0.05, 0.05, glass.x);\n"
	"	if (glass.y > open)\n"
	"		discard;\n"
	/* the glass: a breath of colour, more toward its rim */
	"	float veil = inside * (0.015 + 0.10 * exp(-max(glass.x, 0.0) / 2.2));\n"
	"	vec3 light = tint * veil;\n"
	/* the rim, and the edge of the glass as it opens */
	"	light += rim * opened * (0.75 * exp(-glass.x * glass.x / 0.05) + 0.22 * exp(-abs(glass.x) / 0.55)) *\n"
	"		smoothstep(-1.6, -0.9, glass.x);\n"
	"	light += rim * (1.0 - opened) * 0.8 * exp(-(open - glass.y) * 30.0);\n"
	/* the compass: a tick each five degrees, longer each fifteen, a wedge at
	   each quarter */
	"	float faces = degrees(heading) - right;\n"
	"	float five = (fract(faces / 5.0 + 0.5) - 0.5) * 5.0;\n"
	"	float fifteen = (fract(faces / 15.0 + 0.5) - 0.5) * 15.0;\n"
	"	float quarter = (fract(faces / 90.0 + 0.5) - 0.5) * 90.0;\n"
	"	float tall = abs(fifteen) < 1.0 ? 1.5 : 0.7;\n"
	"	float shown = 1.0 - smoothstep(9.0, 14.0, abs(right));\n"
	"	float marks = line(five, 0.05, pixel) * within(high, 17.0, 17.0 + tall, pixel) * 0.7 * shown;\n"
	"	marks = max(marks, (1.0 - smoothstep(-pixel, pixel, abs(quarter) - (high - 18.9) * 0.5)) *\n"
	"		within(high, 18.9, 20.1, pixel) * 0.85 * shown);\n"
	"	marks = max(marks, line(right, 0.07, pixel) * within(high, 15.6, 16.7, pixel) * 0.9);\n"
	/* level with the world, clear of the aim */
	"	float aside = abs(right);\n"
	"	marks = max(marks, line(level, 0.05, pixel) * within(aside, 12.0, 20.0, pixel) * 0.65);\n"
	"	marks = max(marks, line(aside - 12.0, 0.05, pixel) * within(level, -0.8, 0.0, pixel) * 0.65);\n"
	/* the speed, from the middle out */
	"	marks = max(marks, line(high + 9.6, 0.04, pixel) * within(aside, -1.0, 9.0, pixel) * 0.45);\n"
	"	marks = max(marks, line(high + 9.1, 0.18, pixel) * within(aside, -1.0, 9.0 * speed, pixel) *\n"
	"		step(0.01, speed) * 0.75);\n"
	"	light += ink * marks * opened * inside;\n"
	"	colour = vec4(light, veil * 0.5 + marks * opened * inside * 0.35);\n"
	"}\n";

/* the glass as the hood has it (vr_screen.h's vertices and indices, the
first `glass_indices` of them the glass's and the rest its rim's); 0 without
the means to draw it */
int vr_screen_gl_store(
	const void *vertices,
	int vertex_bytes,
	int stride,
	int rim_offset,
	const unsigned short *indices,
	int glass_indices,
	int index_count)
{
	GLint bound = 0;

	if (!xgpu_gl_ready())
		return 0;
	if (!screen.tried)
	{
		static const char *const fragments[NUMBER_OF_SCREEN_PROGRAMS] = { mark_text, picture_text };
		int index;

		screen.tried = 1;
		for (index = 0; index < NUMBER_OF_SCREEN_PROGRAMS; index++)
		{
			GLuint vertex = xgpu_compile_shader(GL_VERTEX_SHADER, vertex_text, "vehicle screen");
			GLuint fragment = xgpu_compile_shader(GL_FRAGMENT_SHADER, fragments[index], "vehicle screen");

			screen.programs[index] = vertex && fragment ? xgpu_link_program(vertex, fragment, "vehicle screen") : 0;
		}
		glGenVertexArrays(1, &screen.array);
		glGenBuffers(2, screen.buffers);
	}
	if (!screen.programs[_screen_mark] || !screen.programs[_screen_picture])
		return 0;
	/* (the array holds its buffers; the game's streams expect theirs bound) */
	glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bound);
	glBindVertexArray(screen.array);
	glBindBuffer(GL_ARRAY_BUFFER, screen.buffers[0]);
	glBufferData(GL_ARRAY_BUFFER, vertex_bytes, vertices, GL_STATIC_DRAW);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, screen.buffers[1]);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(index_count * sizeof(*indices)), indices, GL_STATIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, NULL);
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, (const void *)(size_t)rim_offset);
	glBindBuffer(GL_ARRAY_BUFFER, (GLuint)bound);
	xgpu_gl_end_external_pass();
	screen.glass_indices = glass_indices;
	screen.indices = index_count;
	return 1;
}

/* the glass's place in this picture, and how far it is open, for either
program; 0 with no picture to draw it in */
static int vr_screen_gl_begin(int program, const struct vr_screen_view *view)
{
	unsigned int framebuffer, depth_format, copy_source;
	int size[2], viewport[4];
	float pixel_center[2];

	if (!screen.indices || !xgpu_gl_scene_target(&framebuffer, size, &depth_format, &copy_source, viewport, pixel_center))
		return 0;
	glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
	glDepthRange(0.0, 1.0);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_CULL_FACE);
	glDepthMask(GL_FALSE);
	glUseProgram(screen.programs[program]);
	glUniformMatrix4fv(glGetUniformLocation(screen.programs[program], "clip"), 1, GL_FALSE, view->clip);
	glUniform1f(glGetUniformLocation(screen.programs[program], "reversed"), xgpu_reversed_depth ? 1.0f : 0.0f);
	glUniform1f(glGetUniformLocation(screen.programs[program], "open"), view->open);
	glBindVertexArray(screen.array);
	return 1;
}

/* the glass marked in the stencil, for the hull to stay out of */
int vr_screen_gl_mark(const struct vr_screen_view *view)
{
	if (!vr_screen_gl_begin(_screen_mark, view))
		return 0;
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_BLEND);
	glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
	glEnable(GL_STENCIL_TEST);
	glStencilFunc(GL_ALWAYS, VR_SCREEN_STENCIL, VR_SCREEN_STENCIL);
	glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
	glStencilMask(VR_SCREEN_STENCIL);
	glDrawElements(GL_TRIANGLES, screen.glass_indices, GL_UNSIGNED_SHORT, NULL);
	xgpu_gl_end_external_pass();
	return 1;
}

/* what the screen shows, over the world */
void vr_screen_gl_draw(const struct vr_screen_view *view)
{
	GLuint program = screen.programs[_screen_picture];

	if (!vr_screen_gl_begin(_screen_picture, view))
		return;
	glUniform4fv(glGetUniformLocation(program, "eye"), 1, view->eye);
	glUniform4fv(glGetUniformLocation(program, "up"), 1, view->up);
	glUniform1f(glGetUniformLocation(program, "heading"), view->heading);
	glUniform1f(glGetUniformLocation(program, "speed"), view->speed);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(xgpu_reversed_depth ? GL_GEQUAL : GL_LEQUAL);
	glDisable(GL_STENCIL_TEST);
	glEnable(GL_BLEND);
	glBlendEquation(GL_FUNC_ADD);
	glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	glDrawElements(GL_TRIANGLES, screen.indices, GL_UNSIGNED_SHORT, NULL);
	xgpu_gl_end_external_pass();
}

#endif
