/*
VR_SOLID.C

A hand, and the weapon in it, that stops at what is solid (display.vr,
vr.solid_hands). Nothing holds the player's own hand back: it goes on into the
wall, and what is drawn stays outside, at the place nearest to it, slides as it
slides and is with it again as it comes out.

Each hand is a few rods with round ends, held at a place that is always in the
open. Each frame it goes from there toward the real hand, by steps too short to
reach the other side of anything, and at each one what is near bounds it: a
face ahead of a rod's end, an edge beside a rod, the rods of the other hand. A
bound is a plane the point nearest to it may not cross. Of all the places on
the open side of them all, it takes the nearest to the real hand's: a metre
moved counts as so much of a turn (VR_SOLID_TURN), so a long barrel against a
wall is first pushed back and then, further in, turns aside. That is sought from
where the hand is, not from the real one, so that a barrel which turned to the
left stays there. There is no speed, no weight and no spring in it: a hand held
still gives the same place each frame, and cannot tremble.

This is the "god object" of haptics (Zilles and Salisbury, 1995), a rigid one
(Ortega, Redon and Coquillart, 2007), with bounds set before they are met, as
physics engines have them.

What it cannot know is whether a place it did not come to by itself is in the
open: as the player appears, is turned at once, or walks off while the hand is
caught behind a post. Lines from the eyes tell (they are in the open wherever
they are); until they do the hand is the real one, as without this. A held hand
goes back to the real one, once that is far enough from it and in the open, and
is seen to go: over VR_SOLID_EASE.
*/

#ifndef HALO_GLES

#include "vr_solid.h"
#include "vr_math.h"

#include <math.h>
#include <string.h>

/* a turn of one radian counts as this much of a move (metres) */
#define VR_SOLID_TURN 0.45f
/* a step moves no point of a rod by more than this much of its radius, and
turns by no more than this (radians); so many steps a frame at the most */
#define VR_SOLID_STEP 0.9f
#define VR_SOLID_STEP_TURN 0.3f
#define VR_SOLID_ROUNDS 10
/* so many bounds at once, and so many times over them */
#define VR_SOLID_BOUNDS 48
#define VR_SOLID_SWEEPS 24
/* a step may leave a hand this deep in something (metres: a turn's curve), and
no deeper than it was: else it is taken back, and tried again by so much of it,
its bounds gone over so many times. They ask then for no more than that: there
may be no room to be out of them all, but it can always stay as deep as it is,
and slide */
#define VR_SOLID_DEEP 0.001f
#define VR_SOLID_LESS 0.4f
#define VR_SOLID_SWEEPS_AGAIN 120
/* settled: no point moves more in a step (metres) */
#define VR_SOLID_STILL 0.00005f
/* a shape is another when a rod's end is further than this from where it was
(metres) */
#define VR_SOLID_SAME 0.01f
/* nearer than this (metres) to what bounds it, it touches it; and it has left
it when nothing has touched it for this long (seconds) */
#define VR_SOLID_TOUCH 0.002f
#define VR_SOLID_LEFT 0.1f
/* a hand held this far from the real one (metres, a turn counted as above) is
let go to it where that is in the open */
#define VR_SOLID_FAR 0.30f
/* a place that comes nearer than what the real hand did by more than this
(metres, radians) is eased to, over so long (seconds) */
#define VR_SOLID_JUMP 0.015f
#define VR_SOLID_JUMP_TURN 0.05f
#define VR_SOLID_EASE 0.12f
/* a move at the end of an arm this long (metres) turns it by as much */
#define VR_SOLID_ARM 0.2f
/* a weapon's rods: in so many slices along it; its barrel, no taller than this
much of the rest and at least so long (metres); no thinner nor thicker (their
radius); and none of it further behind the hand than this: what is behind the
shoulder is not seen, and would push the weapon ahead at every turn */
#define VR_SOLID_SLICES 12
#define VR_SOLID_THIN 0.55f
#define VR_SOLID_BARREL 0.12f
#define VR_SOLID_THINNEST 0.018f
#define VR_SOLID_THICKEST 0.075f
#define VR_SOLID_BEHIND 0.15f

struct vr_solid_bound
{
	/* the hand it holds, and the other (-1: the world) */
	int hand, other;
	/* the way out of it, and how far it is (metres; behind it: less than 0) */
	float normal[3], apart;
	/* how a turn of each moves the point there along it */
	float lever[2][3];
	/* how readily each gives way */
	float yields[2], whole, pushed;
	float point[3];
	long what;
};

