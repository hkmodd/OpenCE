/*
VR_HOOK_GL.C

The grappling hook drawn (vr.hook), over the world once it is in an eye's
picture: the launcher on each forearm with its spool, the claw in its muzzle
or at the end of the cable, the cable, and the mark where the claw would bite.
All of it is made here, by code: no model and no texture.

What the hands hold is drawn before the world with a depth of its own, and
marked in the stencil's first bit, which keeps the world out of it
(rasterizer_xbox.c, RASTERIZER_STENCIL_MODE_WRITE and _REJECT). So the
launcher takes its pixels from the world first and then is as deep as the
hands are, and what goes from the hand out into the world, the cable, is
drawn twice: with the world's depth where the picture is the world, and with
the hands' where it is theirs.
*/

#ifndef HALO_GLES

#include "platform.h"
#include "gl.h"
#include "xgpu.h"
#include "vr_hook_gl.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

/* the hands' bit of the stencil */
#define VR_HOOK_STENCIL_HANDS 1
#define VR_HOOK_MAXIMUM_VERTICES 14000
#define VR_HOOK_CABLE_PIECES 96

/* ---------- the meshes */

struct vr_hook_vertex
{
	float place[3], normal[3];
	/* its colour, and how much of it is bare metal */
	float look[4];
};

struct vr_hook_program
{
	GLuint name;
	GLint clip, reversed, eye, axes, place, glow, ambient, light, way;
	GLint from, to, hang, size, colour, normal;
};

static struct
{
	int tried;
	struct vr_hook_program part, cable, mark;
	GLuint array, buffer, bare;
	GLint first[VR_HOOK_PART_COUNT];
	GLsizei count[VR_HOOK_PART_COUNT];
} hook_gl;

/* the mesh being made */
static struct
{
	struct vr_hook_vertex vertices[VR_HOOK_MAXIMUM_VERTICES];
	int count;
	const float *look;
} hook_mesh;

static const float hook_paint[4] = { 0.20f, 0.23f, 0.17f, 0.15f };
static const float hook_dark[4] = { 0.075f, 0.08f, 0.085f, 0.35f };
static const float hook_steel[4] = { 0.42f, 0.43f, 0.45f, 0.9f };
static const float hook_worn[4] = { 0.33f, 0.35f, 0.31f, 0.6f };
static const float hook_rope[4] = { 0.27f, 0.27f, 0.28f, 0.6f };
static const float hook_brass[4] = { 0.50f, 0.36f, 0.14f, 0.8f };
static const float hook_hole[4] = { 0.012f, 0.012f, 0.014f, 0.0f };
static const float hook_light[4] = { 0.05f, 0.05f, 0.05f, -1.0f };

static void vr_hook_vertex_add(const float place[3], const float normal[3])
{
	struct vr_hook_vertex *vertex;

	if (hook_mesh.count >= VR_HOOK_MAXIMUM_VERTICES)
		return;
	vertex = &hook_mesh.vertices[hook_mesh.count++];
	memcpy(vertex->place, place, sizeof(vertex->place));
	memcpy(vertex->normal, normal, sizeof(vertex->normal));
	memcpy(vertex->look, hook_mesh.look, sizeof(vertex->look));
}

/* a flat side, its corners in order round it (the shader turns a normal that
is away from the eye) */
static void vr_hook_flat(const float a[3], const float b[3], const float c[3], const float *d)
{
	float normal[3], length;
	int k;

	for (k = 0; k < 3; k++)
	{
		int i = (k + 1) % 3, j = (k + 2) % 3;

		normal[k] = (b[i] - a[i]) * (c[j] - a[j]) - (b[j] - a[j]) * (c[i] - a[i]);
	}
	length = (float)sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
	if (!(length > 0.0f))
		return;
	for (k = 0; k < 3; k++)
		normal[k] /= length;
	vr_hook_vertex_add(a, normal);
	vr_hook_vertex_add(b, normal);
	vr_hook_vertex_add(c, normal);
	if (d)
	{
		vr_hook_vertex_add(a, normal);
		vr_hook_vertex_add(c, normal);
		vr_hook_vertex_add(d, normal);
	}
}

/* a corner of a box as its side across `axis` has it: in from the other two
by the bevel */
static void vr_hook_corner(const float middle[3], const float half[3], float bevel, int signs, int axis, float out[3])
{
	int k;

	for (k = 0; k < 3; k++)
	{
		float way = signs >> k & 1 ? 1.0f : -1.0f;

		out[k] = middle[k] + way * (k == axis ? half[k] : half[k] - bevel);
	}
}

