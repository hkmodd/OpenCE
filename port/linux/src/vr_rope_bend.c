/*
VR_ROPE_BEND.C

The grappling hook's rope round the level's corners. While nothing is between
the body and what it hangs from, the rope is straight. A tick after which
something is swept it over a corner: the corner is found between the place
from which the way was still clear and the one from which it is not, and the
rope bends there, a little off it. It comes off once it would bend the other
way: the straight way is then as far off the corner as the bend was, so that
a body that hangs still at the edge of a corner is not on it and off it by
turns.

A corner holds the rope where it met it: it does not slide along the edge.
*/

#include "vr_rope_bend.h"

#ifndef HALO_GLES

#include <math.h>
#include <string.h>

/* world units: how far off its corner a bend is (3 cm), and how far out a body
that is drawn in goes round one: aside, and over a ledge its feet too */
#define VR_ROPE_OFF 0.01f
#define VR_ROPE_ROUND 0.32f
#define VR_ROPE_ROUND_UP 0.45f
/* the way over a corner is halved so often: a tick's metre to under a tenth of a
millimetre */
#define VR_ROPE_HALVES 14
/* a rope sweeps over no more corners than this in a tick */
#define VR_ROPE_CORNERS 3
/* a surface this flat is a floor, and one this steep a wall (its normal's up) */
#define VR_ROPE_FLOOR 0.65f
#define VR_ROPE_WALL 0.4f

