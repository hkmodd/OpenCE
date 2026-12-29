/*
VR_HATCH_GL.C

The inside of a tank whose driver is shut in (display.vr,
vr.vehicle_screen): the shell port/linux/game/vr_hatch.c lays round them,
drawn over the world in each eye's picture, behind what is nearer: their
hands. The tank's hull is not drawn then, only its turret (vr_view.c).

The shell's upper part is glass between metal ribs: dark as the hatch shuts,
then coming on from where the gun points outward. On the glass there is a
compass all round, with the hull's nose and the gun marked on it, and a
level line on each side of the gun: at infinity, by the way from the eye
and not by the place on the glass, which is too near for eyes that look at
the land behind it, and still with the world as the tank pitches under them.

Under the glass ahead is the panel, three displays: the speed, the tank from
above with its turret as it stands to the hull (the hull turns under the
driver, whose view the gun has: a glance tells where the nose is), and the
gun: how far its shell flies and the next one loading.
*/

#ifndef HALO_GLES

#include "platform.h"
#include "gl.h"
#include "xgpu.h"
#include "text_hires.h"
#include "vr_screen_gl.h"
#include "vr_hatch_gl.h"

#include <stdlib.h>
#include <string.h>

/* what the displays write, in a picture of their font: the ten figures, and
the words (the shader has the picture's size and the capitals') */
#define VR_HATCH_WORDS 20
#define VR_HATCH_LETTERS_WIDE 1024
#define VR_HATCH_LETTERS_HIGH 512
#define VR_HATCH_CAPITALS 72
#define VR_HATCH_LINE 100
/* (round letters go a little over the capitals) */
#define VR_HATCH_OVER 8
static const char *const hatch_words[VR_HATCH_WORDS] =
{
	"0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
	"N", "E", "S", "W", "KM/H", "M", "LOADING", "READY", "RANGE", "M808B"
};

static struct
{
	int tried;
	GLuint program, array, buffers[2], letters;
	int indices;
	float words[VR_HATCH_WORDS][4]; /* left, top and right in the picture's pixels */
} hatch;

static const char hatch_vertex[] =
	"#version 330 core\n"
	"layout(location = 0) in vec3 place;\n"
	"layout(location = 1) in vec3 on;\n"
	"uniform mat4 clip;\n"
	"uniform float reversed;\n"
	"out vec3 at;\n"
	"out vec2 face;\n"
	"flat out int part;\n"
	"void main()\n"
	"{\n"
	"	at = place;\n"
	"	face = on.xy;\n"
	"	part = int(on.z + 0.5);\n"
	"	gl_Position = clip * vec4(place, 1.0);\n"
	"	if (reversed > 0.5)\n"
	"		gl_Position.z = gl_Position.w - gl_Position.z;\n"
	"}\n";