/* a box with bevelled edges, the bevels worn to `edge` */
static void vr_hook_box(float x, float y, float z, float half_x, float half_y, float half_z, float bevel,
	const float *look, const float *edge)
{
	float middle[3], half[3], p[4][3];
	int axis, signs;

	middle[0] = x;
	middle[1] = y;
	middle[2] = z;
	half[0] = half_x;
	half[1] = half_y;
	half[2] = half_z;
	for (axis = 0; axis < 3; axis++)
	{
		int one = 1 << (axis + 1) % 3, two = 1 << (axis + 2) % 3, way;

		hook_mesh.look = look;
		for (way = 0; way < 2; way++)
		{
			signs = way << axis;
			vr_hook_corner(middle, half, bevel, signs, axis, p[0]);
			vr_hook_corner(middle, half, bevel, signs | one, axis, p[1]);
			vr_hook_corner(middle, half, bevel, signs | one | two, axis, p[2]);
			vr_hook_corner(middle, half, bevel, signs | two, axis, p[3]);
			vr_hook_flat(p[0], p[1], p[2], p[3]);
		}
		/* (the four edges along this axis) */
		hook_mesh.look = edge;
		for (way = 0; way < 4; way++)
		{
			signs = (way & 1 ? one : 0) | (way & 2 ? two : 0);
			vr_hook_corner(middle, half, bevel, signs, (axis + 1) % 3, p[0]);
			vr_hook_corner(middle, half, bevel, signs | 1 << axis, (axis + 1) % 3, p[1]);
			vr_hook_corner(middle, half, bevel, signs | 1 << axis, (axis + 2) % 3, p[2]);
			vr_hook_corner(middle, half, bevel, signs, (axis + 2) % 3, p[3]);
			vr_hook_flat(p[0], p[1], p[2], p[3]);
		}
	}
	for (signs = 0; signs < 8; signs++)
	{
		for (axis = 0; axis < 3; axis++)
			vr_hook_corner(middle, half, bevel, signs, axis, p[axis]);
		vr_hook_flat(p[0], p[1], p[2], NULL);
	}
}

/* a turned piece: `outline` its places along the axis and from it, round an
axis along x (0) or y (1) through the middle */
static void vr_hook_turned(float x, float y, float z, int axis, const float (*outline)[2], int count, int sides,
	const float *look)
{
	int along = axis, one = axis ? 0 : 1, two = 2, index, side, corner;

	hook_mesh.look = look;
	for (index = 0; index + 1 < count; index++)
	{
		float run = outline[index + 1][0] - outline[index][0], rise = outline[index + 1][1] - outline[index][1];
		float length = (float)sqrt(run * run + rise * rise);

		for (side = 0; side < sides; side++)
		{
			static const int order[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } };

			for (corner = 0; corner < 6; corner++)
			{
				const float *point = outline[index + order[corner][0]];
				float angle = 6.2831853f * (float)(side + order[corner][1]) / (float)sides;
				float c = (float)cos(angle), s = (float)sin(angle), place[3], normal[3];

				place[along] = point[0];
				place[one] = point[1] * c;
				place[two] = point[1] * s;
				place[0] += x;
				place[1] += y;
				place[2] += z;
				normal[along] = -rise / length;
				normal[one] = run / length * c;
				normal[two] = run / length * s;
				vr_hook_vertex_add(place, normal);
			}
		}
	}
}

/* a plate bent round the arm: from one angle off z to the other, its inner
side `radius` from an axis `below` the arm's surface */
static void vr_hook_saddle(float from_x, float to_x, float below, float radius, float thick, float angle)
{
	enum { PIECES = 10 };
	int index;

	for (index = 0; index < PIECES; index++)
	{
		float p[8][3];
		int corner;

		for (corner = 0; corner < 8; corner++)
		{
			float at = angle * (2.0f * (float)(index + (corner & 1)) / PIECES - 1.0f);
			float out = radius + (corner & 2 ? thick : 0.0f);
			/* (its ends taper to the arm) */
			float in = corner & 2 ? 0.35f : 0.0f;

			p[corner][0] = corner & 4 ? to_x - in : from_x + in;
			p[corner][1] = out * (float)sin(at);
			p[corner][2] = out * (float)cos(at) - below;
		}
		hook_mesh.look = hook_paint;
		vr_hook_flat(p[2], p[3], p[7], p[6]);
		hook_mesh.look = hook_worn;
		vr_hook_flat(p[0], p[1], p[3], p[2]);
		vr_hook_flat(p[4], p[5], p[7], p[6]);
		if (index == 0)
			vr_hook_flat(p[0], p[2], p[6], p[4]);
		if (index == PIECES - 1)
			vr_hook_flat(p[1], p[3], p[7], p[5]);
	}
}

