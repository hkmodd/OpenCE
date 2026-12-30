/*
VR_ROPE_BEND.C

The grappling hook's rope round the corners of the level and of the things in
it. While nothing is between
the body and what it hangs from, the rope is straight. A tick after which
something is swept it over a corner: the corner is found between the place
from which the way was still clear and the one from which it is not, and the
rope bends there, a little off it. It comes off once it would bend the other
way: the straight way is then as far off the corner as the bend was, so that
a body that hangs still at the edge of a corner is not on it and off it by
turns.

A corner holds the rope where it met it: it does not slide along the edge.

A tick's way is swept in steps: a rope that swings fast is beyond a tree's
trunk by the end of one. And a thing may come to a rope that hangs still: no
place is left from which the way was clear, but one as the thing sees it.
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
/* a bend no further than this from the last is about the same corner, round which
the rope went on: that bend goes there (world units, 6 cm) */
#define VR_ROPE_SAME 0.02f
/* a rope sweeps over no more corners than this in a tick */
#define VR_ROPE_CORNERS 3
/* the rope's ends go no further than this between two looks (world units, 15 cm:
half a thin trunk), in no more steps than so many: the fastest rope's tick */
#define VR_ROPE_STEP 0.05f
#define VR_ROPE_STEPS 8
/* a thing that came to the rope did so within so many ticks */
#define VR_ROPE_CAME 4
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

/* nothing between them, whichever way one looks: a surface stops only what goes
in by it, so that from a place a hair under one all is clear; and one hit on its
very edge is missed at times, which the other way hardly is too */
static int vr_bend_clear(vr_rope_ray ray, float const from[3], float const to[3])
{
	struct vr_rope_met met;

	return !ray(from, to, &met) && !ray(to, from, &met);
}

/* the bend about the corner of what the rope goes in by and, `two`, out by; its
way out is known, and the rope's along it */
static void vr_bend_about(struct vr_rope_bend *bend, struct vr_rope_met const *in, struct vr_rope_met const *back, float const along[3],
	int two)
{
	struct vr_rope_met const *on = two && in->thing == VR_ROPE_LEVEL ? back : in;
	float turn[3];
	int axis;

	bend->thing = on->thing;
	bend->part = on->part;
	bend->rides = 0;
	vr_bend_cross(bend->out, along, turn);
	vr_bend_unit(turn);
	if (two)
		vr_bend_cross(in->normal, back->normal, bend->edge);
	if (!two || vr_bend_unit(bend->edge) < 0.05f || fabsf(vr_bend_dot(bend->edge, turn)) < 0.1f)
		memcpy(bend->edge, turn, sizeof(bend->edge));
	else if (vr_bend_dot(bend->edge, turn) < 0.0f)
		for (axis = 0; axis < 3; axis++)
			bend->edge[axis] = -bend->edge[axis];
	bend->ledge = 0;
	if (two && in->normal[2] > VR_ROPE_FLOOR && fabsf(back->normal[2]) < VR_ROPE_WALL)
	{
		bend->ledge = 1;
		memcpy(bend->wall, back->normal, sizeof(bend->wall));
	}
	else if (two && back->normal[2] > VR_ROPE_FLOOR && fabsf(in->normal[2]) < VR_ROPE_WALL)
	{
		bend->ledge = 1;
		memcpy(bend->wall, in->normal, sizeof(bend->wall));
	}
}

/* the bend a little off its corner, but into nothing else there, seen by both of
its neighbours: outward, or where the rope came from, whose way was clear; as far
as there is room. 0: nowhere. `two`, that it is outward */
static int vr_bend_off(struct vr_rope_bend *bend, float const a[3], float const b[3], float const back[3], vr_rope_ray ray, int *two)
{
	static float const parts[] = { 1.0f, 0.3f, 0.1f, 0.03f };
	int part, way, axis;

	for (part = 0; part < (int)(sizeof(parts) / sizeof(parts[0])); part++)
	{
		for (way = *two ? 0 : 1; way < 2; way++)
		{
			float const *out = way ? back : bend->out;
			float point[3];

			for (axis = 0; axis < 3; axis++)
				point[axis] = bend->place[axis] + out[axis] * VR_ROPE_OFF * parts[part];
			if (vr_bend_clear(ray, a, point) && vr_bend_clear(ray, point, b))
			{
				memcpy(bend->place, point, sizeof(point));
				if (way)
				{
					memcpy(bend->out, back, sizeof(bend->out));
					*two = 0;
				}
				return 1;
			}
		}
	}
	return 0;
}

