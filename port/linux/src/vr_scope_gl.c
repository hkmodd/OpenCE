/*
VR_SCOPE_GL.C

The sniper rifle's scope lit (display.vr): the black glass plate its model
has at the scope's back is the screen that shows the zoomed world, drawn in
each eye's picture on the plate itself, where the weapon is this frame. What
is nearer than the plate, a hand's finger, passes before it.

The picture fills the plate's glass, and an eye at the scope opens it larger
than the plate (vr_scope_picture). Its marks are the screen's own, for a
headset's few pixels a degree: a cross with a ring and a point where the shot
goes, red on an enemy; the magnification, the range and the rounds left; each
with a dark edge, for snow as for the night.

The lamp is the one the plate's texture has ("IR"): it burns while the night
vision is on, and glows as a hand comes near. On the lit glass it is drawn at
its place, and in the corner of the open picture. The night vision is the
weapon's own (units.c), whose filter the game lays over the whole screen: here
it is the scope's picture alone, light gathered and shown green.
*/

#ifndef HALO_GLES

#include "platform.h"
#include "gl.h"
#include "xgpu.h"
#include "vr_scope_gl.h"

/* the picture's middle, the plate's, and half the largest there is room for */
#define VR_SCOPE_MIDDLE_LEFT ((VR_SCOPE_PLATE_LEFT + VR_SCOPE_PLATE_RIGHT) * 0.5f)
#define VR_SCOPE_MIDDLE_UP ((VR_SCOPE_PLATE_TOP + VR_SCOPE_PLATE_BOTTOM) * 0.5f)
#define VR_SCOPE_MOST_WIDE 7.2f
#define VR_SCOPE_MOST_HIGH 3.8f

/* the shader's letters after the ten digits, and how many its words have */
enum
{
	VR_SCOPE_LETTER_TIMES = 10,
	VR_SCOPE_LETTER_METRES,
	VR_SCOPE_LETTER_DASH,
	VR_SCOPE_LETTER_NONE
};
#define VR_SCOPE_WORD 4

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