static float vr_solid_dot(float const a[3], float const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void vr_solid_cross(float const a[3], float const b[3], float out[3])
{
	out[0] = a[1] * b[2] - a[2] * b[1];
	out[1] = a[2] * b[0] - a[0] * b[2];
	out[2] = a[0] * b[1] - a[1] * b[0];
}

static float vr_solid_length(float const v[3])
{
	return sqrtf(vr_solid_dot(v, v));
}

/* the turn of a rotation vector, and back (the shorter way round) */
static void vr_solid_turn_of(float const vector[3], float turn[4])
{
	float angle = vr_solid_length(vector), part = angle > 1e-6f ? sinf(angle * 0.5f) / angle : 0.5f;

	turn[0] = vector[0] * part;
	turn[1] = vector[1] * part;
	turn[2] = vector[2] * part;
	turn[3] = cosf(angle * 0.5f);
}

static void vr_solid_vector_of(float const from[4], float const to[4], float vector[3])
{
	float back[4], turn[4], sine, part;
	int axis;

	for (axis = 0; axis < 3; axis++)
		back[axis] = -from[axis];
	back[3] = from[3];
	vr_quaternion_multiply(to, back, turn);
	for (axis = 0; turn[3] < 0.0f && axis < 4; axis++)
		turn[axis] = -turn[axis];
	/* (its last is not negative now) */
	turn[3] = fabsf(turn[3]);
	sine = vr_solid_length(turn);
	part = sine > 1e-6f ? 2.0f * atan2f(sine, turn[3]) / sine : 2.0f;
	for (axis = 0; axis < 3; axis++)
		vector[axis] = turn[axis] * part;
}

static void vr_solid_turned(float const vector[3], float turn[4])
{
	float by[4], out[4], length;
	int axis;

	vr_solid_turn_of(vector, by);
	vr_quaternion_multiply(by, turn, out);
	length = sqrtf(vr_solid_dot(out, out) + out[3] * out[3]);
	for (axis = 0; axis < 4; axis++)
		turn[axis] = out[axis] / length;
}

/* a rod's ends in the world */
static void vr_solid_ends(struct vr_solid_pose const *pose, struct vr_solid_rod const *rod, float ends[2][3])
{
	int axis;

	vr_rotate(pose->turn, rod->a, ends[0]);
	vr_rotate(pose->turn, rod->b, ends[1]);
	for (axis = 0; axis < 3; axis++)
	{
		ends[0][axis] += pose->place[axis];
		ends[1][axis] += pose->place[axis];
	}
}

/* the points of two segments nearest to each other; how far apart */
static float vr_solid_nearest(float const a0[3], float const a1[3], float const b0[3], float const b1[3], float on_a[3],
	float on_b[3])
{
	float along_a[3], along_b[3], from[3], aa, bb, ab, af, bf, square, s = 0.0f, t = 0.0f;
	int axis;

	for (axis = 0; axis < 3; axis++)
	{
		along_a[axis] = a1[axis] - a0[axis];
		along_b[axis] = b1[axis] - b0[axis];
		from[axis] = a0[axis] - b0[axis];
	}
	aa = vr_solid_dot(along_a, along_a);
	bb = vr_solid_dot(along_b, along_b);
	ab = vr_solid_dot(along_a, along_b);
	af = vr_solid_dot(along_a, from);
	bf = vr_solid_dot(along_b, from);
	if (aa > 1e-9f)
	{
		square = aa * bb - ab * ab;
		if (bb > 1e-9f)
		{
			/* (side by side: their middles) */
			s = square > 1e-5f * aa * bb ? (ab * bf - af * bb) / square : 0.5f;
			s = s < 0.0f ? 0.0f : s > 1.0f ? 1.0f : s;
			t = (ab * s + bf) / bb;
			t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
		}
		s = (ab * t - af) / aa;
		s = s < 0.0f ? 0.0f : s > 1.0f ? 1.0f : s;
	}
	else if (bb > 1e-9f)
	{
		t = bf / bb;
		t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
	}
	for (axis = 0; axis < 3; axis++)
	{
		on_a[axis] = a0[axis] + along_a[axis] * s;
		on_b[axis] = b0[axis] + along_b[axis] * t;
		from[axis] = on_a[axis] - on_b[axis];
	}
	return vr_solid_length(from);
}

/* a point is over a face, not past one of its sides */
static int vr_solid_over(struct vr_solid_face const *face, float const point[3])
{
	int corner, axis;

	for (corner = 0; corner < face->count; corner++)
	{
		float const *a = face->corners[corner], *b = face->corners[corner + 1 < face->count ? corner + 1 : 0];
		float side[3], to[3], across[3];

		for (axis = 0; axis < 3; axis++)
		{
			side[axis] = b[axis] - a[axis];
			to[axis] = point[axis] - a[axis];
		}
		vr_solid_cross(side, to, across);
		if (vr_solid_dot(across, face->normal) < 0.0f)
			return 0;
	}
	return 1;
}

static struct vr_solid_bound *vr_solid_bound_new(struct vr_solid_bound *bounds, int *count, int hand, int other,
	float const normal[3], float apart, long what)
{
	struct vr_solid_bound *bound;
	int index;

	if (*count < VR_SOLID_BOUNDS)
		bound = &bounds[(*count)++];
	else
	{
		/* (no room: in the place of the one furthest away) */
		bound = bounds;
		for (index = 1; index < *count; index++)
		{
			if (bounds[index].apart > bound->apart)
				bound = &bounds[index];
		}
		if (bound->apart <= apart)
			return NULL;
	}
	bound->hand = hand;
	bound->other = other;
	memcpy(bound->normal, normal, sizeof(bound->normal));
	bound->apart = apart;
	bound->what = what;
	bound->pushed = 0.0f;
	return bound;
}

static void vr_solid_lever(struct vr_solid_bound *bound, int which, struct vr_solid_pose const *pose, float const point[3])
{
	float arm[3];
	int axis;

	for (axis = 0; axis < 3; axis++)
		arm[axis] = point[axis] - pose->place[axis];
	vr_solid_cross(arm, bound->normal, bound->lever[which]);
}

/* what of the world is within `reach` of a hand held at `pose` bounds it, and
how far any point of each of its rods may surely go (free) */
static void vr_solid_world_bounds(struct vr_solid_world const *world, int hand, struct vr_solid_shape const *shape,
	struct vr_solid_pose const *pose, float reach, struct vr_solid_bound *bounds, int *count, float *nearest)
{
	int index, rod, end, axis;

	for (rod = 0; rod < shape->count - shape->inner; rod++)
	{
		float ends[2][3], middle[3], half, radius = shape->rods[rod].radius;
		int one = !memcmp(shape->rods[rod].a, shape->rods[rod].b, sizeof(shape->rods[rod].a));

		vr_solid_ends(pose, &shape->rods[rod], ends);
		half = 0.0f;
		for (axis = 0; axis < 3; axis++)
		{
			middle[axis] = 0.5f * (ends[0][axis] + ends[1][axis]);
			half += (ends[1][axis] - middle[axis]) * (ends[1][axis] - middle[axis]);
		}
		half = sqrtf(half);
		for (index = 0; index < world->face_count; index++)
		{
			struct vr_solid_face const *face = &world->faces[index];
			float to[3], over, away;
			struct vr_solid_bound *bound;

			for (axis = 0; axis < 3; axis++)
				to[axis] = middle[axis] - face->middle[axis];
			away = vr_solid_length(to) - face->radius - half - radius;
			over = vr_solid_dot(face->normal, middle) - face->distance - half - radius;
			away = away > over ? away : over;
			if (away < *nearest)
				*nearest = away;
			if (away > reach)
				continue;
			for (end = 0; end < (one ? 1 : 2); end++)
			{
				float apart = vr_solid_dot(face->normal, ends[end]) - face->distance;

				if (apart < 0.0f || apart - radius > reach || !vr_solid_over(face, ends[end]))
					continue;
				bound = vr_solid_bound_new(bounds, count, hand, -1, face->normal, apart - radius, face->what);
				if (!bound)
					continue;
				for (axis = 0; axis < 3; axis++)
					bound->point[axis] = ends[end][axis] - face->normal[axis] * apart;
				vr_solid_lever(bound, 0, pose, ends[end]);
			}
		}
		for (index = 0; index < world->edge_count; index++)
		{
			struct vr_solid_edge const *edge = &world->edges[index];
			float on_rod[3], on_edge[3], normal[3], apart;
			struct vr_solid_bound *bound;

			apart = vr_solid_nearest(ends[0], ends[1], edge->a, edge->b, on_rod, on_edge);
			if (apart - radius < *nearest)
				*nearest = apart - radius;
			if (apart - radius > reach || apart < 1e-5f)
				continue;
			for (axis = 0; axis < 3; axis++)
				normal[axis] = (on_rod[axis] - on_edge[axis]) / apart;
			bound = vr_solid_bound_new(bounds, count, hand, -1, normal, apart - radius, edge->what);
			if (!bound)
				continue;
			memcpy(bound->point, on_edge, sizeof(bound->point));
			vr_solid_lever(bound, 0, pose, on_rod);
		}
	}
}

/* ... and of the other hand; the least there is between the two */
static float vr_solid_hands_bounds(struct vr_solid_hand const hands[2], struct vr_solid_pose const poses[2], float reach,
	struct vr_solid_bound *bounds, int *count)
{
	float least = 1e9f;
	int a, b, axis;

	for (a = 0; a < hands[0].shape.count; a++)
	{
		float ends[2][3];

		vr_solid_ends(&poses[0], &hands[0].shape.rods[a], ends);
		for (b = 0; b < hands[1].shape.count; b++)
		{
			float other[2][3], on_a[3], on_b[3], normal[3], apart, radius;
			struct vr_solid_bound *bound;

			vr_solid_ends(&poses[1], &hands[1].shape.rods[b], other);
			radius = hands[0].shape.rods[a].radius + hands[1].shape.rods[b].radius;
			apart = vr_solid_nearest(ends[0], ends[1], other[0], other[1], on_a, on_b);
			if (apart - radius < least)
				least = apart - radius;
			if (!bounds || apart - radius > reach)
				continue;
			for (axis = 0; axis < 3; axis++)
				normal[axis] = apart > 1e-5f ? (on_a[axis] - on_b[axis]) / apart : axis == 1 ? 1.0f : 0.0f;
			bound = vr_solid_bound_new(bounds, count, 0, 1, normal, apart - radius, 0);
			if (!bound)
				continue;
			for (axis = 0; axis < 3; axis++)
				bound->point[axis] = on_b[axis] + normal[axis] * hands[1].shape.rods[b].radius;
			vr_solid_lever(bound, 0, &poses[0], on_a);
			vr_solid_lever(bound, 1, &poses[1], on_b);
		}
	}
	return least;
}

/* the moves (a shift, then a turn) nearest to `moves` that all the bounds
allow: each pushed by as much as it is crossed, over and over, and what one
pushed too much given back */
static void vr_solid_settle(struct vr_solid_bound *bounds, int count, int sweeps, float moves[2][6])
{
	float const turn = 1.0f / (VR_SOLID_TURN * VR_SOLID_TURN);
	int sweep, index, axis;

	for (index = 0; index < count; index++)
	{
		struct vr_solid_bound *bound = &bounds[index];

		bound->whole = bound->yields[0] * (1.0f + vr_solid_dot(bound->lever[0], bound->lever[0]) * turn);
		if (bound->other >= 0)
			bound->whole += bound->yields[1] * (1.0f + vr_solid_dot(bound->lever[1], bound->lever[1]) * turn);
	}
	for (sweep = 0; sweep < sweeps; sweep++)
	{
		float most = 0.0f;

		for (index = 0; index < count; index++)
		{
			struct vr_solid_bound *bound = &bounds[index];
			float *move = moves[bound->hand], *other = bound->other >= 0 ? moves[bound->other] : NULL;
			float left = bound->apart + vr_solid_dot(bound->normal, move) + vr_solid_dot(bound->lever[0], move + 3);
			float push;

			if (!(bound->whole > 0.0f))
				continue;
			if (other)
				left -= vr_solid_dot(bound->normal, other) + vr_solid_dot(bound->lever[1], other + 3);
			push = -left / bound->whole;
			if (push < -bound->pushed)
				push = -bound->pushed;
			bound->pushed += push;
			if (fabsf(push) > most)
				most = fabsf(push);
			for (axis = 0; axis < 3; axis++)
			{
				move[axis] += bound->yields[0] * push * bound->normal[axis];
				move[axis + 3] += bound->yields[0] * push * turn * bound->lever[0][axis];
				if (other)
				{
					other[axis] -= bound->yields[1] * push * bound->normal[axis];
					other[axis + 3] -= bound->yields[1] * push * turn * bound->lever[1][axis];
				}
			}
		}
		if (most < 1e-6f)
			break;
	}
}

float vr_solid_reach(struct vr_solid_shape const *shape)
{
	float most = 0.0f;
	int rod;

	for (rod = 0; rod < shape->count; rod++)
	{
		float a = vr_solid_length(shape->rods[rod].a), b = vr_solid_length(shape->rods[rod].b);

		a = (a > b ? a : b) + shape->rods[rod].radius;
		most = a > most ? a : most;
	}
	return most;
}

/* the deepest a step may leave what was this deep: no deeper, but what was well
in as it was taken out or a door shut on it needs a hair's play to slide */
static float vr_solid_least(float depth)
{
	return depth < -2.0f * VR_SOLID_DEEP ? depth - VR_SOLID_STILL : depth;
}

/* the held hands go toward the real ones, `at` where each is (in and out), as
far as what is solid lets them; the bounds that hold them at the end */
static int vr_solid_go(struct vr_solid *solid, struct vr_solid_frame const *frame, int const on[2],
	struct vr_solid_pose at[2], struct vr_solid_bound *bounds)
{
	int each_other = frame->each_other && on[0] && on[1], count = 0, round, hand, axis, index;
	float reach[2], thin[2], depth[2] = { -1e9f, -1e9f }, less[2] = { 1.0f, 1.0f };
	float pair_depth = -1e9f, went[2] = { 0.0f, 0.0f };
	struct vr_solid_pose kept[2];

	memcpy(kept, at, sizeof(kept));
	for (hand = 0; hand < 2; hand++)
	{
		struct vr_solid_shape const *shape = &frame->hands[hand].shape;

		reach[hand] = vr_solid_reach(shape);
		thin[hand] = 1.0f;
		for (index = 0; index < shape->count; index++)
			thin[hand] = shape->rods[index].radius < thin[hand] ? shape->rods[index].radius : thin[hand];
	}
	for (round = 0; ; round++)
	{
		float now[2] = { 1e9f, 1e9f }, pair = 1e9f;
		int back[2];
		float moves[2][6], far_[2] = { 0.0f, 0.0f }, steps[2] = { 1.0f, 1.0f }, moved = 0.0f, apart = 1e9f;
		float nearest[2] = { 1e9f, 1e9f };
		int held[2] = { 0, 0 }, together = 0, there = 1;

		memset(moves, 0, sizeof(moves));
		count = 0;
		for (hand = 0; hand < 2; hand++)
		{
			if (!on[hand])
				continue;
			for (axis = 0; axis < 3; axis++)
				moves[hand][axis] = frame->hands[hand].real.place[axis] - at[hand].place[axis];
			vr_solid_vector_of(at[hand].turn, frame->hands[hand].real.turn, moves[hand] + 3);
			far_[hand] = vr_solid_length(moves[hand]) + vr_solid_length(moves[hand] + 3) * reach[hand];
		}
		if (each_other)
			apart = vr_solid_hands_bounds(frame->hands, at, far_[0] + far_[1] + VR_SOLID_TOUCH, bounds, &count);
		for (hand = 0; hand < 2; hand++)
		{
			if (on[hand])
			{
				vr_solid_world_bounds(&frame->world, hand, &frame->hands[hand].shape, &at[hand],
					far_[hand] + VR_SOLID_TOUCH, bounds, &count, &nearest[hand]);
			}
		}
		for (index = 0; index < count; index++)
		{
			struct vr_solid_bound *bound = &bounds[index];

			bound->yields[0] = bound->other >= 0 ? frame->hands[bound->hand].yields : 1.0f;
			bound->yields[1] = bound->other >= 0 ? frame->hands[bound->other].yields : 0.0f;
			if (bound->other < 0)
				now[bound->hand] = bound->apart < now[bound->hand] ? bound->apart : now[bound->hand];
			else
			{
				together = 1;
				/* (one that does not give way waits for no other: it goes
				through a bare hand that has nowhere to go) */
				if (bound->yields[0] > 0.0f && bound->yields[1] > 0.0f && bound->apart < pair)
					pair = bound->apart;
			}
		}
		/* (what the bounds ask may be more than there is room for, as in a
		gap that takes a weapon on its side alone: it stays where it was) */
		for (hand = 0; hand < 2; hand++)
			back[hand] = on[hand] && now[hand] < -VR_SOLID_DEEP && now[hand] < vr_solid_least(depth[hand]);
		/* (the two, where one is in the other, or would be with one of them
		taken back) */
		if ((pair < -VR_SOLID_DEEP && pair < vr_solid_least(pair_depth)) ||
			(back[0] != back[1] && pair < went[back[0] ? 0 : 1]))
		{
			back[0] = back[1] = 1;
		}
		for (hand = 0; hand < 2; hand++)
		{
			if (back[hand])
			{
				at[hand] = kept[hand];
				less[hand] *= VR_SOLID_LESS;
			}
			else
			{
				kept[hand] = at[hand];
				depth[hand] = now[hand];
			}
			went[hand] = 0.0f;
		}
		if (!back[0] && !back[1])
			pair_depth = pair;
		if ((back[0] || back[1]) && round < VR_SOLID_ROUNDS)
			continue;
		for (index = 0; index < count; index++)
		{
			struct vr_solid_bound *bound = &bounds[index];

			if (less[bound->hand] < 1.0f || (bound->other >= 0 && less[bound->other] < 1.0f))
			{
				float deep = bound->other >= 0 ? pair_depth : depth[bound->hand];

				bound->apart -= deep < 0.0f ? deep : 0.0f;
				bound->apart = bound->apart > 0.0f ? bound->apart : 0.0f;
			}
		}
		vr_solid_settle(bounds, count, less[0] < 1.0f || less[1] < 1.0f ? VR_SOLID_SWEEPS_AGAIN : VR_SOLID_SWEEPS, moves);
		for (index = 0; index < count; index++)
		{
			held[bounds[index].hand] |= bounds[index].pushed > 0.0f;
			if (bounds[index].other >= 0)
				held[bounds[index].other] |= bounds[index].pushed > 0.0f;
		}
		if (round == VR_SOLID_ROUNDS)
			break;
		/* (no further than what is not yet a bound may be met) */
		for (hand = 0; hand < 2; hand++)
		{
			float turn = vr_solid_length(moves[hand] + 3), whole = vr_solid_length(moves[hand]) + turn * reach[hand];
			float short_ = VR_SOLID_STEP * thin[hand], most = nearest[hand] > short_ ? nearest[hand] : short_;

			if (!on[hand])
				continue;
			if (each_other && apart * 0.5f < most)
				most = apart * 0.5f > short_ ? apart * 0.5f : short_;
			if (whole > most)
				steps[hand] = most / whole;
			if (count && turn * steps[hand] > VR_SOLID_STEP_TURN)
				steps[hand] = VR_SOLID_STEP_TURN / turn;
		}
		/* (what bounds the two bounds how they go together) */
		if (together)
			steps[0] = steps[1] = steps[0] < steps[1] ? steps[0] : steps[1];
		for (hand = 0; hand < 2; hand++)
		{
			if (!on[hand])
				continue;
			steps[hand] *= less[hand];
			went[hand] = (vr_solid_length(moves[hand]) + vr_solid_length(moves[hand] + 3) * reach[hand]) * steps[hand];
			if (!held[hand] && steps[hand] >= 1.0f)
			{
				at[hand] = frame->hands[hand].real;
				continue;
			}
			there = 0;
			for (axis = 0; axis < 3; axis++)
			{
				at[hand].place[axis] += moves[hand][axis] * steps[hand];
				moves[hand][axis + 3] *= steps[hand];
			}
			vr_solid_turned(moves[hand] + 3, at[hand].turn);
			far_[hand] = vr_solid_length(moves[hand]) * steps[hand] + vr_solid_length(moves[hand] + 3) * reach[hand];
			moved = far_[hand] > moved ? far_[hand] : moved;
		}
		if (there || moved < VR_SOLID_STILL)
			break;
	}
	solid->rounds = round;
	return count;
}

/* a hand at `pose` is in the open: nothing is between the eyes and any of it */
static int vr_solid_open(struct vr_solid_frame const *frame, int hand, struct vr_solid_pose const *pose)
{
	struct vr_solid_shape const *shape = &frame->hands[hand].shape;
	int rod;

	/* (with nothing near it, it is) */
	if (!frame->world.face_count && !frame->world.edge_count)
		return 1;
	if (!frame->world.clear(frame->world.context, frame->eyes, pose->place))
		return 0;
	for (rod = 0; rod < shape->count - shape->inner; rod++)
	{
		float ends[2][3];

		vr_solid_ends(pose, &shape->rods[rod], ends);
		/* (nor is anything across it) */
		if (!frame->world.clear(frame->world.context, frame->eyes, ends[0]) ||
			!frame->world.clear(frame->world.context, frame->eyes, ends[1]) ||
			!frame->world.clear(frame->world.context, ends[0], ends[1]))
		{
			return 0;
		}
	}
	return 1;
}

/* ... and there is room there for all of it, not its middle alone */
static int vr_solid_fits(struct vr_solid_frame const *frame, int hand, struct vr_solid_pose const *pose)
{
	struct vr_solid_bound bounds[VR_SOLID_BOUNDS];
	float nearest = 1e9f;
	int count = 0, index;

	if (!vr_solid_open(frame, hand, pose))
		return 0;
	vr_solid_world_bounds(&frame->world, hand, &frame->hands[hand].shape, pose, 0.0f, bounds, &count, &nearest);
	for (index = 0; index < count; index++)
	{
		if (bounds[index].apart < -VR_SOLID_DEEP)
			return 0;
	}
	return 1;
}

/* where a held hand goes back to: the real one's place, or the nearest beside
what that is against (its middle is in the open, its sides are not) */
static int vr_solid_back(struct vr_solid *solid, struct vr_solid_frame const *frame, int hand, struct vr_solid_pose *to)
{
	struct vr_solid_bound bounds[VR_SOLID_BOUNDS];
	struct vr_solid_pose at[2];
	int on[2] = { 0, 0 };

	*to = frame->hands[hand].real;
	if (!vr_solid_open(frame, hand, to))
		return 0;
	if (vr_solid_fits(frame, hand, to))
		return 1;
	on[hand] = 1;
	at[0] = at[1] = *to;
	vr_solid_go(solid, frame, on, at, bounds);
	*to = at[hand];
	return vr_solid_fits(frame, hand, to);
}

/* what a hand holds is another than it was (not by what the measure of it
wavers) */
static int vr_solid_changed(struct vr_solid_shape const *a, struct vr_solid_shape const *b)
{
	int rod, axis;

	if (a->count != b->count || a->inner != b->inner)
		return 1;
	for (rod = 0; rod < a->count; rod++)
	{
		for (axis = 0; axis < 3; axis++)
		{
			if (fabsf(a->rods[rod].a[axis] - b->rods[rod].a[axis]) > VR_SOLID_SAME ||
				fabsf(a->rods[rod].b[axis] - b->rods[rod].b[axis]) > VR_SOLID_SAME)
			{
				return 1;
			}
		}
	}
	return 0;
}

/* where a hand with this shape may start in the open: at `from`, or there with
what it holds straight up, as a long weapon is taken out before a wall: from
there it comes down as far as the wall lets it */
static int vr_solid_starts(struct vr_solid_frame const *frame, int hand, struct vr_solid_pose const *from,
	struct vr_solid_pose *held)
{
	static float const local_ahead[3] = { 0.0f, 0.0f, -1.0f }, up[3] = { 0.0f, 1.0f, 0.0f };
	struct vr_solid_pose raised = *from;
	float ahead[3], turn[4];

	if (vr_solid_open(frame, hand, from))
	{
		*held = *from;
		return 1;
	}
	vr_rotate(from->turn, local_ahead, ahead);
	vr_quaternion_between(ahead, up, turn);
	vr_quaternion_multiply(turn, from->turn, raised.turn);
	if (!vr_solid_open(frame, hand, &raised))
		return 0;
	*held = raised;
	return 1;
}

void vr_solid_update(struct vr_solid *solid, struct vr_solid_frame const *frame, struct vr_solid_result results[2])
{
	struct vr_solid_bound bounds[VR_SOLID_BOUNDS];
	struct vr_solid_pose at[2], before[2], drew[2], reals[2], goes[2], backs[2];
	float seconds = frame->seconds > 0.0f ? frame->seconds : 1.0f / 90.0f;
	float went[2] = { 0.0f, 0.0f };
	int on[2], rejoins[2] = { 0, 0 }, count, hand, axis, index;

	memset(results, 0, sizeof(results[0]) * 2);
	for (hand = 0; hand < 2; hand++)
	{
		struct vr_solid_hand const *in = &frame->hands[hand];

		results[hand].drawn = in->real;
		if (!in->on || !vr_finite(in->real.place, 3) || !vr_finite(in->real.turn, 4))
			memset(&solid->hands[hand], 0, sizeof(solid->hands[hand]));
		/* (what was known is from where the player was then) */
		for (axis = 0; axis < 3; axis++)
		{
			solid->hands[hand].held.place[axis] -= frame->moved[axis];
			solid->hands[hand].real.place[axis] -= frame->moved[axis];
			solid->hands[hand].drawn.place[axis] -= frame->moved[axis];
		}
		before[hand] = solid->hands[hand].held;
		drew[hand] = solid->hands[hand].drawn;
		reals[hand] = solid->hands[hand].real;
		on[hand] = in->on && !in->through && in->shape.count > 0 && in->shape.count <= VR_SOLID_RODS;
		if (frame->cut)
			solid->hands[hand].valid = solid->hands[hand].seen = 0;
		if (solid->hands[hand].seen)
		{
			float shift[3], turn[3];

			for (axis = 0; axis < 3; axis++)
				shift[axis] = in->real.place[axis] - reals[hand].place[axis];
			vr_solid_vector_of(reals[hand].turn, in->real.turn, turn);
			went[hand] = vr_solid_length(shift) + vr_solid_length(turn) * vr_solid_reach(&in->shape);
		}
		if (!on[hand])
			solid->hands[hand].valid = 0;
		/* (what it holds is another: from where it was held, if it can be) */
		else if (solid->hands[hand].valid && vr_solid_changed(&solid->hands[hand].shape, &in->shape))
			solid->hands[hand].valid = vr_solid_starts(frame, hand, &before[hand], &solid->hands[hand].held);
		if (on[hand] && !solid->hands[hand].valid)
			solid->hands[hand].valid = vr_solid_starts(frame, hand, &in->real, &solid->hands[hand].held);
		solid->hands[hand].shape = in->shape;
		on[hand] = on[hand] && solid->hands[hand].valid;
		at[hand] = solid->hands[hand].held;
	}
	count = vr_solid_go(solid, frame, on, at, bounds);
	/* a hand held too far from the real one goes back to it, if it is in the
	open there: the two at once, where they hold each other */
	for (hand = 0; hand < 2; hand++)
	{
		float away[3], turned[3];

		if (!on[hand])
			continue;
		for (axis = 0; axis < 3; axis++)
			away[axis] = frame->hands[hand].real.place[axis] - at[hand].place[axis];
		vr_solid_vector_of(at[hand].turn, frame->hands[hand].real.turn, turned);
		if (vr_solid_length(away) + vr_solid_length(turned) * VR_SOLID_TURN > VR_SOLID_FAR)
			rejoins[hand] = vr_solid_back(solid, frame, hand, &backs[hand]);
	}
	if ((rejoins[0] || rejoins[1]) && frame->each_other && on[0] && on[1])
	{
		goes[0] = rejoins[0] ? backs[0] : at[0];
		goes[1] = rejoins[1] ? backs[1] : at[1];
		if (vr_solid_hands_bounds(frame->hands, goes, 0.0f, NULL, NULL) < 0.0f)
		{
			/* (one alone would be in the other: both, or none) */
			rejoins[0] = rejoins[1] = vr_solid_back(solid, frame, 0, &backs[0]) && vr_solid_back(solid, frame, 1, &backs[1]) &&
				vr_solid_hands_bounds(frame->hands, backs, 0.0f, NULL, NULL) >= 0.0f;
		}
	}
	for (hand = 0; hand < 2; hand++)
	{
		struct vr_solid_hand const *in = &frame->hands[hand];
		struct vr_solid_result *out = &results[hand];
		float jump[3], jump_turn[3], real_moved[3];

		if (!in->on)
			continue;
		if (rejoins[hand])
		{
			at[hand] = backs[hand];
			out->rejoined = 1;
		}
		if (!on[hand])
			at[hand] = in->real;
		/* what holds it, the most pressed upon */
		for (index = 0; on[hand] && !out->rejoined && index < count; index++)
		{
			struct vr_solid_bound const *bound = &bounds[index];
			int second = bound->other == hand;

			if ((bound->hand != hand && !second) || !(bound->pushed > 0.0f || bound->apart < VR_SOLID_TOUCH))
				continue;
			if (out->kind != VR_SOLID_NOTHING && !(bound->pushed > out->speed))
				continue;
			out->kind = bound->other >= 0 ? VR_SOLID_OTHER : VR_SOLID_WORLD;
			out->what = bound->what;
			/* (for the choice alone; the speed is set below) */
			out->speed = bound->pushed;
			for (axis = 0; axis < 3; axis++)
				out->normal[axis] = second ? -bound->normal[axis] : bound->normal[axis];
			memcpy(out->point, bound->point, sizeof(out->point));
		}
		out->speed = 0.0f;
		for (axis = 0; axis < 3; axis++)
		{
			real_moved[axis] = solid->hands[hand].seen ? in->real.place[axis] - reals[hand].place[axis] : 0.0f;
			jump[axis] = before[hand].place[axis] - at[hand].place[axis];
		}
		if (out->kind != VR_SOLID_NOTHING)
		{
			float into = vr_solid_dot(real_moved, out->normal), along = 0.0f;

			for (axis = 0; axis < 3; axis++)
				along += (real_moved[axis] - into * out->normal[axis]) * (real_moved[axis] - into * out->normal[axis]);
			out->slides = sqrtf(along) / seconds;
			out->speed = into < 0.0f ? -into / seconds : 0.0f;
			out->met = !solid->hands[hand].touching;
			solid->hands[hand].touching = 1;
			solid->hands[hand].untouched = 0.0f;
		}
		else if (solid->hands[hand].touching)
		{
			solid->hands[hand].untouched += seconds;
			solid->hands[hand].touching = solid->hands[hand].untouched < VR_SOLID_LEFT;
		}
		/* a place it did not come to with the real hand is eased to */
		if (solid->hands[hand].seen)
		{
			/* (the other hand may have pushed it) */
			float may = 1.5f * (went[hand] + (out->kind == VR_SOLID_OTHER ? went[!hand] : 0.0f));

			vr_solid_vector_of(at[hand].turn, before[hand].turn, jump_turn);
			if (vr_solid_length(jump) > may + VR_SOLID_JUMP ||
				vr_solid_length(jump_turn) > may / VR_SOLID_ARM + VR_SOLID_JUMP_TURN)
			{
				for (axis = 0; axis < 3; axis++)
					solid->hands[hand].shift[axis] = drew[hand].place[axis] - at[hand].place[axis];
				vr_solid_vector_of(at[hand].turn, drew[hand].turn, solid->hands[hand].turn);
				solid->hands[hand].ease = VR_SOLID_EASE;
			}
		}
		solid->hands[hand].held = at[hand];
		solid->hands[hand].real = in->real;
		solid->hands[hand].seen = 1;
		out->drawn = at[hand];
		solid->hands[hand].ease -= seconds;
		if (solid->hands[hand].ease > 0.0f)
		{
			float left = solid->hands[hand].ease / VR_SOLID_EASE, turn[3];

			left = left * left * (3.0f - 2.0f * left);
			for (axis = 0; axis < 3; axis++)
			{
				out->drawn.place[axis] += solid->hands[hand].shift[axis] * left;
				turn[axis] = solid->hands[hand].turn[axis] * left;
			}
			vr_solid_turned(turn, out->drawn.turn);
		}
		else
		{
			solid->hands[hand].ease = 0.0f;
			memset(solid->hands[hand].shift, 0, sizeof(solid->hands[hand].shift));
			memset(solid->hands[hand].turn, 0, sizeof(solid->hands[hand].turn));
		}
		solid->hands[hand].drawn = out->drawn;
		out->moved = memcmp(&out->drawn, &in->real, sizeof(out->drawn)) != 0;
	}
}

/* the least and the most of the points between two depths; FALSE: none */
static int vr_solid_slice(float const (*points)[3], int count, float front, float back, float low[2], float high[2])
{
	int index, axis, any = 0;

	for (index = 0; index < count; index++)
	{
		if (points[index][2] < front || points[index][2] > back)
			continue;
		for (axis = 0; axis < 2; axis++)
		{
			low[axis] = any && low[axis] < points[index][axis] ? low[axis] : points[index][axis];
			high[axis] = any && high[axis] > points[index][axis] ? high[axis] : points[index][axis];
		}
		any = 1;
	}
	return any;
}

/* the middle one of some numbers */
static float vr_solid_middle(float *values, int count)
{
	int index, before;

	for (index = 1; index < count; index++)
	{
		float value = values[index];

		for (before = index; before > 0 && values[before - 1] > value; before--)
			values[before] = values[before - 1];
		values[before] = value;
	}
	return values[count / 2];
}

/* a rod along the barrel, no further back than behind the hand */
static int vr_solid_rod_along(struct vr_solid_rod *rod, float x, float y, float front, float back, float radius,
	float const offset[3])
{
	float middle = 0.5f * (front + back);

	front += radius;
	back -= radius;
	if (front > back)
		front = back = middle;
	rod->a[0] = rod->b[0] = x + offset[0];
	rod->a[1] = rod->b[1] = y + offset[1];
	rod->a[2] = front + offset[2];
	rod->b[2] = back + offset[2];
	rod->radius = radius;
	return 1;
}

int vr_solid_fit(float const (*points)[3], int count, float const offset[3], struct vr_solid_rod *rods, int most)
{
	float front = 1e9f, back = -1e9f, tall = 0.0f, low[VR_SOLID_SLICES][2], high[VR_SOLID_SLICES][2];
	float values[4][VR_SOLID_SLICES], thick, x, top, bottom, step;
	int index, slice, barrel = 0, body = 0, fitted = 0, any[VR_SOLID_SLICES];

	for (index = 0; index < count; index++)
	{
		if (!vr_finite(points[index], 3))
			return 0;
		front = points[index][2] < front ? points[index][2] : front;
		back = points[index][2] > back ? points[index][2] : back;
	}
	if (back + offset[2] > VR_SOLID_BEHIND)
		back = VR_SOLID_BEHIND - offset[2];
	step = (back - front) / VR_SOLID_SLICES;
	if (count < 3 || most < 1 || !(step > 0.05f / VR_SOLID_SLICES) || step > 3.0f / VR_SOLID_SLICES)
		return 0;
	for (slice = 0; slice < VR_SOLID_SLICES; slice++)
	{
		any[slice] = vr_solid_slice(points, count, front + step * slice, front + step * (slice + 1), low[slice], high[slice]);
		if (any[slice] && high[slice][1] - low[slice][1] > tall)
			tall = high[slice][1] - low[slice][1];
	}
	/* the barrel: what is thin ahead of the rest */
	while (barrel < VR_SOLID_SLICES && (!any[barrel] || high[barrel][1] - low[barrel][1] < VR_SOLID_THIN * tall))
		barrel++;
	if (step * barrel < VR_SOLID_BARREL || most < 3)
		barrel = 0;
	if (barrel)
	{
		for (slice = 0, index = 0; slice < barrel; slice++)
		{
			if (!any[slice])
				continue;
			values[0][index] = 0.5f * (low[slice][0] + high[slice][0]);
			values[1][index] = 0.5f * (low[slice][1] + high[slice][1]);
			values[2][index] = 0.25f * (high[slice][0] - low[slice][0] + high[slice][1] - low[slice][1]);
			index++;
		}
		thick = vr_solid_middle(values[2], index);
		thick = thick < VR_SOLID_THINNEST ? VR_SOLID_THINNEST : thick > VR_SOLID_THICKEST ? VR_SOLID_THICKEST : thick;
		fitted += vr_solid_rod_along(&rods[fitted], vr_solid_middle(values[0], index), vr_solid_middle(values[1], index),
			front, front + step * barrel + thick, thick, offset);
	}
	/* the rest: one along its top, and if it is taller than thick one along
	its bottom */
	for (slice = barrel; slice < VR_SOLID_SLICES; slice++)
	{
		if (!any[slice])
			continue;
		values[0][body] = 0.5f * (low[slice][0] + high[slice][0]);
		values[1][body] = low[slice][1];
		values[2][body] = 0.5f * (high[slice][0] - low[slice][0]);
		values[3][body] = high[slice][1];
		body++;
	}
	if (!body)
		return fitted;
	x = vr_solid_middle(values[0], body);
	bottom = vr_solid_middle(values[1], body);
	thick = vr_solid_middle(values[2], body);
	top = vr_solid_middle(values[3], body);
	thick = thick > 0.5f * (top - bottom) ? 0.5f * (top - bottom) : thick;
	thick = thick < VR_SOLID_THINNEST ? VR_SOLID_THINNEST : thick > VR_SOLID_THICKEST ? VR_SOLID_THICKEST : thick;
	front += step * barrel;
	if (top - bottom < 3.0f * thick || fitted + 2 > most)
		return fitted + vr_solid_rod_along(&rods[fitted], x, 0.5f * (top + bottom), front, back, thick, offset);
	fitted += vr_solid_rod_along(&rods[fitted], x, top - thick, front, back, thick, offset);
	return fitted + vr_solid_rod_along(&rods[fitted], x, bottom + thick, front, back, thick, offset);
}

void vr_solid_face_bound(struct vr_solid_face *face)
{
	int corner, axis;

	memset(face->middle, 0, sizeof(face->middle));
	face->radius = 0.0f;
	for (corner = 0; corner < face->count; corner++)
	{
		for (axis = 0; axis < 3; axis++)
			face->middle[axis] += face->corners[corner][axis] / (float)face->count;
	}
	for (corner = 0; corner < face->count; corner++)
	{
		float to[3], length;

		for (axis = 0; axis < 3; axis++)
			to[axis] = face->corners[corner][axis] - face->middle[axis];
		length = vr_solid_length(to);
		face->radius = length > face->radius ? length : face->radius;
	}
}
#endif
