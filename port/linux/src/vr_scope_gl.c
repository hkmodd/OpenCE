/*
VR_SCOPE_GL.C

The sniper rifle's scope lit (display.vr): the black glass plate its model
has at the scope's back is the screen that shows the zoomed world, drawn in
each eye's picture on the plate itself, where the weapon is this frame. What
is nearer than the plate, a hand's finger, passes before it.

The picture fills the plate up to the red lamp its texture has ("IR"), which
burns while the night vision is on. The night vision is the weapon's own
(units.c), whose filter the game lays over the whole screen: here it is the
scope's picture alone, light gathered and shown green.
*/

#ifndef HALO_GLES

#include "platform.h"
#include "gl.h"
#include "xgpu.h"
#include "vr_scope_gl.h"

static struct
{
	int tried;
	GLuint program, array, buffer;
} scope_glass;

static const char scope_vertex[] =
	"#version 330 core\n"
	"layout(location = 0) in vec3 place;\n"
	"uniform mat4 clip;\n"
	"uniform float reversed;\n"
	"out vec2 at;\n"
	"void main()\n"
	"{\n"
	"	at = vec2(-place.y, place.z);\n"
	"	gl_Position = clip * vec4(place, 1.0);\n"
	"	if (reversed > 0.5)\n"
	"		gl_Position.z = gl_Position.w - gl_Position.z;\n"
	"}\n";

/* (at: to the right and up, centimetres; the outline is the plate's own
corners, clockwise, cut where the picture ends) */
static const char scope_fragment[] =
	"#version 330 core\n"
	"in vec2 at;\n"
	"uniform sampler2D picture;\n"
	"uniform sampler2D marks;\n"
	"uniform float lit;\n"
	"uniform float night;\n"
	"uniform float lamp;\n"
	"out vec4 colour;\n"
	"const vec2 corner[9] = vec2[9](vec2(-1.05, 10.90), vec2(6.05, 10.90), vec2(6.05, 6.66), vec2(-1.05, 6.66),\n"
	"	vec2(-1.79, 7.02), vec2(-2.11, 7.72), vec2(-2.36, 8.78), vec2(-2.11, 9.84), vec2(-1.77, 10.56));\n"
	"void main()\n"
	"{\n"
	/* how far inside the outline (centimetres; outside, less than 0) */
	"	float inside = 10.0;\n"
	"	for (int i = 0; i < 9; i++)\n"
	"	{\n"
	"		vec2 side = normalize(corner[(i + 1) % 9] - corner[i]);\n"
	"		inside = min(inside, dot(at - corner[i], vec2(side.y, -side.x)));\n"
	"	}\n"
	"	float soft = max(fwidth(inside), 0.002);\n"
	/* it lights from its middle line up and down */
	"	float middle = abs(at.y - 8.78) / 2.12;\n"
	"	float open = smoothstep(0.0, 0.8, lit);\n"
	"	float shown = smoothstep(0.05 - soft, 0.05 + soft, inside) * step(middle, open) * step(0.001, lit);\n"
	"	vec2 place = vec2((at.x + 2.36) / 8.41, (at.y - 6.66) / 4.24);\n"
	"	vec3 seen = texture(picture, place).rgb;\n"
	"	float light = dot(seen, vec3(0.30, 0.59, 0.11));\n"
	/* (the light of the whole picture, its smallest mipmap, sets how much) */
	"	float around = dot(textureLod(picture, vec2(0.5), 12.0).rgb, vec3(0.30, 0.59, 0.11));\n"
	"	float gathered = 1.0 - exp(-light * clamp(0.75 / max(around, 0.001), 1.6, 16.0));\n"
	"	vec3 green = mix(vec3(0.03, 0.62, 0.12), vec3(0.62, 1.0, 0.66), gathered * gathered);\n"
	"	seen = mix(seen, green * (0.02 + 0.98 * gathered), night);\n"
	"	vec4 mark = texture(marks, vec2(place.x, 1.0 - place.y));\n"
	"	seen = seen * (1.0 - mark.a) + mark.rgb;\n"
	/* glass: a little darker into its corners, its edge faintly lit */
	"	seen *= 1.0 - 0.35 * exp(-inside / 0.12);\n"
	"	seen += vec3(0.10, 0.32, 0.22) * exp(-abs(inside - 0.06) / 0.03) * 0.6;\n"
	"	seen += vec3(0.5, 1.0, 0.8) * (1.0 - smoothstep(0.55, 1.0, lit)) * 0.6;\n"
	/* the lamp, an arch, and its glow on the plate */
	"	vec2 off = at - vec2(7.15, 8.88);\n"
	"	float away = off.y > 0.0 ? length(off) : max(abs(off.x), -off.y * 1.14);\n"
	"	vec3 red = vec3(1.0, 0.13, 0.06) * lamp * (0.75 * (1.0 - smoothstep(0.55, 0.80, away)) + 0.30 * exp(-away / 0.45));\n"
	"	red *= step(at.x, 9.39) * (1.0 - shown);\n"
	"	if (shown <= 0.0 && lamp <= 0.0)\n"
	"		discard;\n"
	"	colour = vec4(seen * shown + red, shown);\n"
	"}\n";