/* (at: to the right and up of the node, centimetres) */
static const char scope_fragment[] =
	"#version 330 core\n"
	"in vec2 at;\n"
	"uniform sampler2D picture;\n"
	"uniform vec2 middle;\n"
	"uniform vec2 size;\n"
	"uniform float corner;\n"
	"uniform float opened;\n"
	"uniform float lit;\n"
	"uniform float night;\n"
	"uniform float lamp;\n"
	"uniform float hand;\n"
	"uniform float target;\n"
	"uniform int words[8];\n"
	"uniform vec2 rounds;\n"
	"out vec4 colour;\n"
	"float pixel;\n"
	/* a line `away` from its middle and half as thick as `thick`: how much of the pixel it covers */
	"float line(float away, float thick)\n"
	"{\n"
	"\tthick = max(thick, pixel * 0.55);\n"
	"\treturn 1.0 - smoothstep(thick - pixel * 0.5, thick + pixel * 0.5, away);\n"
	"}\n"
	"float stroke(vec2 p, vec2 a, vec2 b)\n"
	"{\n"
	"\tvec2 along = b - a;\n"
	"\treturn length(p - a - along * clamp(dot(p - a, along) / dot(along, along), 0.0, 1.0));\n"
	"}\n"
	"float box(vec2 p, vec2 half_size, float turn)\n"
	"{\n"
	"\tvec2 q = abs(p) - half_size + turn;\n"
	"\treturn length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - turn;\n"
	"}\n"
	/* the digits, x, m, a dash and nothing: 3 by 5 cells, a bit each, from the lower right */
	"const int glyph[14] = int[14](31599, 11415, 29671, 29647, 23497, 31183, 31215, 29257, 31727, 31695, 2728, 24557, 448, 0);\n"
	"float letter(vec2 p, int which)\n"
	"{\n"
	"\tivec2 cell = ivec2(floor(p));\n"
	"\tif (cell.x < 0 || cell.x > 2 || cell.y < 0 || cell.y > 4)\n"
	"\t\treturn 0.0;\n"
	"\treturn float((glyph[which] >> (cell.y * 3 + 2 - cell.x)) & 1);\n"
	"}\n"
	/* the word of four letters from `first`, its lower left at the origin */
	"float word(vec2 p, int first, float cell)\n"
	"{\n"
	"\tvec2 q = p / cell;\n"
	"\tint place = int(floor(q.x / 4.0));\n"
	"\treturn place < 0 || place > 3 ? 0.0 : letter(vec2(q.x - float(place) * 4.0, q.y), words[first + place]);\n"
	"}\n"
	/* (four samples: a cell is few pixels) */
	"float written(vec2 p, int first, float cell)\n"
	"{\n"
	"\tfloat a = pixel * 0.25;\n"
	"\treturn 0.25 * (word(p + vec2(a, a), first, cell) + word(p + vec2(-a, a), first, cell) +\n"
	"\t\tword(p + vec2(a, -a), first, cell) + word(p + vec2(-a, -a), first, cell));\n"
	"}\n"
	"float lamp_letters(vec2 p)\n"
	"{\n"
	"\tfloat away = stroke(p, vec2(-0.30, -0.24), vec2(-0.30, 0.24));\n"
	"\taway = min(away, stroke(p, vec2(-0.02, -0.24), vec2(-0.02, 0.24)));\n"
	"\taway = min(away, stroke(p, vec2(-0.02, 0.24), vec2(0.20, 0.24)));\n"
	"\taway = min(away, stroke(p, vec2(-0.02, 0.0), vec2(0.20, 0.0)));\n"
	"\taway = min(away, stroke(p, vec2(0.28, 0.08), vec2(0.28, 0.16)));\n"
	"\taway = min(away, stroke(p, vec2(0.20, 0.24), vec2(0.28, 0.16)));\n"
	"\taway = min(away, stroke(p, vec2(0.20, 0.0), vec2(0.28, 0.08)));\n"
	"\treturn min(away, stroke(p, vec2(0.12, 0.0), vec2(0.30, -0.24)));\n"
	"}\n"
	"void main()\n"
	"{\n"
	"\tvec2 p = at - middle, half_size = size * 0.5;\n"
	"\tpixel = max(max(fwidth(p.x), fwidth(p.y)), 0.0005);\n"
	/* it lights from its middle line up and down */
	"\tfloat inside = -box(p, half_size, corner);\n"
	"\tfloat shown = smoothstep(-pixel * 0.5, pixel * 0.5, inside) *\n"
	"\t\tstep(abs(p.y) / half_size.y, smoothstep(0.0, 0.8, lit)) * step(0.001, lit);\n"
	"\tvec3 seen = texture(picture, p / size + 0.5).rgb;\n"
	"\tfloat light = dot(seen, vec3(0.30, 0.59, 0.11));\n"
	/* (the light of the whole picture, its smallest mipmap, sets how much is gathered) */
	"\tfloat around = dot(textureLod(picture, vec2(0.5), 12.0).rgb, vec3(0.30, 0.59, 0.11));\n"
	"\tfloat gathered = 1.0 - exp(-light * clamp(0.75 / max(around, 0.001), 1.6, 16.0));\n"
	"\tvec3 green = mix(vec3(0.03, 0.62, 0.12), vec3(0.62, 1.0, 0.66), gathered * gathered);\n"
	"\tseen = mix(seen, green * (0.02 + 0.98 * gathered), night);\n"
	/* glass: a little darker into its edges */
	"\tseen *= 1.0 - 0.45 * exp(-max(inside, 0.0) / 0.25);\n"
	/* the cross: a point, a ring, and four lines from it that end thick */
	"\tvec2 q = abs(p);\n"
	"\tfloat far = max(q.x, q.y), near = min(q.x, q.y), away = length(p);\n"
	"\tfloat reach = q.x > q.y ? half_size.x : half_size.y;\n"
	"\tfloat lines = step(0.62, far) * step(far, reach - 0.35), ends = step(reach * 0.62, far) * step(far, reach - 0.35);\n"
	"\tfloat ticks = step(0.9, far) * step(far, reach * 0.62) * step(near, 0.13);\n"
	"\tfloat mark = 0.85 * max(max(line(near, 0.014) * lines, line(near, 0.05) * ends),\n"
	"\t\tline(abs(fract(far + 0.5) - 0.5), 0.014) * ticks);\n"
	"\tmark = max(mark, max(line(abs(away - 0.42), 0.020), line(away, 0.040)));\n"
	"\tfloat dark = max(max(line(near, 0.050) * lines, line(near, 0.085) * ends),\n"
	"\t\tmax(line(abs(away - 0.42), 0.055), line(away, 0.085)));\n"
	/* what it tells, along the foot: how much larger, how far, the rounds */
	"\tfloat cell = mix(0.075, 0.10, opened);\n"
	"\tvec2 foot = p + half_size - vec2(corner * 0.55 + 0.25, 0.30);\n"
	"\tfloat text = max(written(foot, 0, cell), written(foot - vec2(0.0, cell * 6.6), 4, cell));\n"
	"\tfor (int i = 0; i < int(rounds.y); i++)\n"
	"\t{\n"
	"\t\taway = box(foot - vec2(cell * (15.0 + float(i) * 2.6), cell * 2.5), vec2(cell * 0.8, cell * 2.5), cell * 0.4);\n"
	"\t\ttext = max(text, i < int(rounds.x) ? line(away, 0.0) : 0.5 * line(abs(away + cell * 0.3), 0.0));\n"
	"\t}\n"
	"\taway = box(foot - vec2(cell * 12.0, cell * 5.8), vec2(cell * 11.0, cell * 5.4), cell * 3.0);\n"
	"\tseen *= 1.0 - max(dark * 0.55, 0.5 * exp(-max(away, 0.0) / (cell * 2.0)));\n"
	"\tseen = mix(seen, mix(vec3(0.42, 0.78, 1.0), vec3(1.0, 0.16, 0.10), target), clamp(max(mark, text), 0.0, 1.0));\n"
	/* the edge, and the flash as it lights */
	"\tseen += vec3(0.08, 0.26, 0.34) * exp(-abs(inside - 0.03) / 0.03);\n"
	"\tseen += vec3(0.30, 0.51, 0.60) * (1.0 - smoothstep(0.55, 1.0, lit));\n"
	/* the lamp: an arch where the plate has it, or in the open picture's corner, its glow, and its letters */
	"\tvec2 off = p - mix(vec2(3.635, 0.10), vec2(half_size.x - 1.10, 1.70 - half_size.y), opened);\n"
	"\taway = off.y > 0.0 ? length(off) : max(abs(off.x), -off.y * 1.14);\n"
	"\tfloat arch = 1.0 - smoothstep(0.62 - pixel, 0.62 + pixel, away), burns = max(lamp, hand * 0.55);\n"
	"\tvec3 red = vec3(1.0, 0.13, 0.06) * (0.85 * arch + 0.30 * exp(-max(away - 0.55, 0.0) / 0.35)) * burns;\n"
	"\tred += vec3(1.0, 0.55, 0.35) * line(abs(away - 0.80), 0.025) * hand;\n"
	"\tseen *= 1.0 - 0.62 * exp(-max(box(off + vec2(0.0, 0.38), vec2(0.62, 1.0), 0.3), 0.0) / 0.12);\n"
	"\tseen = mix(seen, vec3(0.26, 0.05, 0.04), arch * 0.9);\n"
	"\tseen = mix(seen, mix(vec3(0.62), vec3(1.0, 0.45, 0.35), max(lamp, hand)), line(lamp_letters(off + vec2(0.0, 1.02)), 0.045));\n"
	/* (on the dark plate the lamp is its texture's own, and only burns) */
	"\tif (shown <= 0.0 && (burns <= 0.0 || abs(p.x) > 5.7 || abs(p.y) > 2.1))\n"
	"\t\tdiscard;\n"
	"\tcolour = vec4((seen + red) * shown + red * (1.0 - shown), shown);\n"
	"}\n";