/* a prong: from its hinge ahead, closed on the claw's nose, a blade hooked
inward; x ahead, z off the claw */
static void vr_hook_prong(void)
{
	/* (its middle, half its depth and half its width) */
	static const float line[7][4] =
	{
		{ -0.35f, 0.00f, 0.26f, 0.26f },
		{ 0.55f, 0.12f, 0.26f, 0.24f },
		{ 1.50f, 0.34f, 0.24f, 0.22f },
		{ 2.45f, 0.42f, 0.21f, 0.19f },
		{ 3.30f, 0.28f, 0.17f, 0.15f },
		{ 3.95f, -0.05f, 0.11f, 0.09f },
		{ 4.35f, -0.48f, 0.02f, 0.02f },
	};
	int index, side;

	for (index = 0; index < 6; index++)
	{
		float p[2][4][3];
		int end;

		for (end = 0; end < 2; end++)
		{
			const float *at = line[index + end];
			const float *before = line[index + end > 0 ? index + end - 1 : 0];
			const float *after = line[index + end < 6 ? index + end + 1 : 6];
			float dx = after[0] - before[0], dz = after[1] - before[1];
			float length = (float)sqrt(dx * dx + dz * dz);

			for (side = 0; side < 4; side++)
			{
				float deep = side == 0 || side == 3 ? -at[2] : at[2], wide = side < 2 ? -at[3] : at[3];

				p[end][side][0] = at[0] + dz / length * deep;
				p[end][side][1] = wide;
				p[end][side][2] = at[1] - dx / length * deep;
			}
		}
		for (side = 0; side < 4; side++)
		{
			hook_mesh.look = index > 3 || side == 1 ? hook_steel : hook_dark;
			vr_hook_flat(p[0][side], p[1][side], p[1][(side + 1) % 4], p[0][(side + 1) % 4]);
		}
		if (index == 0)
			vr_hook_flat(p[0][0], p[0][1], p[0][2], p[0][3]);
	}
}

static void vr_hook_launcher(void)
{
	static const float barrel[][2] =
	{
		{ 1.2f, 0.0f }, { 1.2f, 1.02f }, { 4.4f, 1.02f }, { 4.55f, 1.22f }, { 5.35f, 1.22f }, { 5.6f, 1.05f },
		{ 5.6f, 0.80f },
	};
	static const float bore[][2] = { { 5.6f, 0.80f }, { 3.6f, 0.74f }, { 3.6f, 0.0f } };
	static const float ring[][2] = { { 2.2f, 1.02f }, { 2.25f, 1.16f }, { 2.6f, 1.16f }, { 2.65f, 1.02f } };
	static const float collar[][2] = { { 3.1f, 1.02f }, { 3.15f, 1.12f }, { 3.3f, 1.12f }, { 3.35f, 1.02f } };
	static const float bolt[][2] = { { -0.16f, 0.0f }, { -0.16f, 0.30f }, { 0.16f, 0.30f }, { 0.16f, 0.0f } };
	static const float axle[][2] =
	{
		{ -1.62f, 0.0f }, { -1.62f, 0.42f }, { -1.5f, 0.5f }, { 1.5f, 0.5f }, { 1.62f, 0.42f }, { 1.62f, 0.0f },
	};
	int side;

	vr_hook_saddle(-6.6f, 3.6f, 4.4f, 4.4f, 0.42f, 0.86f);
	/* the bed the works lie on, and the block between spool and barrel */
	vr_hook_box(-1.6f, 0.0f, 0.75f, 4.7f, 1.55f, 0.45f, 0.14f, hook_dark, hook_worn);
	vr_hook_box(-0.55f, 0.0f, 2.05f, 2.0f, 1.35f, 1.15f, 0.26f, hook_paint, hook_worn);
	vr_hook_box(-0.55f, 0.0f, 3.24f, 1.35f, 0.62f, 0.12f, 0.08f, hook_dark, hook_steel);
	for (side = -1; side <= 1; side += 2)
	{
		int slot;

		/* the spool's cheeks, with the ends of its axle */
		vr_hook_box(-4.6f, 1.36f * side, 1.75f, 0.85f, 0.14f, 1.05f, 0.10f, hook_paint, hook_worn);
		vr_hook_box(-3.0f, 1.36f * side, 1.35f, 1.1f, 0.14f, 0.55f, 0.10f, hook_paint, hook_worn);
		/* the block's slots */
		for (slot = 0; slot < 3; slot++)
			vr_hook_box(-1.5f + 0.75f * slot, 1.35f * side, 2.15f, 0.16f, 0.03f, 0.55f, 0.02f, hook_hole, hook_hole);
		vr_hook_box(3.0f, 0.62f * side, 1.0f, 0.55f, 0.16f, 0.5f, 0.06f, hook_dark, hook_worn);
		vr_hook_turned(1.05f, 1.36f * side, 1.4f, 1, bolt, 4, 6, hook_steel);
	}
	vr_hook_turned(-4.6f, 0.0f, 2.3f, 1, axle, 6, 12, hook_steel);
	vr_hook_turned(0.0f, 0.0f, 2.2f, 0, barrel, 7, 24, hook_dark);
	vr_hook_turned(0.0f, 0.0f, 2.2f, 0, bore, 3, 24, hook_hole);
	vr_hook_turned(0.0f, 0.0f, 2.2f, 0, ring, 4, 24, hook_steel);
	vr_hook_turned(0.0f, 0.0f, 2.2f, 0, collar, 4, 24, hook_brass);
}

