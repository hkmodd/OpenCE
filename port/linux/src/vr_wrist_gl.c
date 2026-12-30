/*
VR_WRIST_GL.C

The armour's display over the left wrist (vr.wrist), a sheet of light 12 by
6.6 centimetres: the time, the shield, the health in eight parts, the grenades
of each kind and the weapon's rounds. Drawn over the world, as the hands are,
and among them by their depth. No words: it is read in any language.
*/

#ifndef HALO_GLES

#include "platform.h"
#include "gl.h"
#include "xgpu.h"
#include "text_hires.h"
#include "vr_wrist.h"

#include <stdlib.h>

/* the ten figures in a picture of their font, each in the middle of its cell */
#define VR_WRIST_CELL 64
#define VR_WRIST_HIGH 80
#define VR_WRIST_CAPITALS 56
#define VR_WRIST_BASE 68
/* the hands' pixels (vr_hook_gl.c) */
#define VR_WRIST_STENCIL_HANDS 1

static struct
{
	int tried;
	GLuint program, array, figures;
} wrist;

static const char wrist_vertex[] =
	"#version 330 core\n"
	"uniform mat4 clip;\n"
	"uniform vec4 middle;\n"
	"uniform vec4 right;\n"
	"uniform vec4 up;\n"
	"uniform vec4 state;\n"
	"uniform float reversed;\n"
	"out vec2 p;\n"
	"void main()\n"
	"{\n"
	"	vec2 corner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0;\n"
	/* (it opens from a line) */
	"	float open = 1.0 - (1.0 - state.z) * (1.0 - state.z);\n"
	"	p = corner * vec2(6.4, 3.7);\n"
	"	gl_Position = clip * vec4(middle.xyz + right.xyz * p.x + up.xyz * p.y * open, 1.0);\n"
	"	if (reversed > 0.5)\n"
	"		gl_Position.z = gl_Position.w - gl_Position.z;\n"
	"}\n";