static float vr_bend_dot(float const a[3], float const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void vr_bend_cross(float const a[3], float const b[3], float result[3])
{
	result[0] = a[1] * b[2] - a[2] * b[1];
	result[1] = a[2] * b[0] - a[0] * b[2];
	result[2] = a[0] * b[1] - a[1] * b[0];
}

static void vr_bend_between(float const a[3], float const b[3], float t, float result[3])
{
	int axis;

	for (axis = 0; axis < 3; axis++)
		result[axis] = a[axis] + (b[axis] - a[axis]) * t;
}

static float vr_bend_unit(float v[3])
{
	float length = sqrtf(vr_bend_dot(v, v));
	int axis;

	for (axis = 0; axis < 3; axis++)
		v[axis] = length > 1e-9f ? v[axis] / length : 0.0f;
	return length;
}

static float vr_bend_far(float const a[3], float const b[3])
{
	float way[3];

	vr_bend_between(a, b, 1.0f, way);
	way[0] -= a[0];
	way[1] -= a[1];
	way[2] -= a[2];
	return sqrtf(vr_bend_dot(way, way));
}

static int vr_bend_clear(vr_rope_ray ray, float const from[3], float const to[3])
{
	float point[3], normal[3];

	return !ray(from, to, point, normal);
}

/* the corner that a rope met whose ends went from `from` and `to`, clear, to
`from_now` and `to_now`; `seen`, how much of that way was clear. 0: none that a
rope lies on */
static int vr_bend_find(float const from[3], float const from_now[3], float const to[3], float const to_now[3],
	vr_rope_ray ray, struct vr_rope_bend *bend, float *seen)
{
	float clear = 0.0f, blocked = 1.0f, a[3], b[3], point[3], normal[3], other[3] = { 0.0f, 0.0f, 0.0f }, back[3], along[3], turn[3], apart, t;
	int half, axis, two;

	if (!vr_bend_clear(ray, from, to))
		return 0;
	for (half = 0; half < VR_ROPE_HALVES; half++)
	{
		float middle = 0.5f * (clear + blocked);

		vr_bend_between(from, from_now, middle, a);
		vr_bend_between(to, to_now, middle, b);
		if (vr_bend_clear(ray, a, b))
			clear = middle;
		else
			blocked = middle;
	}
	vr_bend_between(from, from_now, blocked, a);
	vr_bend_between(to, to_now, blocked, b);
	if (!ray(a, b, point, normal))
		return 0;
	/* (the corner's other surface, from the other side) */
	two = ray(b, a, back, other) && vr_bend_dot(normal, other) > -0.95f;
	vr_bend_between(a, b, 1.0f, along);
	for (axis = 0; axis < 3; axis++)
		along[axis] -= a[axis];
	apart = vr_bend_unit(along);
	for (axis = 0; axis < 3; axis++)
		back[axis] = point[axis] - a[axis];
	t = apart > 1e-6f ? vr_bend_dot(back, along) / apart : 0.0f;
	/* (the clear way beside it, and from the corner to that) */
	vr_bend_between(from, from_now, clear, a);
	vr_bend_between(to, to_now, clear, b);
	vr_bend_between(a, b, t, bend->place);
	for (axis = 0; axis < 3; axis++)
		back[axis] = (from[axis] - from_now[axis]) * (1.0f - t) + (to[axis] - to_now[axis]) * t;
	apart = vr_bend_dot(back, along);
	for (axis = 0; axis < 3; axis++)
	{
		back[axis] -= along[axis] * apart;
		bend->out[axis] = normal[axis] + other[axis];
	}
	if (!(vr_bend_unit(back) > 0.0f))
		return 0;
	if (!two || !(vr_bend_unit(bend->out) > 0.0f) || vr_bend_dot(bend->out, back) < 0.05f)
	{
		two = 0;
		memcpy(bend->out, back, sizeof(bend->out));
	}
	vr_bend_cross(bend->out, along, turn);
	vr_bend_unit(turn);
	if (two)
		vr_bend_cross(normal, other, bend->edge);
	if (!two || vr_bend_unit(bend->edge) < 0.05f || fabsf(vr_bend_dot(bend->edge, turn)) < 0.1f)
		memcpy(bend->edge, turn, sizeof(bend->edge));
	else if (vr_bend_dot(bend->edge, turn) < 0.0f)
		for (axis = 0; axis < 3; axis++)
			bend->edge[axis] = -bend->edge[axis];
	bend->ledge = 0;
	if (two && normal[2] > VR_ROPE_FLOOR && fabsf(other[2]) < VR_ROPE_WALL)
	{
		bend->ledge = 1;
		memcpy(bend->wall, other, sizeof(bend->wall));
	}
	else if (two && other[2] > VR_ROPE_FLOOR && fabsf(normal[2]) < VR_ROPE_WALL)
	{
		bend->ledge = 1;
		memcpy(bend->wall, normal, sizeof(bend->wall));
	}
	for (axis = 0; axis < 3; axis++)
		point[axis] = bend->place[axis] + bend->out[axis] * VR_ROPE_OFF;
	/* (off the corner, but into nothing else there) */
	if (vr_bend_clear(ray, a, point) && vr_bend_clear(ray, point, b))
		memcpy(bend->place, point, sizeof(point));
	else if (!vr_bend_clear(ray, a, bend->place) || !vr_bend_clear(ray, bend->place, b))
		return 0;
	*seen = clear;
	return 1;
}

static void vr_bend_insert(struct vr_rope_path *path, int at, struct vr_rope_bend const *bend)
{
	memmove(&path->bends[at + 1], &path->bends[at], (path->count - at) * sizeof(*bend));
	path->bends[at] = *bend;
	path->count++;
}

/* the bends that the rope no longer bends about */
static void vr_bend_straighten(struct vr_rope_path *path, float const claw[3], float const body[3], vr_rope_ray ray)
{
	int index = 0;

	while (index < path->count)
	{
		struct vr_rope_bend const *bend = &path->bends[index];
		float const *before = index ? path->bends[index - 1].place : claw;
		float const *after = index + 1 < path->count ? path->bends[index + 1].place : body;
		float to[3], on[3], turn[3];
		int axis;

		for (axis = 0; axis < 3; axis++)
		{
			to[axis] = bend->place[axis] - before[axis];
			on[axis] = after[axis] - bend->place[axis];
		}
		vr_bend_cross(to, on, turn);
		if (vr_bend_dot(turn, bend->edge) < 0.0f && vr_bend_clear(ray, before, after))
		{
			path->count--;
			memmove(&path->bends[index], &path->bends[index + 1], (path->count - index) * sizeof(*bend));
			/* (the one before it may have become straight with it) */
			index = index ? index - 1 : 0;
		}
		else
		{
			index++;
		}
	}
}

void vr_rope_path_begin(struct vr_rope_path *path, float const claw[3], float const body[3])
{
	memset(path, 0, sizeof(*path));
	memcpy(path->claw, claw, sizeof(path->claw));
	memcpy(path->body, body, sizeof(path->body));
}

float const *vr_rope_path_pivot(struct vr_rope_path const *path)
{
	return path->count ? path->bends[path->count - 1].place : path->claw;
}

void vr_rope_path_tick(struct vr_rope_path *path, float const claw[3], float const body[3], vr_rope_ray ray)
{
	struct vr_rope_bend bend;
	float from[3], to[3], seen;
	int corner, index;

	/* the claw's end, on something that moves: about the first bend */
	if (path->count)
	{
		memcpy(from, path->claw, sizeof(from));
		for (corner = 0; corner < VR_ROPE_CORNERS && path->count < VR_ROPE_BENDS; corner++)
		{
			if (vr_bend_clear(ray, claw, path->bends[0].place) ||
				!vr_bend_find(from, claw, path->bends[0].place, path->bends[0].place, ray, &bend, &seen))
			{
				break;
			}
			vr_bend_between(from, claw, seen, from);
			vr_bend_insert(path, 0, &bend);
		}
		if (vr_bend_clear(ray, claw, path->bends[0].place))
			memcpy(path->claw, claw, sizeof(path->claw));
	}
	/* and the body's, about the last, or about the claw */
	memcpy(to, path->body, sizeof(to));
	for (corner = 0; corner <= VR_ROPE_CORNERS; corner++)
	{
		int straight = !path->count;
		float const *pivot = straight ? claw : path->bends[path->count - 1].place;

		if (vr_bend_clear(ray, pivot, body))
		{
			memcpy(path->body, body, sizeof(path->body));
			if (straight)
				memcpy(path->claw, claw, sizeof(path->claw));
			break;
		}
		if (corner == VR_ROPE_CORNERS || path->count >= VR_ROPE_BENDS ||
			!vr_bend_find(straight ? path->claw : pivot, pivot, to, body, ray, &bend, &seen))
		{
			/* (no corner to lie on: through it, as from where it was clear) */
			break;
		}
		vr_bend_between(to, body, seen, to);
		if (straight)
			vr_bend_between(path->claw, claw, seen, path->claw);
		vr_bend_insert(path, path->count, &bend);
		memcpy(path->body, to, sizeof(path->body));
	}
	vr_bend_straighten(path, claw, body, ray);
	path->wrapped = path->count ? vr_bend_far(claw, path->bends[0].place) : 0.0f;
	for (index = 1; index < path->count; index++)
		path->wrapped += vr_bend_far(path->bends[index - 1].place, path->bends[index].place);
}

int vr_rope_path_round(struct vr_rope_path const *path, float place[3])
{
	struct vr_rope_bend const *bend = &path->bends[path->count - 1];
	int axis;

	if (!path->count)
		return 0;
	for (axis = 0; axis < 3; axis++)
		place[axis] = bend->place[axis] + (bend->ledge ? bend->wall[axis] : bend->out[axis]) * VR_ROPE_ROUND;
	if (bend->ledge)
		place[2] = bend->place[2] + VR_ROPE_ROUND_UP;
	return 1;
}

#endif
