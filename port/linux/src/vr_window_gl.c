/*
VR_WINDOW_GL.C

The window's picture of the headset's view drawn (vr_window.c): one eye's, or
both eyes' as one of them would see it all, and over it what the headset's
runtime lays over the eyes: the HUD, the crosshairs, a scope, a menu.

Past the eye's own edge, each pixel looks along its ray for what the other eye
saw there, from a hand's breadth away to the horizon: the first place where the
other's picture is as near as the ray is. What a near thing hides from the other
eye is passed by, for what is behind it.
*/

#ifndef HALO_GLES

#include "platform.h"
#include "gl.h"
#include "vr_window.h"

#include <string.h>

/* one over the nearest distance looked for (metres), and the steps from there to
the horizon: 9 pixels of a Rift's each */
#define VR_WINDOW_NEAREST "8.0"
#define VR_WINDOW_STEPS "64"
/* what the lens hides is kept as this near, which nothing else is */
#define VR_WINDOW_HIDDEN "10000.0"

static struct
{
	int tried, ready;
	GLuint keep_program, one_program, both_program, layer_program;
	GLuint vertex_array, framebuffer, sampler;
	GLint keep_scale;
	GLint one_view, both_view, both_field, both_across;
	GLint layer_view, layer_shape;
	/* each eye's picture, and how near each of its pixels is */
	GLuint kept[2];
	int width, height;
} window_gl;

/* (the game's glClipControl(GL_UPPER_LEFT) makes clip space's top row 0: a
window's lowest) */
static const char *const window_vertex_text =
	"#version 330 core\n"
	"out vec2 position;\n"
	"void main()\n"
	"{\n"
	"	position = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)) * 2.0 - 1.0;\n"
	"	gl_Position = vec4(position.x, -position.y, 0.0, 1.0);\n"
	"}\n";

static const char *const window_keep_text =
	"#version 330 core\n"
	"uniform sampler2D picture, depths;\n"
	"uniform vec4 scale;\n"
	"out vec4 colour;\n"
	"void main()\n"
	"{\n"
	"	ivec2 pixel = ivec2(gl_FragCoord.xy);\n"
	"	float depth = texelFetch(depths, pixel, 0).r;\n"
	"	colour = vec4(texelFetch(picture, pixel, 0).rgb,\n"
	"		depth == scale.z ? " VR_WINDOW_HIDDEN " : depth * scale.x + scale.y);\n"
	"}\n";

/* (view: the camera's three rays, and the tangents the picture reaches, the last
two those of its first row and its last) */
static const char *const window_one_text =
	"#version 330 core\n"
	"uniform sampler2D picture;\n"
	"uniform vec4 view[4];\n"
	"in vec2 position;\n"
	"out vec4 colour;\n"
	"void main()\n"
	"{\n"
	"	vec3 ray = view[0].xyz + position.x * view[1].xyz + position.y * view[2].xyz;\n"
	"	vec2 place = (ray.xy / -ray.z - view[3].xz) / (view[3].yw - view[3].xz);\n"
	"	colour = vec4(textureLod(picture, place, 0.0).rgb, 1.0);\n"
	"}\n";