static int vr_scope_gl_ready(void)
{
	float corners[4][3];
	int corner_index;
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
	for (corner_index = 0; corner_index < 4; corner_index++)
	{
		corners[corner_index][0] = VR_SCOPE_PLATE_BACK - VR_SCOPE_PLATE_BEFORE;
		corners[corner_index][1] = VR_SCOPE_MIDDLE_LEFT + (corner_index & 1 ? -VR_SCOPE_MOST_WIDE : VR_SCOPE_MOST_WIDE);
		corners[corner_index][2] = VR_SCOPE_MIDDLE_UP + (corner_index & 2 ? -VR_SCOPE_MOST_HIGH : VR_SCOPE_MOST_HIGH);
	}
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

/* a number of up to three digits and its unit, from the left */
static void vr_scope_word(GLint word[VR_SCOPE_WORD], float number, GLint unit)
{
	int whole = number >= 0.0f && number < 999.0f ? (int)(number + 0.5f) : -1, digits, place;

	for (place = 0; place < VR_SCOPE_WORD; place++)
		word[place] = whole < 0 ? VR_SCOPE_LETTER_DASH : VR_SCOPE_LETTER_NONE;
	digits = whole < 0 || whole > 99 ? 3 : whole > 9 ? 2 : 1;
	word[digits] = unit;
	for (place = digits - 1; place >= 0 && whole >= 0; place--, whole /= 10)
		word[place] = whole % 10;
}

void vr_scope_gl_draw(const struct vr_scope_glass *glass)
{
	unsigned int framebuffer, depth_format, copy_source;
	int size[2], viewport[4];
	float pixel_center[2];
	GLint words[2 * VR_SCOPE_WORD];
	GLuint program;

	if (!vr_scope_gl_ready() || !glass->picture ||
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
	glUniform2f(glGetUniformLocation(program, "middle"), -VR_SCOPE_MIDDLE_LEFT, VR_SCOPE_MIDDLE_UP);
	glUniform2f(glGetUniformLocation(program, "size"), glass->size[0], glass->size[1]);
	glUniform1f(glGetUniformLocation(program, "corner"), glass->corner);
	glUniform1f(glGetUniformLocation(program, "opened"), glass->open);
	glUniform1f(glGetUniformLocation(program, "lit"), glass->lit);
	glUniform1f(glGetUniformLocation(program, "night"), glass->night);
	glUniform1f(glGetUniformLocation(program, "lamp"), glass->lamp);
	glUniform1f(glGetUniformLocation(program, "hand"), glass->hand);
	glUniform1f(glGetUniformLocation(program, "target"), glass->target ? 1.0f : 0.0f);
	vr_scope_word(words, glass->magnification, VR_SCOPE_LETTER_TIMES);
	vr_scope_word(words + VR_SCOPE_WORD, glass->range, VR_SCOPE_LETTER_METRES);
	glUniform1iv(glGetUniformLocation(program, "words"), 2 * VR_SCOPE_WORD, words);
	glUniform2f(glGetUniformLocation(program, "rounds"), (float)glass->rounds, (float)glass->rounds_most);
	glUniform1i(glGetUniformLocation(program, "picture"), 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, glass->picture);
	glBindSampler(0, 0);
	glBindVertexArray(scope_glass.array);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	xgpu_gl_end_external_pass();
}

#endif