/* (in pieces: no compiler need take so long a string) */
static const char hatch_common[] =
	"#version 330 core\n"
	"in vec3 at;\n"
	"in vec2 face;\n"
	"flat in int part;\n"
	"uniform vec4 eye;\n"
	"uniform vec4 north;\n"
	"uniform vec4 west;\n"
	"uniform vec4 up;\n"
	"uniform float lit;\n"
	/* the hull's, the gun's and the look's, degrees to the left of north;
	   how far the shell flies */
	"uniform vec4 turns;\n"
	/* the speed of its most, and in kilometres an hour; loaded; ready */
	"uniform vec4 tells;\n"
	"uniform vec4 words[20];\n"
	"uniform sampler2D letters;\n"
	"out vec4 colour;\n"
	"const vec3 ink = vec3(0.45, 0.80, 1.0);\n"
	"const vec3 amber = vec3(1.0, 0.62, 0.16);\n"
	"const vec3 metal = vec3(0.060, 0.070, 0.074);\n"
	"float wrap(float turn)\n"
	"{\n"
	"	return (fract(turn / 360.0 + 0.5) - 0.5) * 360.0;\n"
	"}\n"
	/* a line this far from here, this wide each way, no thinner than a pixel */
	"float line(float away, float wide, float pixel)\n"
	"{\n"
	"	float most = max(wide, pixel * 0.6);\n"
	"	return (1.0 - smoothstep(most - pixel * 0.5, most + pixel * 0.5, abs(away))) * wide / most;\n"
	"}\n"
	/* inside a shape, by how far out of it this is */
	"float fill(float away, float pixel)\n"
	"{\n"
	"	return 1.0 - smoothstep(-pixel * 0.6, pixel * 0.6, away);\n"
	"}\n"
	"float within(float value, float low, float high, float soft)\n"
	"{\n"
	"	return smoothstep(low - soft, low + soft, value) * (1.0 - smoothstep(high - soft, high + soft, value));\n"
	"}\n"
	"float box(vec2 p, vec2 most, float bend)\n"
	"{\n"
	"	vec2 away = abs(p) - most + bend;\n"
	"	return length(max(away, 0.0)) + min(max(away.x, away.y), 0.0) - bend;\n"
	"}\n"
	"vec2 turned(vec2 p, float turn)\n"
	"{\n"
	"	float c = cos(radians(turn)), s = sin(radians(turn));\n"
	"	return vec2(p.x * c + p.y * s, p.y * c - p.x * s);\n"
	"}\n"
	/* a word about here, its capitals so high; `pixel` a pixel's size here */
	"float word(vec2 p, int which, float high, float pixel)\n"
	"{\n"
	"	vec4 cut = words[which];\n"
	"	float scale = 72.0 / high, wide = (cut.z - cut.x) * 0.5;\n"
	"	vec2 texel = vec2(cut.x + wide + p.x * scale, cut.y + 36.0 - p.y * scale);\n"
	"	if (abs(p.x) * scale > wide + 4.0 || abs(p.y) * scale > 44.0)\n"
	"		return 0.0;\n"
	"	return textureLod(letters, texel / vec2(1024.0, 512.0), clamp(log2(pixel * scale), 0.0, 3.0)).r;\n"
	"}\n"
	/* a number about here, its figures `apart` each from the next */
	"float number(vec2 p, int value, int figures, float high, float apart, float pixel)\n"
	"{\n"
	"	int place = int(floor(p.x / apart + float(figures) * 0.5)), tens = 1;\n"
	"	if (place < 0 || place >= figures)\n"
	"		return 0.0;\n"
	"	for (int i = place + 1; i < figures; i++)\n"
	"		tens *= 10;\n"
	"	return word(vec2(p.x - (float(place) + 0.5 - float(figures) * 0.5) * apart, p.y), (value / tens) % 10, high, pixel);\n"
	"}\n"
	"int figures_of(int value)\n"
	"{\n"
	"	return value > 999 ? 4 : value > 99 ? 3 : value > 9 ? 2 : 1;\n"
	"}\n";