static const char wrist_fragment[] =
	"#version 330 core\n"
	"in vec2 p;\n"
	/* the shield, the health, how much is lit, a slow beat */
	"uniform vec4 state;\n"
	/* the grenades of each kind, the hour and the minute; the rounds */
	"uniform vec4 counts;\n"
	"uniform vec4 rounds;\n"
	"uniform sampler2D figures;\n"
	"out vec4 colour;\n"
	"const vec3 ink = vec3(0.45, 0.80, 1.0);\n"
	"const vec3 amber = vec3(1.0, 0.55, 0.14);\n"
	"const vec3 over = vec3(0.50, 1.0, 0.62);\n"
	"float pixel;\n"
	"float fill(float away)\n"
	"{\n"
	"	return 1.0 - smoothstep(-pixel * 0.6, pixel * 0.6, away);\n"
	"}\n"
	"float line(float away, float wide)\n"
	"{\n"
	"	float most = max(wide, pixel * 0.6);\n"
	"	return (1.0 - smoothstep(most - pixel * 0.5, most + pixel * 0.5, abs(away))) * wide / most;\n"
	"}\n"
	"float box(vec2 q, vec2 most, float bend)\n"
	"{\n"
	"	vec2 away = abs(q) - most + bend;\n"
	"	return length(max(away, 0.0)) + min(max(away.x, away.y), 0.0) - bend;\n"
	"}\n"
	/* a bar with its ends aslant */
	"float slant(vec2 q, vec2 most)\n"
	"{\n"
	"	return max(abs(q.x - q.y * 0.5) - most.x, abs(q.y) - most.y);\n"
	"}\n"
	"float figure(vec2 q, int which, float high)\n"
	"{\n"
	"	float scale = 56.0 / high;\n"
	"	vec2 texel = vec2(32.0 + q.x * scale, 40.0 - q.y * scale);\n"
	"	if (texel.x < 1.0 || texel.x > 63.0 || texel.y < 1.0 || texel.y > 79.0)\n"
	"		return 0.0;\n"
	"	return textureLod(figures, vec2(texel.x + 64.0 * float(which), texel.y) / vec2(640.0, 80.0),\n"
	"		clamp(log2(pixel * scale), 0.0, 3.0)).r;\n"
	"}\n"
	/* a number, its first figure's left here; no fewer figures than `least` */
	"float number(vec2 q, int value, int least, float high)\n"
	"{\n"
	"	int many = max(value > 999 ? 4 : value > 99 ? 3 : value > 9 ? 2 : 1, least), tens = 1;\n"
	"	float apart = high * 0.78;\n"
	"	int place = int(floor(q.x / apart));\n"
	"	if (place < 0 || place >= many)\n"
	"		return 0.0;\n"
	"	for (int i = place + 1; i < many; i++)\n"
	"		tens *= 10;\n"
	"	return figure(vec2(q.x - (float(place) + 0.5) * apart, q.y), (value / tens) % 10, high);\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	pixel = max(length(vec2(length(dFdx(p)), length(dFdy(p)))) * 0.7071, 0.001);\n"
	"	float sheet = box(p, vec2(6.0, 3.3), 0.5);\n"
	"	vec3 light = ink * (0.05 + 0.03 * p.y / 3.3) * fill(sheet);\n"
	/* (its frame, bright at the corners) */
	"	float corners = smoothstep(4.2, 5.4, abs(p.x)) * smoothstep(1.7, 2.7, abs(p.y));\n"
	"	light += ink * line(sheet, 0.045) * (0.22 + 0.78 * corners);\n"
	"	light += ink * 0.10 * exp(-max(sheet, 0.0) / 0.12) * step(0.0, sheet);\n"
	/* the time */
	"	light += ink * 0.85 * (number(p - vec2(-5.3, 2.25), int(counts.z), 2, 0.95) +\n"
	"		number(p - vec2(-3.45, 2.25), int(counts.w), 2, 0.95));\n"
	"	light += ink * 0.85 * fill(length(vec2(p.x + 3.63, abs(p.y - 2.25) - 0.22)) - 0.085);\n"
	/* the shield: what is over the whole, over it */
	"	vec2 q = p - vec2(0.0, 0.85);\n"
	"	float share = (q.x - q.y * 0.5 + 5.1) / 10.2, bar = slant(q, vec2(5.1, 0.42));\n"
	"	float low = 1.0 - smoothstep(0.20, 0.28, state.x);\n"
	"	vec3 tone = mix(ink, amber, low);\n"
	"	light += tone * line(slant(q, vec2(5.3, 0.62)), 0.04) * (0.55 + 0.45 * low * state.w);\n"
	"	light += tone * 0.85 * fill(bar) * fill((share - state.x) * 10.2);\n"
	"	light += tone * 0.08 * fill(bar);\n"
	"	light = mix(light, over * 0.95, fill(bar) * fill((share - state.x + 1.0) * 10.2) * step(1.001, state.x));\n"
	"	light = mix(light, vec3(1.0), 0.75 * fill(bar) * fill((share - state.x + 2.0) * 10.2) * step(2.001, state.x));\n"
	/* the health */
	"	float along = (p.x + 5.2) / 1.3, part = floor(along);\n"
	"	if (part >= 0.0 && part < 8.0)\n"
	"	{\n"
	"		vec2 r = vec2((fract(along) - 0.5) * 1.3, p.y + 0.45);\n"
	"		float hurt = 1.0 - smoothstep(0.30, 0.42, state.y), full = clamp(state.y * 8.0 - part, 0.0, 1.0);\n"
	"		light += mix(ink, amber, hurt) * fill(slant(r, vec2(0.48, 0.26))) * (0.10 + 0.75 * full);\n"
	"	}\n"
	/* the grenades: a frag, a plasma */
	"	vec2 g = p - vec2(-4.75, -2.05);\n"
	"	float shape = min(box(g + vec2(0.0, 0.10), vec2(0.40, 0.48), 0.28), box(g - vec2(0.0, 0.50), vec2(0.18, 0.14), 0.05));\n"
	"	float there = counts.x > 0.5 ? 1.0 : 0.30;\n"
	"	light += ink * there * (line(shape, 0.05) + 0.25 * fill(shape) + number(p - vec2(-4.0, -2.05), int(counts.x), 1, 1.05));\n"
	"	g = p - vec2(-1.75, -2.05);\n"
	"	shape = length(g) - 0.52;\n"
	"	there = counts.y > 0.5 ? 1.0 : 0.30;\n"
	"	light += ink * there * (line(shape, 0.05) + 0.55 * exp(-dot(g, g) / 0.05) + number(p - vec2(-0.95, -2.05), int(counts.y), 1, 1.05));\n"
	/* the rounds in the weapon, and those carried, smaller */
	"	if (rounds.x > -0.5)\n"
	"	{\n"
	"		light += ink * number(p - vec2(0.75, -2.05), int(rounds.x), 2, 1.05);\n"
	"		if (rounds.y > -0.5)\n"
	"			light += ink * 0.5 * fill(box(p - vec2(2.75, -2.05), vec2(0.035, 0.5), 0.0)) +\n"
	"				ink * 0.6 * number(p - vec2(3.05, -2.15), int(rounds.y), 2, 0.8);\n"
	/* (a battery: its charge, and a cell that empties) */
	"		else\n"
	"		{\n"
	"			vec2 b = p - vec2(4.35, -2.05);\n"
	"			light += ink * (line(box(b, vec2(0.95, 0.38), 0.08), 0.04) + 0.8 * fill(box(b - vec2(1.05, 0.0), vec2(0.07, 0.16), 0.02)) +\n"
	"				0.75 * fill(box(b, vec2(0.82, 0.25), 0.02)) * fill(b.x + 0.82 - 1.64 * rounds.x / 100.0));\n"
	"		}\n"
	"	}\n"
	/* (a dark breath behind it, for a bright sky) */
	"	float shown = smoothstep(0.2, 1.0, state.z);\n"
	"	colour = vec4(light, 0.55 * fill(sheet)) * shown;\n"
	"}\n";