/* the corner that a rope met whose ends went from `from` and `to`, clear, to
`from_now` and `to_now`; `seen`, how much of that way was clear. 0: none that a
rope lies on */
static int vr_bend_find(float const from[3], float const from_now[3], float const to[3], float const to_now[3],
	vr_rope_ray ray, struct vr_rope_bend *bend, float *seen)
{
	float clear = 0.0f, blocked = 1.0f, a[3], b[3], back[3], along[3], apart, t;
	struct vr_rope_met in, other;
	int half, axis, two;

	memset(bend, 0, sizeof(*bend));
	memset(&other, 0, sizeof(other));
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
	/* (the corner's other surface, from the other side; it alone, where the first
	is hit on its edge) */
	two = ray(b, a, &other);
	if (!ray(a, b, &in))
	{
		if (!two)
			return 0;
		in = other;
		two = 0;
	}
	two = two && vr_bend_dot(in.normal, other.normal) > -0.95f;
	vr_bend_between(a, b, 1.0f, along);
	for (axis = 0; axis < 3; axis++)
		along[axis] -= a[axis];
	apart = vr_bend_unit(along);
	for (axis = 0; axis < 3; axis++)
		back[axis] = in.point[axis] - a[axis];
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
		bend->out[axis] = in.normal[axis] + other.normal[axis];
	}
	if (!(vr_bend_unit(back) > 0.0f))
		return 0;
	if (!two || !(vr_bend_unit(bend->out) > 0.0f) || vr_bend_dot(bend->out, back) < 0.05f)
	{
		two = 0;
	}
	if (!vr_bend_off(bend, a, b, back, ray, &two))
		return 0;
	vr_bend_about(bend, &in, &other, along, two);
	*seen = clear;
	return 1;
}

/* the corner of a thing that came to a rope which lay still: as the thing sees
it, the rope came. 0: none of one that moves */
static int vr_bend_came(float const from[3], float const to[3], vr_rope_ray ray, struct vr_rope_bend *bend)
{
	struct vr_rope_met met;
	float from_was[3], to_was[3], seen;
	int axis, ticks;

	if (!ray(from, to, &met) || !(vr_bend_dot(met.moved, met.moved) > 0.0f))
		return 0;
	/* (a little further back than it went, where it also turned) */
	for (ticks = 1; ticks <= VR_ROPE_CAME; ticks *= 2)
	{
		for (axis = 0; axis < 3; axis++)
		{
			from_was[axis] = from[axis] + met.moved[axis] * ticks;
			to_was[axis] = to[axis] + met.moved[axis] * ticks;
		}
		if (vr_bend_find(from_was, from, to_was, to, ray, bend, &seen))
			return 1;
	}
	return 0;
}

static void vr_bend_insert(struct vr_rope_path *path, int at, struct vr_rope_bend const *bend)
{
	memmove(&path->bends[at + 1], &path->bends[at], (path->count - at) * sizeof(*bend));
	path->bends[at] = *bend;
	path->count++;
}

void vr_rope_path_drop(struct vr_rope_path *path, int index)
{
	path->count--;
	memmove(&path->bends[index], &path->bends[index + 1], (path->count - index) * sizeof(path->bends[0]));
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
			vr_rope_path_drop(path, index);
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

/* a step of a tick */
static void vr_bend_step(struct vr_rope_path *path, float const claw[3], float const body[3], vr_rope_ray ray)
{
	struct vr_rope_bend bend;
	float from[3], to[3], seen;
	int corner;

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
		if (corner == VR_ROPE_CORNERS || path->count >= VR_ROPE_BENDS)
			break;
		if (!vr_bend_find(straight ? path->claw : pivot, pivot, to, body, ray, &bend, &seen))
		{
			/* (no corner to lie on: through it, as from where it was clear) */
			if (!vr_bend_came(pivot, body, ray, &bend))
				break;
			seen = 1.0f;
		}
		vr_bend_between(to, body, seen, to);
		if (straight)
			vr_bend_between(path->claw, claw, seen, path->claw);
		if (!straight && vr_bend_far(bend.place, pivot) < VR_ROPE_SAME &&
			vr_bend_clear(ray, path->count > 1 ? path->bends[path->count - 2].place : claw, bend.place))
		{
			path->bends[path->count - 1] = bend;
		}
		else
		{
			vr_bend_insert(path, path->count, &bend);
		}
		memcpy(path->body, to, sizeof(path->body));
	}
	vr_bend_straighten(path, claw, body, ray);
}

void vr_rope_path_tick(struct vr_rope_path *path, float const claw[3], float const body[3], vr_rope_ray ray)
{
	struct vr_rope_bend bend;
	float claw_was[3], body_was[3], at[3], to[3], far = vr_bend_far(path->claw, claw), most = vr_bend_far(path->body, body);
	int index, step, steps;

	/* (what came between two bends that lay still) */
	for (index = 0; index < path->count && path->count < VR_ROPE_BENDS; index++)
	{
		float const *before = index ? path->bends[index - 1].place : path->claw;

		if (!vr_bend_clear(ray, before, path->bends[index].place) && vr_bend_came(before, path->bends[index].place, ray, &bend))
			vr_bend_insert(path, index++, &bend);
	}
	memcpy(claw_was, path->claw, sizeof(claw_was));
	memcpy(body_was, path->body, sizeof(body_was));
	most = far > most ? far : most;
	steps = most < VR_ROPE_STEP * VR_ROPE_STEPS ? 1 + (int)(most / VR_ROPE_STEP) : VR_ROPE_STEPS;
	for (step = 1; step < steps; step++)
	{
		vr_bend_between(claw_was, claw, (float)step / (float)steps, at);
		vr_bend_between(body_was, body, (float)step / (float)steps, to);
		vr_bend_step(path, at, to, ray);
	}
	vr_bend_step(path, claw, body, ray);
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