static void vr_hook_spool(void)
{
	static const float flange[][2] =
	{
		{ 0.98f, 0.35f }, { 0.98f, 1.62f }, { 1.04f, 1.70f }, { 1.14f, 1.70f }, { 1.2f, 1.62f }, { 1.2f, 0.35f },
	};
	float outline[2 * 7 + 1][2], mirrored[6][2];
	int index, side;

	/* the cable's turns on it */
	for (index = 0; index < 15; index++)
	{
		outline[index][0] = -0.98f + 1.96f * (float)index / 14.0f;
		outline[index][1] = index & 1 ? 1.38f : 1.24f;
	}
	vr_hook_turned(0.0f, 0.0f, 0.0f, 1, (const float (*)[2])outline, 15, 28, hook_rope);
	for (index = 0; index < 6; index++)
	{
		mirrored[index][0] = -flange[index][0];
		mirrored[index][1] = flange[index][1];
	}
	vr_hook_turned(0.0f, 0.0f, 0.0f, 1, flange, 6, 28, hook_steel);
	vr_hook_turned(0.0f, 0.0f, 0.0f, 1, (const float (*)[2])mirrored, 6, 28, hook_steel);
	/* bosses on its rims: that it turns is seen by them */
	for (index = 0; index < 5; index++)
	{
		float angle = 6.2831853f * (float)index / 5.0f;

		for (side = -1; side <= 1; side += 2)
		{
			vr_hook_box(1.1f * (float)cos(angle), 1.21f * side, 1.1f * (float)sin(angle), 0.22f, 0.05f, 0.22f, 0.04f,
				hook_hole, hook_dark);
		}
	}
}

static void vr_hook_claw(void)
{
	static const float body[][2] =
	{
		{ -1.9f, 0.0f }, { -1.9f, 0.24f }, { -1.6f, 0.34f }, { -1.2f, 0.34f }, { -1.1f, 0.5f }, { 0.9f, 0.58f },
		{ 1.0f, 0.72f }, { 1.25f, 0.72f }, { 1.35f, 0.4f }, { 1.6f, 0.3f }, { 1.9f, 0.0f },
	};
	static const float eye[][2] = { { -2.3f, 0.12f }, { -2.2f, 0.22f }, { -1.95f, 0.22f }, { -1.85f, 0.12f } };

	vr_hook_turned(0.0f, 0.0f, 0.0f, 0, body, 6, 18, hook_dark);
	vr_hook_turned(0.0f, 0.0f, 0.0f, 0, body + 5, 6, 18, hook_steel);
	vr_hook_turned(0.0f, 0.0f, 0.0f, 0, eye, 4, 10, hook_brass);
}

/* ---------- the programs */

static const char hook_part_vertex[] =
	"#version 330 core\n"
	"layout(location = 0) in vec3 at;\n"
	"layout(location = 1) in vec3 way;\n"
	"layout(location = 2) in vec4 look;\n"
	"uniform mat4 clip;\n"
	"uniform float reversed;\n"
	"uniform mat4 axes;\n"
	"out vec3 world;\n"
	"out vec3 facing;\n"
	"out vec4 paint;\n"
	"void main()\n"
	"{\n"
	"	world = (axes * vec4(at, 1.0)).xyz;\n"
	/* (its axes are square to one another and as long as each other) */
	"	facing = mat3(axes) * way;\n"
	"	paint = look;\n"
	"	gl_Position = clip * vec4(world, 1.0);\n"
	"	if (reversed > 0.5)\n"
	"		gl_Position.z = gl_Position.w - gl_Position.z;\n"
	"}\n";