static int vr_scope_gl_ready(void)
{
	static const float corners[4][3] =
	{
		{ VR_SCOPE_PLATE_BACK - VR_SCOPE_PLATE_BEFORE, VR_SCOPE_PLATE_LEFT, VR_SCOPE_PLATE_TOP },
		{ VR_SCOPE_PLATE_BACK - VR_SCOPE_PLATE_BEFORE, VR_SCOPE_PLATE_RIGHT, VR_SCOPE_PLATE_TOP },
		{ VR_SCOPE_PLATE_BACK - VR_SCOPE_PLATE_BEFORE, VR_SCOPE_PLATE_LEFT, VR_SCOPE_PLATE_BOTTOM },
		{ VR_SCOPE_PLATE_BACK - VR_SCOPE_PLATE_BEFORE, VR_SCOPE_PLATE_RIGHT, VR_SCOPE_PLATE_BOTTOM },
	};
	GLuint vertex, fragment;
	GLint bound = 0;

	if (scope_glass.tried)
		return scope_glass.program != 0;
	if (!xgpu_gl_ready())
		return 0;
	scope_glass.tried = 1;
	vertex = xgpu_compile_shader(GL_VERTEX_SHADER, scope_vertex, "scope");
	fragment = xgpu_compile_shader(GL_FRAGMENT_SHADER, scope_fragment, "scope");
	scope_glass.program = vertex && fragment ? xgpu_link_program(vertex, fragment, "scope") : 0;
	if (!scope_glass.program)
		return 0;
	/* (the array holds its buffer; the game's streams expect theirs bound) */
	glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bound);
	glGenVertexArrays(1, &scope_glass.array);
	glGenBuffers(1, &scope_glass.buffer);
	glBindVertexArray(scope_glass.array);
	glBindBuffer(GL_ARRAY_BUFFER, scope_glass.buffer);
	glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, NULL);
	glBindBuffer(GL_ARRAY_BUFFER, (GLuint)bound);
	return 1;
}

void vr_scope_gl_draw(const struct vr_scope_glass *glass)
{
	unsigned int framebuffer, depth_format, copy_source;
	int size[2], viewport[4];
	float pixel_center[2];
	GLuint program;

	if (!vr_scope_gl_ready() || !glass->picture || !glass->marks ||
		!xgpu_gl_scene_target(&framebuffer, size, &depth_format, &copy_source, viewport, pixel_center))
	{
		return;
	}
	program = scope_glass.program;
	glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
	glDepthRange(0.0, 1.0);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_STENCIL_TEST);
	glDepthMask(GL_FALSE);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(xgpu_reversed_depth ? GL_GEQUAL : GL_LEQUAL);
	glEnable(GL_BLEND);
	glBlendEquation(GL_FUNC_ADD);
	glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	glUseProgram(program);
	glUniformMatrix4fv(glGetUniformLocation(program, "clip"), 1, GL_FALSE, glass->clip);
	glUniform1f(glGetUniformLocation(program, "reversed"), xgpu_reversed_depth ? 1.0f : 0.0f);
	glUniform1f(glGetUniformLocation(program, "lit"), glass->lit);
	glUniform1f(glGetUniformLocation(program, "night"), glass->night);
	glUniform1f(glGetUniformLocation(program, "lamp"), glass->lamp);
	glUniform1i(glGetUniformLocation(program, "picture"), 0);
	glUniform1i(glGetUniformLocation(program, "marks"), 1);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, glass->marks);
	glBindSampler(1, 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, glass->picture);
	glBindSampler(0, 0);
	glBindVertexArray(scope_glass.array);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	xgpu_gl_end_external_pass();
}

#endif