/* the glass and its ribs */
static const char hatch_glass[] =
	"const vec2 ribs[6] = vec2[6](vec2(0.755, 0.656), vec2(0.755, -0.656), vec2(-0.174, 0.985), vec2(-0.174, -0.985),\n"
	"	vec2(-0.839, 0.545), vec2(-0.839, -0.545));\n"
	"vec4 glass(vec3 way)\n"
	"{\n"
	/* how far out of the metal: the sill, the hatch's ring in the roof, the
	   ribs from one to the other */
	"	float middle = length(at.xy), out_of = at.z + 0.322;\n"
	"	if (at.z > 0.0)\n"
	"		out_of = min(out_of, abs(middle - 0.215) - 0.013);\n"
	"	for (int i = 0; i < 6; i++)\n"
	"	{\n"
	"		if (dot(ribs[i], at.xy) > 0.0 && middle > 0.215)\n"
	"			out_of = min(out_of, abs(ribs[i].x * at.y - ribs[i].y * at.x) - 0.011);\n"
	"	}\n"
	"	float soft = clamp(fwidth(out_of), 0.0002, 0.01);\n"
	"	float rib = fill(out_of, soft);\n"
	/* (its bevel, lighter toward the sky, and the light along its edge) */
	"	float across = clamp(-out_of / 0.011, 0.0, 1.0);\n"
	"	vec3 solid = metal * (0.55 + 0.75 * across) * (0.75 + 0.45 * clamp(way.z + 0.4, 0.0, 1.0));\n"
	"	float edge = exp(-abs(out_of) / max(0.0016, soft));\n"
	/* the glass comes on from where the gun points: dark before */
	"	float turn = degrees(atan(dot(way, west.xyz), dot(way, north.xyz)));\n"
	"	float high = degrees(asin(clamp(dot(way, up.xyz), -1.0, 1.0)));\n"
	"	float pixel = max(length(vec2(dFdx(high), dFdy(high))), 0.001);\n"
	"	float aside = wrap(turn - turns.y);\n"
	"	float from = acos(clamp(cos(radians(aside)) * cos(radians(high)), -1.0, 1.0)) / 3.14159;\n"
	"	float ease = 1.0 - (1.0 - lit) * (1.0 - lit), reach = ease * 1.05;\n"
	"	float on = lit > 0.0 ? 1.0 - smoothstep(reach - 0.02, reach, from) : 0.0;\n"
	/* (hexagons, lit where it comes on, faint by the ribs after) */
	"	vec2 cell = vec2(at.x + at.y, at.z) / 0.030, pitch = vec2(1.0, 1.7320508);\n"
	"	vec2 a = abs(mod(cell, pitch) - pitch * 0.5), b = abs(mod(cell - pitch * 0.5, pitch) - pitch * 0.5);\n"
	"	a = dot(a, a) < dot(b, b) ? a : b;\n"
	"	float comb = 0.5 - max(a.x, dot(a, vec2(0.5, 0.8660254)));\n"
	"	float net = (1.0 - smoothstep(0.02, 0.05 + min(fwidth(cell.y), 0.3), comb)) * (1.0 - smoothstep(0.06, 0.11, at.z));\n"
	"	float front = lit > 0.0 ? exp(-abs(reach - from) / 0.035) * (1.0 - smoothstep(0.75, 1.0, lit)) : 0.0;\n"
	"	float by_rib = exp(-max(out_of, 0.0) / 0.018);\n"
	"	vec3 dark = metal * 0.28 * (1.0 + 0.5 * net);\n"
	"	float veil = 0.012 + 0.10 * by_rib;\n"
	"	vec3 light = ink * veil * (0.35 + net * by_rib * 1.2);\n"
	"	float shown = smoothstep(0.5, 1.0, lit);\n"
	/* the compass: a tick each five degrees, longer each fifteen, the
	   bearing each thirty; brighter where the player looks */
	"	float bearing = mod(-turn, 360.0);\n"
	"	float gaze = 1.0 - smoothstep(24.0, 60.0, abs(wrap(turn - turns.z)));\n"
	"	float five = (fract(bearing / 5.0 + 0.5) - 0.5) * 5.0, fifteen = (fract(bearing / 15.0 + 0.5) - 0.5) * 15.0;\n"
	"	float thirty = (fract(bearing / 30.0 + 0.5) - 0.5) * 30.0;\n"
	"	int called = int(floor(bearing / 30.0 + 0.5)) % 12;\n"
	"	float marks = line(five, 0.075, pixel) * within(high, 16.0, abs(fifteen) < 1.0 ? 17.3 : 16.6, pixel) * 0.75;\n"
	"	marks = max(marks, line(high - 16.0, 0.05, pixel) * 0.5);\n"
	"	vec2 name = vec2(thirty * cos(radians(high)), high - 18.7);\n"
	"	marks = max(marks, called % 3 == 0 ? word(name, 10 + called / 3, 2.0, pixel) :\n"
	"		number(name, called * 30, 3, 1.5, 1.2, pixel) * 0.85);\n"
	"	marks *= 0.25 + 0.75 * gaze;\n"
	/* level with the world, clear of the aim */
	"	marks = max(marks, line(high, 0.05, pixel) * within(abs(aside), 12.0, 20.0, pixel) * 0.65);\n"
	"	marks = max(marks, line(abs(aside) - 12.0, 0.05, pixel) * within(high, -0.8, 0.0, pixel) * 0.65);\n"
	/* the gun on the compass, and the hull's nose */
	"	marks = max(marks, fill(max(abs(aside) - (15.75 - high) * 0.55, 14.5 - high), pixel));\n"
	"	float nose = abs(wrap(turn - turns.x));\n"
	"	float stern = line(max(abs(nose - (15.6 - high) * 0.9) * 0.74, max(high - 15.7, 13.9 - high)), 0.11, pixel);\n"
	"	light += (ink * marks + amber * stern) * shown;\n"
	"	float cover = max(max(marks, stern) * 0.35 * shown, veil * 0.6);\n"
	"	light = mix(dark, light, on) + ink * front * (0.20 + 0.75 * net);\n"
	"	cover = mix(1.0, cover, on);\n"
	"	solid += ink * edge * (0.05 + 0.40 * ease);\n"
	"	return vec4(mix(light + ink * edge * 0.35 * ease * on, solid, rib), mix(cover, 1.0, rib));\n"
	"}\n";