/* the light on the player, as the game lights them, and what bare metal
gives back of it: the lamps, and the world around as a bright sky over dark
ground */
#define HOOK_LIGHTING \
	"uniform vec4 eye;\n" \
	"uniform vec4 ambient;\n" \
	"uniform vec4 light[2];\n" \
	"uniform vec4 way_of[2];\n" \
	"vec3 lit(vec3 colour, float metal, vec3 n, vec3 to_eye)\n" \
	"{\n" \
	"	vec3 back = reflect(-to_eye, n);\n" \
	"	vec3 shone = ambient.xyz * (0.75 + 0.25 * n.z), gloss = ambient.xyz * (0.25 + 0.75 * smoothstep(-0.3, 0.7, back.z));\n" \
	"	for (int i = 0; i < 2; i++)\n" \
	"	{\n" \
	"		shone += light[i].xyz * max(-dot(n, way_of[i].xyz), 0.0);\n" \
	"		gloss += light[i].xyz * (0.25 * max(-dot(back, way_of[i].xyz), 0.0)\n" \
	"			+ 1.6 * pow(max(-dot(back, way_of[i].xyz), 0.0), 24.0));\n" \
	"	}\n" \
	"	float edge = pow(1.0 - max(dot(n, to_eye), 0.0), 4.0);\n" \
	"	return colour * shone * (1.0 - 0.6 * metal) + gloss * mix(vec3(0.04), colour, metal) * (metal + 0.25)\n" \
	"		+ gloss * edge * 0.12;\n" \
	"}\n"

static const char hook_part_fragment[] =
	"#version 330 core\n"
	"in vec3 world;\n"
	"in vec3 facing;\n"
	"in vec4 paint;\n"
	"uniform vec4 glow;\n"
	"out vec4 colour;\n"
	HOOK_LIGHTING
	"void main()\n"
	"{\n"
	"	vec3 n = normalize(facing), to_eye = normalize(eye.xyz - world);\n"
	"	if (dot(n, to_eye) < 0.0)\n"
	"		n = -n;\n"
	"	colour = vec4(paint.a < 0.0 ? glow.rgb : lit(paint.rgb, paint.a, n, to_eye), 1.0);\n"
	"}\n";

/* the cable: a strip turned to the eye, whose look is a round rope's. No
narrower than a pixel or so, then as faint as it is narrower */
static const char hook_cable_vertex[] =
	"#version 330 core\n"
	"uniform mat4 clip;\n"
	"uniform float reversed;\n"
	"uniform vec4 eye;\n"
	"uniform vec4 from;\n"
	"uniform vec4 to;\n"
	/* how far it hangs, its wave and the wave's turn; pieces */
	"uniform vec4 hang;\n"
	/* half its width, half the narrowest at one unit away, a metre */
	"uniform vec4 size;\n"
	"out vec3 world;\n"
	"out vec3 side;\n"
	"out vec3 lengthwise;\n"
	"out vec3 at;\n"
	"vec3 along(float t)\n"
	"{\n"
	"	vec3 line = to.xyz - from.xyz, beside = normalize(cross(line, vec3(0.0, 0.03, 1.0)));\n"
	"	vec3 over = normalize(cross(beside, line));\n"
	"	float turn = 26.0 * t + hang.z, loose = sin(3.14159 * t);\n"
	"	return from.xyz + line * t - vec3(0.0, 0.0, hang.x * 4.0 * t * (1.0 - t))\n"
	"		+ (beside * sin(turn) + over * cos(turn)) * hang.y * loose;\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	float t = float(gl_VertexID / 2) / hang.w, across = float(gl_VertexID & 1) * 2.0 - 1.0;\n"
	/* (more of its pieces near the hand) */
	"	t = t * (0.35 + 0.65 * t);\n"
	"	vec3 middle = along(t);\n"
	"	lengthwise = normalize(along(t + 0.004) - along(t - 0.004));\n"
	"	vec3 seen = middle - eye.xyz;\n"
	"	side = normalize(cross(lengthwise, seen));\n"
	"	vec4 centre = clip * vec4(middle, 1.0);\n"
	"	float half_width = max(size.x, size.y * max(centre.w, 0.0));\n"
	"	at = vec3(across, length(to.xyz - from.xyz) * t / size.z, size.x / half_width);\n"
	"	world = middle + side * across * half_width;\n"
	"	gl_Position = clip * vec4(world, 1.0);\n"
	"	if (reversed > 0.5)\n"
	"		gl_Position.z = gl_Position.w - gl_Position.z;\n"
	"}\n";