static const char *const window_both_text =
	"#version 330 core\n"
	"uniform sampler2D own, other;\n"
	"uniform vec4 view[4];\n"
	"uniform vec4 field;\n"
	"uniform vec4 across[3];\n"
	"in vec2 position;\n"
	"out vec4 colour;\n"
	"const float hidden = " VR_WINDOW_HIDDEN " * 0.5;\n"
	"vec2 place_of(vec2 tangents, vec4 reach)\n"
	"{\n"
	"	return (tangents - reach.xz) / (reach.yw - reach.xz);\n"
	"}\n"
	"bool inside(vec2 place)\n"
	"{\n"
	"	return all(greaterThan(place, vec2(0.0))) && all(lessThan(place, vec2(1.0)));\n"
	"}\n"
	"float near_at(sampler2D eye, vec2 place, vec2 aside)\n"
	"{\n"
	"	vec2 size = vec2(textureSize(eye, 0));\n"
	"	return texelFetch(eye, ivec2(clamp(place * size + aside, vec2(0.0), size - 1.0)), 0).a;\n"
	"}\n"
	"float most_near(sampler2D eye, vec2 place)\n"
	"{\n"
	"	return max(max(near_at(eye, place, vec2(-1.5, 0.0)), near_at(eye, place, vec2(1.5, 0.0))),\n"
	"		max(near_at(eye, place, vec2(0.0, -1.5)), near_at(eye, place, vec2(0.0, 1.5))));\n"
	"}\n"
	/* (how much nearer the other eye's picture is there than the ray, one over
	metres; -1 where it has none) */
	"float past(vec3 ray, float w, out vec2 place)\n"
	"{\n"
	"	vec4 at = vec4(ray, w);\n"
	"	vec3 seen = vec3(dot(across[0], at), dot(across[1], at), dot(across[2], at));\n"
	"	place = vec2(-1.0);\n"
	"	if (seen.z > -0.01)\n"
	"		return -1.0;\n"
	"	place = place_of(seen.xy / -seen.z, field);\n"
	"	float scene = inside(place) ? near_at(other, place, vec2(0.0)) : hidden;\n"
	"	return scene < hidden ? scene - w / -seen.z : -1.0;\n"
	"}\n"
	"bool other_eye(vec3 ray, out vec3 found)\n"
	"{\n"
	"	const float step_length = " VR_WINDOW_NEAREST " / " VR_WINDOW_STEPS ".0;\n"
	"	vec2 place;\n"
	"	for (float w = " VR_WINDOW_NEAREST "; w > 0.0; w -= step_length)\n"
	"	{\n"
	"		float by = past(ray, w, place);\n"
	"		if (by < 0.0)\n"
	"			continue;\n"
	"		float in_it = w, before = w + step_length;\n"
	"		for (int count = 0; count < 6; count++)\n"
	"		{\n"
	"			float middle = (in_it + before) * 0.5, there = past(ray, middle, place);\n"
	"			if (there < 0.0)\n"
	"				before = middle;\n"
	"			else\n"
	"				in_it = middle, by = there;\n"
	"		}\n"
	/* (else it only passes behind something nearer) */
	"		if (by < 0.03 + 0.05 * in_it)\n"
	"		{\n"
	"			past(ray, in_it, place);\n"
	"			found = textureLod(other, place, 0.0).rgb;\n"
	"			return true;\n"
	"		}\n"
	"	}\n"
	"	past(ray, 0.0, place);\n"
	"	found = textureLod(other, place, 0.0).rgb;\n"
	"	return inside(place) && most_near(other, place) < hidden;\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	vec3 ray = view[0].xyz + position.x * view[1].xyz + position.y * view[2].xyz, found;\n"
	"	ray /= -ray.z;\n"
	"	vec2 place = place_of(ray.xy, view[3]);\n"
	"	float share = inside(place) && most_near(own, place) < hidden ?\n"
	"		smoothstep(0.0, 0.02, min(place.x, 1.0 - place.x)) : 0.0;\n"
	"	vec3 mine = share > 0.0 ? textureLod(own, place, 0.0).rgb : vec3(0.0);\n"
	"	if (share < 1.0 && other_eye(ray, found))\n"
	"		mine = mix(found, mine, share);\n"
	"	colour = vec4(mine, 1.0);\n"
	"}\n";

/* (view: where the camera is before the picture, and its rays there; shape: the
picture's width and height, and whether its first row is its top) */
static const char *const window_layer_text =
	"#version 330 core\n"
	"uniform sampler2D picture;\n"
	"uniform vec4 view[4];\n"
	"uniform vec4 shape;\n"
	"in vec2 position;\n"
	"out vec4 colour;\n"
	"void main()\n"
	"{\n"
	"	vec3 ray = view[1].xyz + position.x * view[2].xyz + position.y * view[3].xyz;\n"
	"	vec2 place = (view[0].xy - ray.xy * (view[0].z / ray.z)) / shape.xy + 0.5;\n"
	"	vec2 wide = dFdx(place), high = dFdy(place);\n"
	"	if (ray.z >= 0.0 || any(lessThan(place, vec2(0.0))) || any(greaterThan(place, vec2(1.0))))\n"
	"		discard;\n"
	"	colour = textureGrad(picture, vec2(place.x, shape.z > 0.0 ? 1.0 - place.y : place.y), wide, high);\n"
	"}\n";