/* the metal under it, and the panel */
static const char hatch_panel[] =
	"vec3 wall(vec3 normal)\n"
	"{\n"
	/* (lit from above through the glass, and by the panel) */
	"	vec3 base = metal * (0.5 + 0.7 * clamp(normal.z, 0.0, 1.0));\n"
	"	float seam = abs(at.z + 0.44), soft = fwidth(at.z);\n"
	"	if (part == 1 && at.z < -0.36)\n"
	"		seam = min(seam, abs(fract(atan(at.y, abs(at.x)) / 0.5236 + 0.5) - 0.5) * 0.5236 * length(at.xy));\n"
	"	base *= 0.45 + 0.55 * smoothstep(0.0008, 0.0016 + soft, seam);\n"
	"	base *= 1.0 - 0.75 * smoothstep(0.35, 0.95, -at.z);\n"
	"	base += ink * 0.045 * exp(-length(at - vec3(0.62, 0.0, -0.45)) / 0.16) * lit;\n"
	/* (a line of light under the sill) */
	"	if (part == 1)\n"
	"		base += ink * 0.55 * lit * exp(-abs(at.z + 0.352) / max(0.0014, soft * 0.6));\n"
	"	return base;\n"
	"}\n"
	/* a display's own light: its glass, its frame */
	"vec3 display(vec2 p, vec2 most, float pixel)\n"
	"{\n"
	"	float away = box(p, most, 0.9);\n"
	"	vec3 light = vec3(0.006, 0.018, 0.028) * (1.0 + 0.6 * p.y / most.y) * fill(away, pixel);\n"
	"	return light + ink * (line(away, 0.045, pixel) * 0.55 + 0.10 * exp(-abs(away) / 0.35) * fill(away, pixel));\n"
	"}\n"
	"vec3 speed(vec2 q, vec2 side, float pixel)\n"
	"{\n"
	"	int whole = int(clamp(tells.y + 0.5, 0.0, 999.0));\n"
	"	vec3 light = display(q, side, pixel);\n"
	"	light += ink * number(q - vec2(0.0, 3.3), whole, figures_of(whole), 5.2, 3.9, pixel);\n"
	"	light += ink * 0.6 * word(q - vec2(0.0, -2.6), 14, 1.7, pixel);\n"
	"	float along = (q.x + 5.6) / 1.4, bar = floor(along);\n"
	"	if (bar >= 0.0 && bar < 8.0)\n"
	"		light += (bar > 5.5 ? amber : ink) * (bar + 0.5 < tells.x * 8.0 ? 0.9 : 0.12) *\n"
	"			fill(box(vec2((fract(along) - 0.5) * 1.4, q.y + 7.3), vec2(0.5, 1.35), 0.1), pixel);\n"
	"	return light;\n"
	"}\n"
	"vec3 gunnery(vec2 q, vec2 side, float pixel)\n"
	"{\n"
	"	int whole = int(clamp(turns.w + 0.5, 0.0, 9999.0)), count = figures_of(whole);\n"
	"	vec3 light = display(q, side, pixel), state = tells.z < 1.0 ? amber : ink;\n"
	"	light += ink * 0.6 * word(q - vec2(0.0, 8.6), 18, 1.45, pixel);\n"
	"	if (turns.w >= 0.0)\n"
	"		light += ink * number(q - vec2(-0.9, 4.0), whole, count, 4.2, 3.0, pixel) +\n"
	"			ink * 0.6 * word(q - vec2(float(count) * 1.5 + 0.7, 2.75), 15, 1.7, pixel);\n"
	"	else\n"
	"		light += ink * 0.6 * fill(box(vec2(abs(q.x) - 1.6, q.y - 4.0), vec2(1.0, 0.25), 0.1), pixel);\n"
	/* (a shell on its side: its case, its band, its nose) */
	"	vec2 s = q - vec2(0.0, -3.1);\n"
	"	float nose = max(length(vec2(s.x - 1.0, abs(s.y) + 4.6)) - 6.1, 1.0 - s.x);\n"
	"	float shell = min(box(s + vec2(1.9, 0.0), vec2(3.3, 1.5), 0.15), nose);\n"
	"	float filled = fill(s.x - mix(-5.2, 5.2, tells.z), pixel) * fill(shell + 0.35, pixel);\n"
	"	filled *= 1.0 - 0.8 * line(s.x - 1.35, 0.12, pixel);\n"
	"	light += state * (line(shell, 0.07, pixel) * 0.9 + filled * (0.55 + 0.45 * tells.w));\n"
	"	return light + state * (0.75 + 0.25 * tells.w) * word(q - vec2(0.0, -8.1), tells.z < 1.0 ? 16 : 17, 1.65, pixel);\n"
	"}\n"
	/* the tank from above, its nose up */
	"vec3 plan(vec2 q, vec2 most, float pixel)\n"
	"{\n"
	"	float away = length(q), ring = degrees(atan(-q.x, q.y));\n"
	"	float thirty = (fract(ring / 30.0 + 0.5) - 0.5) * 30.0, ten = (fract(ring / 10.0 + 0.5) - 0.5) * 10.0;\n"
	"	vec3 light = display(q, most, pixel) + ink * 0.45 * line(away - 9.4, 0.04, pixel);\n"
	"	light += ink * 0.5 * line(radians(ten) * away, 0.045, pixel) *\n"
	"		within(away, abs(thirty) < 1.0 ? 8.6 : 9.0, 9.4, pixel);\n"
	/* (what the player sees of the land: a wedge) */
	"	float wedge = abs(wrap(ring - turns.z + turns.x));\n"
	"	light += ink * 0.10 * (1.0 - smoothstep(38.0, 40.0, wedge)) * fill(away - 9.0, pixel) * (0.35 + away / 13.0);\n"
	"	vec2 h = vec2(abs(q.x), q.y);\n"
	"	float tread = min(box(h - vec2(2.75, 3.35), vec2(0.95, 2.35), 0.5), box(h - vec2(2.75, -3.35), vec2(0.95, 2.35), 0.5));\n"
	"	float hull = min(box(h, vec2(1.9 - 0.10 * max(q.y, 0.0), 5.0), 0.5), tread);\n"
	"	light += amber * (line(hull, 0.075, pixel) * 0.9 + fill(hull, pixel) * 0.10);\n"
	"	light += amber * 0.45 * fill(tread, pixel) * smoothstep(0.55, 0.75, abs(fract(q.y / 0.7) - 0.5) * 2.0);\n"
	"	vec2 t = turned(q - vec2(0.0, -1.2), turns.y - turns.x);\n"
	"	float gun = min(box(t - vec2(0.0, -0.3), vec2(1.45, 1.75), 0.45), box(t - vec2(0.0, 4.6), vec2(0.24, 3.6), 0.1));\n"
	"	gun = min(gun, box(t - vec2(0.0, 7.6), vec2(0.42, 0.6), 0.1));\n"
	"	light *= 1.0 - 0.9 * fill(gun, pixel);\n"
	"	return light + ink * (line(gun, 0.085, pixel) + fill(gun, pixel) * 0.28);\n"
	"}\n"
	"vec3 panel(void)\n"
	"{\n"
	"	vec2 p = face, size = vec2(27.0, 13.29), side = vec2(6.9, 11.2), centre = vec2(10.1, 11.2);\n"
	"	vec2 middles = vec2(17.9, 0.45);\n"
	"	float pixel = max(length(vec2(length(dFdx(face)), length(dFdy(face)))) * 0.7071, 0.001);\n"
	"	float away = box(p, size, 1.2), left = box(p - vec2(-1.0, 1.0) * middles, side, 0.9);\n"
	"	float right = box(p - middles, side, 0.9), main_one = box(p - vec2(0.0, middles.y), centre, 0.9);\n"
	"	float screens = min(min(left, right), main_one);\n"
	"	vec3 base = metal * (0.62 + 0.25 * smoothstep(-13.0, 13.0, p.y)) * (0.6 + 0.6 * smoothstep(0.0, -0.5, away));\n"
	/* (bolts at its corners, and its name) */
	"	float bolt = length(abs(p) - vec2(25.7, 12.1));\n"
	"	base = mix(base, metal * (0.35 + 0.35 * step(0.10, abs(abs(p.x) - 25.7))), fill(bolt - 0.42, pixel));\n"
	"	base += metal * 1.6 * word(p - vec2(0.0, -12.05), 19, 0.85, pixel);\n"
	"	base *= 0.4 + 0.6 * smoothstep(0.0, 0.5, screens);\n"
	"	base = mix(base, vec3(0.004, 0.006, 0.008), fill(screens, pixel));\n"
	"	vec3 light = vec3(0.0);\n"
	"	if (left < 0.6)\n"
	"		light = speed(p - vec2(-1.0, 1.0) * middles, side, pixel);\n"
	"	else if (right < 0.6)\n"
	"		light = gunnery(p - middles, side, pixel);\n"
	"	else if (main_one < 0.6)\n"
	"		light = plan(p - vec2(0.0, middles.y), centre, pixel);\n"
	"	return base + light * smoothstep(0.35, 0.8, lit);\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	vec3 way = normalize(at - eye.xyz), normal = normalize(cross(dFdx(at), dFdy(at)));\n"
	"	if (dot(normal, way) > 0.0)\n"
	"		normal = -normal;\n"
	"	if (part == 0)\n"
	"		colour = glass(way);\n"
	"	else if (part == 3)\n"
	"		colour = vec4(panel(), 1.0);\n"
	"	else\n"
	"		colour = vec4(wall(normal), 1.0);\n"
	"}\n";