static const char hook_cable_fragment[] =
	"#version 330 core\n"
	"in vec3 world;\n"
	"in vec3 side;\n"
	"in vec3 lengthwise;\n"
	"in vec3 at;\n"
	"out vec4 colour;\n"
	HOOK_LIGHTING
	"void main()\n"
	"{\n"
	"	vec3 to_eye = normalize(eye.xyz - world), s = normalize(side), l = normalize(lengthwise);\n"
	"	float across = clamp(at.x, -1.0, 1.0);\n"
	"	vec3 out_of = normalize(cross(s, l));\n"
	"	if (dot(out_of, to_eye) < 0.0)\n"
	"		out_of = -out_of;\n"
	"	vec3 n = normalize(s * across + out_of * sqrt(max(1.0 - across * across, 0.0)));\n"
	/* its strands: nine millimetres to a turn's third, gone where a pixel is
	wider than they are */
	"	float strand = at.y / 0.009 + asin(across) * 0.95;\n"
	"	float shown = clamp(1.0 - fwidth(strand) * 1.4, 0.0, 1.0);\n"
	"	float groove = 0.5 + 0.5 * cos(6.28318 * strand);\n"
	"	n = normalize(n + l * sin(6.28318 * strand) * 0.55 * shown);\n"
	"	vec3 rope = mix(vec3(0.22), vec3(0.34, 0.34, 0.35) * (0.25 + 0.75 * groove), shown);\n"
	"	colour = vec4(lit(rope, 0.6, n, to_eye), max(at.z, 0.45));\n"
	"	colour.rgb *= colour.a;\n"
	"}\n";

/* the mark: a ring with three teeth and a dot, on the surface */
static const char hook_mark_vertex[] =
	"#version 330 core\n"
	"uniform mat4 clip;\n"
	"uniform float reversed;\n"
	"uniform vec4 eye;\n"
	"uniform vec4 place;\n"
	"uniform vec4 normal;\n"
	"uniform vec4 size;\n"
	"out vec2 at;\n"
	"void main()\n"
	"{\n"
	"	at = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;\n"
	"	vec3 seen = eye.xyz - place.xyz, one = normalize(cross(abs(normal.z) > 0.9 ? vec3(1.0, 0.0, 0.0) :\n"
	"		vec3(0.0, 0.0, 1.0), normal.xyz)), two = cross(normal.xyz, one);\n"
	/* (as large to the eye at any distance, and off the surface a little) */
	"	float away = length(seen), radius = max(away * 0.022, size.x);\n"
	"	vec3 world = place.xyz + (one * at.x + two * at.y) * radius + normalize(seen) * min(radius * 0.4, away * 0.1);\n"
	"	gl_Position = clip * vec4(world, 1.0);\n"
	"	if (reversed > 0.5)\n"
	"		gl_Position.z = gl_Position.w - gl_Position.z;\n"
	"}\n";

static const char hook_mark_fragment[] =
	"#version 330 core\n"
	"in vec2 at;\n"
	"uniform vec4 colour;\n"
	"out vec4 shown;\n"
	"void main()\n"
	"{\n"
	"	float r = length(at), pixel = max(fwidth(r), 0.0001);\n"
	"	float third = abs(mod(atan(at.x, at.y) + 1.0472, 2.0944) - 1.0472) * r;\n"
	"	float ring = 1.0 - smoothstep(0.045, 0.045 + pixel, abs(r - 0.62));\n"
	"	float tooth = (1.0 - smoothstep(0.055, 0.055 + pixel, third)) * step(0.62, r) *\n"
	"		(1.0 - smoothstep(0.92 - pixel, 0.92, r));\n"
	"	float dot_ = 1.0 - smoothstep(0.09, 0.09 + pixel, r);\n"
	"	float dark = (1.0 - smoothstep(0.10, 0.26, abs(r - 0.62))) * 0.35;\n"
	"	float a = max(max(ring, tooth), dot_) * colour.a;\n"
	"	shown = vec4(colour.rgb * a, max(a * 0.85, dark * colour.a));\n"
	"}\n";