static GLuint window_program(const char *fragment_text, const char *first, const char *second)
{
	const char *const texts[2] = { window_vertex_text, fragment_text };
	const GLenum types[2] = { GL_VERTEX_SHADER, GL_FRAGMENT_SHADER };
	GLuint program = glCreateProgram();
	GLint status = 0;
	int index;

	for (index = 0; index < 2; index++)
	{
		GLuint shader = glCreateShader(types[index]);

		glShaderSource(shader, 1, &texts[index], NULL);
		glCompileShader(shader);
		glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
		if (!status)
		{
			char log[512];

			glGetShaderInfoLog(shader, sizeof(log), NULL, log);
			platform_log("vr: the window's shader: %s", log);
		}
		glAttachShader(program, shader);
		glDeleteShader(shader);
	}
	glLinkProgram(program);
	glGetProgramiv(program, GL_LINK_STATUS, &status);
	if (!status)
	{
		glDeleteProgram(program);
		return 0;
	}
	glUseProgram(program);
	glUniform1i(glGetUniformLocation(program, first), 0);
	if (second)
		glUniform1i(glGetUniformLocation(program, second), 1);
	glUseProgram(0);
	return program;
}

static int window_ready(void)
{
	if (window_gl.tried)
		return window_gl.ready;
	window_gl.tried = 1;
	window_gl.keep_program = window_program(window_keep_text, "picture", "depths");
	window_gl.one_program = window_program(window_one_text, "picture", NULL);
	window_gl.both_program = window_program(window_both_text, "own", "other");
	window_gl.layer_program = window_program(window_layer_text, "picture", NULL);
	glGenVertexArrays(1, &window_gl.vertex_array);
	glGenFramebuffers(1, &window_gl.framebuffer);
	/* (a depth buffer's texture: its numbers) */
	glGenSamplers(1, &window_gl.sampler);
	glSamplerParameteri(window_gl.sampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glSamplerParameteri(window_gl.sampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	window_gl.keep_scale = glGetUniformLocation(window_gl.keep_program, "scale");
	window_gl.one_view = glGetUniformLocation(window_gl.one_program, "view");
	window_gl.both_view = glGetUniformLocation(window_gl.both_program, "view");
	window_gl.both_field = glGetUniformLocation(window_gl.both_program, "field");
	window_gl.both_across = glGetUniformLocation(window_gl.both_program, "across");
	window_gl.layer_view = glGetUniformLocation(window_gl.layer_program, "view");
	window_gl.layer_shape = glGetUniformLocation(window_gl.layer_program, "shape");
	window_gl.ready = window_gl.keep_program && window_gl.one_program && window_gl.both_program &&
		window_gl.layer_program;
	return window_gl.ready;
}

/* every pixel of the target bound, width by height, by this program */
static void window_draw(GLuint program, int width, int height)
{
	glViewport(0, 0, width, height);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glUseProgram(program);
	glBindVertexArray(window_gl.vertex_array);
	glDrawArrays(GL_TRIANGLES, 0, 3);
}

static void window_texture(int unit, GLuint texture, GLuint sampler)
{
	glActiveTexture(GL_TEXTURE0 + unit);
	glBindTexture(GL_TEXTURE_2D, texture);
	glBindSampler(unit, sampler);
}

static void window_done(void)
{
	glUseProgram(0);
	window_texture(1, 0, 0);
	window_texture(0, 0, 0);
}

int vr_window_gl_keep(int eye, unsigned int texture, unsigned int depth, int width, int height, const float scale[2],
	float weapon, float nearest)
{
	const float numbers[4] = { scale[0], scale[1], nearest, 0.0f };
	int index;

	if (!window_ready() || width <= 0 || height <= 0)
		return 0;
	if (window_gl.width != width || window_gl.height != height)
	{
		for (index = 0; index < 2; index++)
		{
			if (!window_gl.kept[index])
				glGenTextures(1, &window_gl.kept[index]);
			window_texture(0, window_gl.kept[index], 0);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		}
		window_gl.width = width;
		window_gl.height = height;
	}
	glBindFramebuffer(GL_FRAMEBUFFER, window_gl.framebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, window_gl.kept[eye], 0);
	glDisable(GL_BLEND);
	glDisable(GL_STENCIL_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	window_texture(1, depth, window_gl.sampler);
	window_texture(0, texture, 0);
	glUseProgram(window_gl.keep_program);
	glUniform4fv(window_gl.keep_scale, 1, numbers);
	window_draw(window_gl.keep_program, width, height);
	window_done();
	/* the hands and the weapon, as near as they are: only what is kept of
	their distance is touched, and the depth is not read while it is bound */
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
	glEnable(GL_STENCIL_TEST);
	glStencilFunc(GL_EQUAL, 1, 1);
	glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
	glEnable(GL_BLEND);
	glBlendEquation(GL_FUNC_ADD);
	glBlendColor(0.0f, 0.0f, 0.0f, weapon);
	glBlendFunc(GL_ZERO, GL_CONSTANT_ALPHA);
	glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
	window_draw(window_gl.one_program, width, height);
	window_done();
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glDisable(GL_BLEND);
	glDisable(GL_STENCIL_TEST);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	return 1;
}

int vr_window_gl_draw(unsigned int texture, int own, const struct vr_window_eye eyes[2], float rays[3][3], int width,
	int height)
{
	float view[4][4], field[4], across[3][4];
	int ray;

	if (!window_ready() || (!texture && (!window_gl.kept[0] || !window_gl.kept[1])))
		return 0;
	memset(view, 0, sizeof(view));
	for (ray = 0; ray < 3; ray++)
		memcpy(view[ray], rays[ray], sizeof(rays[ray]));
	memcpy(view[3], eyes[own].tangents, sizeof(view[3]));
	glDisable(GL_BLEND);
	glDisable(GL_STENCIL_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	if (texture)
	{
		window_texture(0, texture, 0);
		glUseProgram(window_gl.one_program);
		glUniform4fv(window_gl.one_view, 4, &view[0][0]);
		window_draw(window_gl.one_program, width, height);
		window_done();
		return 1;
	}
	/* (the pictures kept have their top first) */
	view[3][2] = eyes[own].tangents[3];
	view[3][3] = eyes[own].tangents[2];
	memcpy(field, eyes[!own].tangents, sizeof(field));
	field[2] = eyes[!own].tangents[3];
	field[3] = eyes[!own].tangents[2];
	vr_window_across(&eyes[own], &eyes[!own], across);
	window_texture(1, window_gl.kept[!own], 0);
	window_texture(0, window_gl.kept[own], 0);
	glUseProgram(window_gl.both_program);
	glUniform4fv(window_gl.both_view, 4, &view[0][0]);
	glUniform4fv(window_gl.both_field, 1, field);
	glUniform4fv(window_gl.both_across, 3, &across[0][0]);
	window_draw(window_gl.both_program, width, height);
	window_done();
	return 1;
}

void vr_window_gl_layer(unsigned int texture, const float from[3], float rays[3][3], float across, float high,
	int rows_from_top, int clear, int width, int height)
{
	const float shape[4] = { across, high, rows_from_top ? 1.0f : 0.0f, 0.0f };
	float view[4][4];
	int ray;

	if (!window_ready() || !(across > 0.0f) || !(high > 0.0f))
		return;
	memset(view, 0, sizeof(view));
	memcpy(view[0], from, sizeof(float[3]));
	for (ray = 0; ray < 3; ray++)
		memcpy(view[ray + 1], rays[ray], sizeof(rays[ray]));
	glDisable(GL_STENCIL_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	if (clear)
	{
		/* (the runtime's rule: their colours are already as much of themselves
		as their alpha says) */
		glEnable(GL_BLEND);
		glBlendEquation(GL_FUNC_ADD);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	}
	else
	{
		glDisable(GL_BLEND);
	}
	window_texture(0, texture, 0);
	glUseProgram(window_gl.layer_program);
	glUniform4fv(window_gl.layer_view, 4, &view[0][0]);
	glUniform4fv(window_gl.layer_shape, 1, shape);
	window_draw(window_gl.layer_program, width, height);
	window_done();
	glDisable(GL_BLEND);
}

void vr_window_gl_dispose(void)
{
	if (!window_gl.tried)
		return;
	glDeleteProgram(window_gl.keep_program);
	glDeleteProgram(window_gl.one_program);
	glDeleteProgram(window_gl.both_program);
	glDeleteProgram(window_gl.layer_program);
	glDeleteVertexArrays(1, &window_gl.vertex_array);
	glDeleteFramebuffers(1, &window_gl.framebuffer);
	glDeleteSamplers(1, &window_gl.sampler);
	glDeleteTextures(2, window_gl.kept);
	memset(&window_gl, 0, sizeof(window_gl));
}

#endif