static void vr_wrist_gl_figures(void)
{
	unsigned char *pixels = calloc(10 * VR_WRIST_CELL, VR_WRIST_HIGH);
	char figure[2] = { 0, 0 };
	int index;
	GLint alignment = 4;

	for (index = 0; pixels && index < 10; index++)
	{
		int wide;

		figure[0] = (char)('0' + index);
		wide = text_hires_line(figure, VR_WRIST_CAPITALS, NULL, 0, 0, 0);
		if (wide > 0 && wide < VR_WRIST_CELL)
		{
			text_hires_line(figure, VR_WRIST_CAPITALS,
				pixels + index * VR_WRIST_CELL + (VR_WRIST_CELL - wide) / 2 + (VR_WRIST_HIGH - VR_WRIST_BASE - 8) * 10 * VR_WRIST_CELL,
				10 * VR_WRIST_CELL, wide, VR_WRIST_BASE);
		}
	}
	glGenTextures(1, &wrist.figures);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, wrist.figures);
	glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 10 * VR_WRIST_CELL, VR_WRIST_HIGH, 0, GL_RED, GL_UNSIGNED_BYTE, pixels);
	glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
	glGenerateMipmap(GL_TEXTURE_2D);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	free(pixels);
}

static void vr_wrist_gl_program(void)
{
	GLuint vertex = xgpu_compile_shader(GL_VERTEX_SHADER, wrist_vertex, "wrist's display");
	GLuint fragment = xgpu_compile_shader(GL_FRAGMENT_SHADER, wrist_fragment, "wrist's display");

	wrist.tried = 1;
	wrist.program = vertex && fragment ? xgpu_link_program(vertex, fragment, "wrist's display") : 0;
	if (wrist.program)
	{
		glGenVertexArrays(1, &wrist.array);
		vr_wrist_gl_figures();
	}
}

void vr_wrist_gl_draw(const struct vr_wrist_view *view)
{
	unsigned int framebuffer, depth_format, copy_source;
	int size[2], viewport[4], pass;
	float pixel_center[2], state[4], counts[4], rounds[4];
	GLuint program;

	if (!xgpu_gl_ready())
		return;
	if (!wrist.tried)
		vr_wrist_gl_program();
	program = wrist.program;
	if (!program || !xgpu_gl_scene_target(&framebuffer, size, &depth_format, &copy_source, viewport, pixel_center))
	{
		xgpu_gl_end_external_pass();
		return;
	}
	state[0] = view->shield;
	state[1] = view->health;
	state[2] = view->lit;
	state[3] = view->beat;
	counts[0] = (float)view->grenades[0];
	counts[1] = (float)view->grenades[1];
	counts[2] = (float)view->clock[0];
	counts[3] = (float)view->clock[1];
	rounds[0] = (float)view->rounds[0];
	rounds[1] = (float)view->rounds[1];
	rounds[2] = rounds[3] = 0.0f;
	glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
	glDepthRange(0.0, 1.0);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_CULL_FACE);
	glEnable(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);
	glEnable(GL_STENCIL_TEST);
	glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
	glEnable(GL_BLEND);
	glBlendEquation(GL_FUNC_ADD);
	glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, wrist.figures);
	glBindSampler(0, 0);
	glUseProgram(program);
	glUniform1i(glGetUniformLocation(program, "figures"), 0);
	glUniformMatrix4fv(glGetUniformLocation(program, "clip"), 1, GL_FALSE, view->clip);
	glUniform1f(glGetUniformLocation(program, "reversed"), xgpu_reversed_depth ? 1.0f : 0.0f);
	glUniform4fv(glGetUniformLocation(program, "middle"), 1, view->middle);
	glUniform4fv(glGetUniformLocation(program, "right"), 1, view->right);
	glUniform4fv(glGetUniformLocation(program, "up"), 1, view->up);
	glUniform4fv(glGetUniformLocation(program, "state"), 1, state);
	glUniform4fv(glGetUniformLocation(program, "counts"), 1, counts);
	glUniform4fv(glGetUniformLocation(program, "rounds"), 1, rounds);
	glBindVertexArray(wrist.array);
	/* over the world, whose depths are not the hands'; and before or behind
	the hands by theirs */
	for (pass = 0; pass < 2; pass++)
	{
		glStencilFunc(pass ? GL_EQUAL : GL_NOTEQUAL, VR_WRIST_STENCIL_HANDS, VR_WRIST_STENCIL_HANDS);
		glDepthFunc(pass ? (xgpu_reversed_depth ? GL_GEQUAL : GL_LEQUAL) : GL_ALWAYS);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	}
	glDisable(GL_STENCIL_TEST);
	xgpu_gl_end_external_pass();
}

#endif