static int vr_hook_program_make(struct vr_hook_program *program, const char *vertex_code, const char *fragment_code,
	const char *what)
{
	GLuint vertex = xgpu_compile_shader(GL_VERTEX_SHADER, vertex_code, what);
	GLuint fragment = xgpu_compile_shader(GL_FRAGMENT_SHADER, fragment_code, what);
	GLuint name = vertex && fragment ? xgpu_link_program(vertex, fragment, what) : 0;

	program->name = name;
	if (!name)
		return 0;
	program->clip = glGetUniformLocation(name, "clip");
	program->reversed = glGetUniformLocation(name, "reversed");
	program->eye = glGetUniformLocation(name, "eye");
	program->axes = glGetUniformLocation(name, "axes");
	program->place = glGetUniformLocation(name, "place");
	program->glow = glGetUniformLocation(name, "glow");
	program->ambient = glGetUniformLocation(name, "ambient");
	program->light = glGetUniformLocation(name, "light");
	program->way = glGetUniformLocation(name, "way_of");
	program->from = glGetUniformLocation(name, "from");
	program->to = glGetUniformLocation(name, "to");
	program->hang = glGetUniformLocation(name, "hang");
	program->size = glGetUniformLocation(name, "size");
	program->colour = glGetUniformLocation(name, "colour");
	program->normal = glGetUniformLocation(name, "normal");
	return 1;
}

static int vr_hook_gl_ready(void)
{
	GLint bound = 0;
	int part;

	if (hook_gl.tried)
		return hook_gl.array != 0;
	if (!xgpu_gl_ready())
		return 0;
	hook_gl.tried = 1;
	if (!vr_hook_program_make(&hook_gl.part, hook_part_vertex, hook_part_fragment, "hook") ||
		!vr_hook_program_make(&hook_gl.cable, hook_cable_vertex, hook_cable_fragment, "hook's cable") ||
		!vr_hook_program_make(&hook_gl.mark, hook_mark_vertex, hook_mark_fragment, "hook's mark"))
	{
		return 0;
	}
	for (part = 0; part < VR_HOOK_PART_COUNT; part++)
	{
		hook_gl.first[part] = hook_mesh.count;
		switch (part)
		{
		case VR_HOOK_PART_LAUNCHER:
			vr_hook_launcher();
			break;
		case VR_HOOK_PART_LAMP:
			vr_hook_box(-0.55f, 0.0f, 3.37f, 0.95f, 0.22f, 0.05f, 0.04f, hook_light, hook_light);
			break;
		case VR_HOOK_PART_SPOOL:
			vr_hook_spool();
			break;
		case VR_HOOK_PART_CLAW:
			vr_hook_claw();
			break;
		case VR_HOOK_PART_PRONG:
			vr_hook_prong();
			break;
		}
		hook_gl.count[part] = hook_mesh.count - hook_gl.first[part];
	}
	platform_log("vr hook: its meshes, %d vertices%s", hook_mesh.count,
		hook_mesh.count >= VR_HOOK_MAXIMUM_VERTICES ? ": more than there is room for" : "");
	/* (the array holds its buffer; the game's streams expect theirs bound) */
	glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bound);
	glGenVertexArrays(1, &hook_gl.bare);
	glGenVertexArrays(1, &hook_gl.array);
	glGenBuffers(1, &hook_gl.buffer);
	glBindVertexArray(hook_gl.array);
	glBindBuffer(GL_ARRAY_BUFFER, hook_gl.buffer);
	glBufferData(GL_ARRAY_BUFFER, hook_mesh.count * sizeof(struct vr_hook_vertex), hook_mesh.vertices, GL_STATIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(struct vr_hook_vertex), (const void *)0);
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(struct vr_hook_vertex),
		(const void *)offsetof(struct vr_hook_vertex, normal));
	glEnableVertexAttribArray(2);
	glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(struct vr_hook_vertex),
		(const void *)offsetof(struct vr_hook_vertex, look));
	glBindBuffer(GL_ARRAY_BUFFER, (GLuint)bound);
	return 1;
}

/* ---------- the drawing */

static void vr_hook_vector(GLint location, const float vector[3], float last)
{
	float four[4];

	memcpy(four, vector, sizeof(four[0]) * 3);
	four[3] = last;
	glUniform4fv(location, 1, four);
}

static void vr_hook_use(const struct vr_hook_program *program, const struct vr_hook_scene *scene, int hands)
{
	glUseProgram(program->name);
	glUniformMatrix4fv(program->clip, 1, GL_FALSE, hands ? scene->hands : scene->world);
	glUniform1f(program->reversed, xgpu_reversed_depth ? 1.0f : 0.0f);
	vr_hook_vector(program->eye, scene->eye, 0.0f);
	vr_hook_vector(program->ambient, scene->ambient, 0.0f);
	glUniform4fv(program->light, 2, scene->light[0]);
	glUniform4fv(program->way, 2, scene->way[0]);
}