/* the words, in rows, each clear of the next for its smaller copies */
static void vr_hatch_gl_letters(void)
{
	unsigned char *pixels = calloc(VR_HATCH_LETTERS_WIDE, VR_HATCH_LETTERS_HIGH);
	int index, x = 16, y = 12;
	GLint alignment = 4;

	for (index = 0; pixels && index < VR_HATCH_WORDS; index++)
	{
		int wide = text_hires_line(hatch_words[index], VR_HATCH_CAPITALS, NULL, 0, 0, 0);

		if (x + wide + 16 > VR_HATCH_LETTERS_WIDE)
		{
			x = 16;
			y += VR_HATCH_LINE;
		}
		if (y + VR_HATCH_LINE > VR_HATCH_LETTERS_HIGH)
			break;
		text_hires_line(hatch_words[index], VR_HATCH_CAPITALS, pixels + y * VR_HATCH_LETTERS_WIDE + x,
			VR_HATCH_LETTERS_WIDE, wide, VR_HATCH_LINE - VR_HATCH_OVER);
		hatch.words[index][0] = (float)x;
		hatch.words[index][1] = (float)y;
		hatch.words[index][2] = (float)(x + wide);
		x += wide + 24;
	}
	glGenTextures(1, &hatch.letters);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, hatch.letters);
	glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, VR_HATCH_LETTERS_WIDE, VR_HATCH_LETTERS_HIGH, 0, GL_RED, GL_UNSIGNED_BYTE,
		pixels);
	glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
	glGenerateMipmap(GL_TEXTURE_2D);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	free(pixels);
}

