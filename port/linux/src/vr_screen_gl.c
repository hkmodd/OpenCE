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

What it shows is little: its rim, a compass along its top and a level line on
each side of the aim. All but the rim is at
infinity, by the direction from the eye and not by the place on the glass:
the glass is a third of a metre away, and lines on it would be seen double
by eyes that look at the ground ahead. The level line is the world's own:
it stays with the ground as the vehicle pitches and rolls.

Under the glass is the display the vehicle's model has, a shield 52 cm wide
painted in the hood's lining a metre away: the game's own mask lights its
edge and its lamps (vr_render_cockpit_material), and the speed is drawn on
it, on the hull's own triangles, inside its painted edge: a number, and
round the edge how much of the vehicle's most it is.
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
	_screen_display,
	NUMBER_OF_SCREEN_PROGRAMS
};

static struct
{
	int tried;
	GLuint programs[NUMBER_OF_SCREEN_PROGRAMS];
	GLuint array, buffers[2];
	int glass_indices, indices;
	GLuint display_array, display_buffer;
	int display_corners;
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
	"	light += ink * marks * opened * inside;\n"
	"	colour = vec4(light, veil * 0.5 + marks * opened * inside * 0.35);\n"
	"}\n";

/* (the outline: the right half of what the lining's bitmap has painted, up
its fold and down, in the model: aside and up, metres) */
static const char display_text[] =
	"#version 330 core\n"
	"in vec3 at;\n"
	"uniform float open;\n"
	"uniform float speed;\n"
	"uniform float kilometres;\n"
	"uniform vec4 seat;\n"
	"out vec4 colour;\n"
	"const vec3 ink = vec3(0.30, 1.0, 0.95);\n"
	"const vec2 shield[12] = vec2[12](vec2(0.0, 0.869), vec2(0.084, 0.895), vec2(0.151, 0.877), vec2(0.204, 0.863),\n"
	"	vec2(0.231, 0.831), vec2(0.258, 0.813), vec2(0.257, 0.715), vec2(0.247, 0.670), vec2(0.220, 0.644),\n"
	"	vec2(0.175, 0.635), vec2(0.122, 0.618), vec2(0.0, 0.601));\n"
	/* how far inside the outline (metres; outside, less than 0) */
	"float inside(vec2 p)\n"
	"{\n"
	"	float nearest = 1.0;\n"
	"	bool within = false;\n"
	"	for (int i = 0; i < 11; i++)\n"
	"	{\n"
	"		vec2 a = shield[i], b = shield[i + 1], side = b - a, off = p - a;\n"
	"		nearest = min(nearest, length(off - side * clamp(dot(off, side) / dot(side, side), 0.0, 1.0)));\n"
	"		if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (p.y - a.y) * side.x / side.y)\n"
	"			within = !within;\n"
	"	}\n"
	"	return within ? nearest : -nearest;\n"
	"}\n"
	/* a stroke from a to b, as wide as `wide` each way */
	"float stroke(vec2 p, vec2 a, vec2 b, float wide, float pixel)\n"
	"{\n"
	"	vec2 side = b - a, off = p - a;\n"
	"	float away = length(off - side * clamp(dot(off, side) / dot(side, side), 0.0, 1.0));\n"
	"	return 1.0 - smoothstep(wide - pixel * 0.5, wide + pixel * 0.5, away);\n"
	"}\n"
	/* a figure 1.5 wide and 3 high (degrees and a half) about the origin: its strokes, from
	   the top around by the right, and the middle's */
	"const int figures[10] = int[10](63, 6, 91, 79, 102, 109, 125, 7, 127, 111);\n"
	"float figure(vec2 p, int value, float pixel)\n"
	"{\n"
	"	int strokes = figures[value];\n"
	"	float drawn = 0.0, x = 0.75, y = 1.5, g = 0.13, w = 0.12;\n"
	"	if ((strokes & 1) != 0) drawn = max(drawn, stroke(p, vec2(-x + g, y), vec2(x - g, y), w, pixel));\n"
	"	if ((strokes & 2) != 0) drawn = max(drawn, stroke(p, vec2(x, y - g), vec2(x, g), w, pixel));\n"
	"	if ((strokes & 4) != 0) drawn = max(drawn, stroke(p, vec2(x, -g), vec2(x, -y + g), w, pixel));\n"
	"	if ((strokes & 8) != 0) drawn = max(drawn, stroke(p, vec2(-x + g, -y), vec2(x - g, -y), w, pixel));\n"
	"	if ((strokes & 16) != 0) drawn = max(drawn, stroke(p, vec2(-x, -g), vec2(-x, -y + g), w, pixel));\n"
	"	if ((strokes & 32) != 0) drawn = max(drawn, stroke(p, vec2(-x, y - g), vec2(-x, g), w, pixel));\n"
	"	if ((strokes & 64) != 0) drawn = max(drawn, stroke(p, vec2(-x + g, 0.0), vec2(x - g, 0.0), w, pixel));\n"
	"	return drawn;\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	vec2 place = vec2(-at.y, at.z + seat.y);\n"
	"	float ahead = at.x + seat.x, edge = inside(vec2(abs(place.x), place.y));\n"
	/* (the wall it is painted on alone, not what is under or past it) */
	"	if (edge < 0.0 || ahead < 0.75 || ahead > 1.06)\n"
	"		discard;\n"
	/* upright and as large wherever on the bent wall it falls: by the way from
	   the seat's eyes, not by the place */
	"	vec3 way = normalize(at);\n"
	"	vec2 seen = vec2(degrees(atan(-way.y, way.x)), degrees(asin(clamp(way.z, -1.0, 1.0))) + 17.5) / 1.5;\n"
	"	float pixel = max(length(vec2(dFdx(seen.y), dFdy(seen.y))), 0.001);\n"
	"	int whole = int(clamp(kilometres + 0.5, 0.0, 999.0));\n"
	"	int count = whole > 99 ? 3 : whole > 9 ? 2 : 1;\n"
	"	float drawn = 0.0;\n"
	"	for (int i = 0; i < count; i++)\n"
	"	{\n"
	"		drawn = max(drawn, figure(seen - vec2((float(count - 1) * 0.5 - float(i)) * 2.2, 0.0), whole % 10, pixel));\n"
	"		whole /= 10;\n"
	"	}\n"
	/* round the edge, from the foot's left over the top to its right */
	"	float around = (degrees(atan(place.x, place.y - 0.745)) + 140.0) / 280.0;\n"
	"	float soft = max(fwidth(edge), 0.0005);\n"
	"	float band = smoothstep(0.022 - soft, 0.022 + soft, edge) * (1.0 - smoothstep(0.034 - soft, 0.034 + soft, edge));\n"
	"	float marks = step(0.0, around) * step(around, 1.0) * band * (around < speed ? 0.85 : 0.14);\n"
	"	float shown = smoothstep(0.55, 1.0, open), glow = 0.05 + 0.45 * exp(-edge / 0.006);\n"
	"	float light = max(drawn, marks) * shown;\n"
	"	colour = vec4(ink * (light + glow * shown * (1.0 - light)), light * 0.6);\n"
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
		static const char *const fragments[NUMBER_OF_SCREEN_PROGRAMS] = { mark_text, picture_text, display_text };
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

/* the glass's place in this picture, and how far it is open, for any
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

/* light laid over the world, behind what is nearer */
static void vr_screen_gl_over(void)
{
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(xgpu_reversed_depth ? GL_GEQUAL : GL_LEQUAL);
	glDisable(GL_STENCIL_TEST);
	glEnable(GL_BLEND);
	glBlendEquation(GL_FUNC_ADD);
	glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
}

void vr_screen_gl_display_store(const float *corners, int count)
{
	GLint bound = 0;

	screen.display_corners = 0;
	if (!count || !xgpu_gl_ready() || !screen.programs[_screen_display])
		return;
	if (!screen.display_array)
	{
		glGenVertexArrays(1, &screen.display_array);
		glGenBuffers(1, &screen.display_buffer);
	}
	glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bound);
	glBindVertexArray(screen.display_array);
	glBindBuffer(GL_ARRAY_BUFFER, screen.display_buffer);
	glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(count * 3 * sizeof(*corners)), corners, GL_STATIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, NULL);
	glBindBuffer(GL_ARRAY_BUFFER, (GLuint)bound);
	xgpu_gl_end_external_pass();
	screen.display_corners = count;
}

void vr_screen_gl_display_draw(const struct vr_screen_view *view)
{
	GLuint program = screen.programs[_screen_display];

	if (!screen.display_corners || !vr_screen_gl_begin(_screen_display, view))
		return;
	glUniform1f(glGetUniformLocation(program, "speed"), view->speed);
	glUniform1f(glGetUniformLocation(program, "kilometres"), view->kilometres);
	glUniform4fv(glGetUniformLocation(program, "seat"), 1, view->seat);
	glBindVertexArray(screen.display_array);
	vr_screen_gl_over();
	glDrawArrays(GL_TRIANGLES, 0, screen.display_corners);
	xgpu_gl_end_external_pass();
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
	vr_screen_gl_over();
	glDrawElements(GL_TRIANGLES, screen.indices, GL_UNSIGNED_SHORT, NULL);
	xgpu_gl_end_external_pass();
}

#endif