static void vr_hook_parts(const struct vr_hook_scene *scene, int in_hand)
{
	int index;

	glBindVertexArray(hook_gl.array);
	for (index = 0; index < scene->part_count; index++)
	{
		const struct vr_hook_part *part = &scene->parts[index];

		if (part->in_hand != in_hand)
			continue;
		glUniformMatrix4fv(hook_gl.part.axes, 1, GL_FALSE, part->axes[0]);
		vr_hook_vector(hook_gl.part.glow, part->glow, 0.0f);
		glDrawArrays(GL_TRIANGLES, hook_gl.first[part->part], hook_gl.count[part->part]);
	}
}

void vr_hook_gl_draw(const struct vr_hook_scene *scene)
{
	unsigned int framebuffer, depth_format, copy_source;
	int size[2], viewport[4], index, pass;
	float pixel_center[2], width[3] = { 0.0f, 0.0f, 0.0f };
	GLenum nearer = xgpu_reversed_depth ? GL_GEQUAL : GL_LEQUAL;

	if (!vr_hook_gl_ready() ||
		!xgpu_gl_scene_target(&framebuffer, size, &depth_format, &copy_source, viewport, pixel_center))
	{
		return;
	}
	glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
	glDepthRange(0.0, 1.0);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_STENCIL_TEST);

	/* on the arms: their pixels from the world, as deep as can be, then
	themselves among the hands */
	vr_hook_use(&hook_gl.part, scene, 1);
	glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
	glDepthMask(GL_TRUE);
	glDepthFunc(GL_ALWAYS);
	glDepthRange(xgpu_reversed_depth ? 0.0 : 1.0, xgpu_reversed_depth ? 0.0 : 1.0);
	glStencilFunc(GL_NOTEQUAL, VR_HOOK_STENCIL_HANDS, VR_HOOK_STENCIL_HANDS);
	glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
	glStencilMask(VR_HOOK_STENCIL_HANDS);
	vr_hook_parts(scene, 1);
	glDepthRange(0.0, 1.0);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	glDepthFunc(nearer);
	glStencilFunc(GL_EQUAL, VR_HOOK_STENCIL_HANDS, VR_HOOK_STENCIL_HANDS);
	glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
	vr_hook_parts(scene, 1);

	/* out of them: in the world, and before or behind the hands */
	for (pass = 0; pass < 2; pass++)
	{
		glStencilFunc(pass ? GL_EQUAL : GL_NOTEQUAL, VR_HOOK_STENCIL_HANDS, VR_HOOK_STENCIL_HANDS);
		glDisable(GL_BLEND);
		glDepthMask(GL_TRUE);
		/* (the world's nearest is further than a hand may be) */
		glEnable(GL_DEPTH_CLAMP);
		vr_hook_use(&hook_gl.part, scene, pass);
		vr_hook_parts(scene, 0);
		glDepthMask(GL_FALSE);
		glEnable(GL_BLEND);
		glBlendEquation(GL_FUNC_ADD);
		glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		glBindVertexArray(hook_gl.bare);
		vr_hook_use(&hook_gl.cable, scene, pass);
		width[0] = 0.0035f * scene->metre;
		width[1] = 0.75f * scene->pixel / (float)viewport[2];
		width[2] = scene->metre;
		vr_hook_vector(hook_gl.cable.size, width, 0.0f);
		for (index = 0; index < scene->strand_count; index++)
		{
			const struct vr_hook_strand *cable = &scene->strands[index];

			vr_hook_vector(hook_gl.cable.from, cable->from, 0.0f);
			vr_hook_vector(hook_gl.cable.to, cable->to, 0.0f);
			vr_hook_vector(hook_gl.cable.hang, cable->hang, (float)VR_HOOK_CABLE_PIECES);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 2 * (VR_HOOK_CABLE_PIECES + 1));
		}
		glDisable(GL_DEPTH_CLAMP);
	}
	glStencilFunc(GL_NOTEQUAL, VR_HOOK_STENCIL_HANDS, VR_HOOK_STENCIL_HANDS);
	vr_hook_use(&hook_gl.mark, scene, 0);
	width[0] = 0.03f * scene->metre;
	vr_hook_vector(hook_gl.mark.size, width, 0.0f);
	for (index = 0; index < scene->mark_count; index++)
	{
		const struct vr_hook_mark *mark = &scene->marks[index];

		vr_hook_vector(hook_gl.mark.place, mark->place, 0.0f);
		vr_hook_vector(hook_gl.mark.normal, mark->normal, 0.0f);
		glUniform4fv(hook_gl.mark.colour, 1, mark->colour);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	}
	glDisable(GL_STENCIL_TEST);
	glStencilMask(0xFF);
	xgpu_gl_end_external_pass();
}

#endif