static void vr_hatch_gl_program(void)
{
	char *text = malloc(sizeof(hatch_common) + sizeof(hatch_glass) + sizeof(hatch_panel));
	GLuint vertex, fragment;

	hatch.tried = 1;
	if (!text)
		return;
	strcpy(text, hatch_common);
	strcat(text, hatch_glass);
	strcat(text, hatch_panel);
	vertex = xgpu_compile_shader(GL_VERTEX_SHADER, hatch_vertex, "tank's inside");
	fragment = xgpu_compile_shader(GL_FRAGMENT_SHADER, text, "tank's inside");
	hatch.program = vertex && fragment ? xgpu_link_program(vertex, fragment, "tank's inside") : 0;
	free(text);
	if (hatch.program)
	{
		glGenVertexArrays(1, &hatch.array);
		glGenBuffers(2, hatch.buffers);
		vr_hatch_gl_letters();
	}
}

int vr_hatch_gl_store(const void *vertices, int vertex_bytes, int stride, const unsigned short *indices,
	int index_count)
{
	GLint bound = 0;

	if (!xgpu_gl_ready())
		return 0;
	if (!hatch.tried)
		vr_hatch_gl_program();
	if (hatch.program)
	{
		/* (the array holds its buffers; the game's streams expect theirs bound) */
		glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bound);
		glBindVertexArray(hatch.array);
		glBindBuffer(GL_ARRAY_BUFFER, hatch.buffers[0]);
		glBufferData(GL_ARRAY_BUFFER, vertex_bytes, vertices, GL_STATIC_DRAW);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, hatch.buffers[1]);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(index_count * sizeof(*indices)), indices, GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, NULL);
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void *)(3 * sizeof(float)));
		glBindBuffer(GL_ARRAY_BUFFER, (GLuint)bound);
		hatch.indices = index_count;
	}
	xgpu_gl_end_external_pass();
	return hatch.indices != 0;
}

void vr_hatch_gl_draw(const struct vr_hatch_view *view)
{
	static const float degrees = 57.2957795f;
	unsigned int framebuffer, depth_format, copy_source;
	int size[2], viewport[4];
	float pixel_center[2], turns[4], tells[4];
	GLuint program = hatch.program;

	if (!hatch.indices || !xgpu_gl_scene_target(&framebuffer, size, &depth_format, &copy_source, viewport, pixel_center))
		return;
	turns[0] = view->hull * degrees;
	turns[1] = view->gun * degrees;
	turns[2] = view->look * degrees;
	turns[3] = view->range;
	tells[0] = view->speed;
	tells[1] = view->kilometres;
	tells[2] = view->loaded;
	tells[3] = view->ready;
	glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
	glDepthRange(0.0, 1.0);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_CULL_FACE);
	/* (behind what is nearer: the player's legs by their depth, the arms,
	whose depths are another picture's, by their mark; and nearer than the
	world's nearest plane, 19 cm, as the roof is) */
	glEnable(GL_STENCIL_TEST);
	glStencilFunc(GL_EQUAL, 0, VR_SCREEN_STENCIL);
	glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
	glEnable(GL_DEPTH_CLAMP);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(xgpu_reversed_depth ? GL_GEQUAL : GL_LEQUAL);
	glDepthMask(GL_FALSE);
	glEnable(GL_BLEND);
	glBlendEquation(GL_FUNC_ADD);
	glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, hatch.letters);
	glBindSampler(0, 0);
	glUseProgram(program);
	glUniform1i(glGetUniformLocation(program, "letters"), 0);
	glUniformMatrix4fv(glGetUniformLocation(program, "clip"), 1, GL_FALSE, view->clip);
	glUniform1f(glGetUniformLocation(program, "reversed"), xgpu_reversed_depth ? 1.0f : 0.0f);
	glUniform4fv(glGetUniformLocation(program, "eye"), 1, view->eye);
	glUniform4fv(glGetUniformLocation(program, "north"), 1, view->world[0]);
	glUniform4fv(glGetUniformLocation(program, "west"), 1, view->world[1]);
	glUniform4fv(glGetUniformLocation(program, "up"), 1, view->world[2]);
	glUniform1f(glGetUniformLocation(program, "lit"), view->lit);
	glUniform4fv(glGetUniformLocation(program, "turns"), 1, turns);
	glUniform4fv(glGetUniformLocation(program, "tells"), 1, tells);
	glUniform4fv(glGetUniformLocation(program, "words"), VR_HATCH_WORDS, hatch.words[0]);
	glBindVertexArray(hatch.array);
	glDrawElements(GL_TRIANGLES, hatch.indices, GL_UNSIGNED_SHORT, NULL);
	glDisable(GL_DEPTH_CLAMP);
	xgpu_gl_end_external_pass();
}

#endif
