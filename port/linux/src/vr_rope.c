/*
VR_ROPE.C

The rope of the grappling hook. A body swings on it as a pendulum does, its
energy kept: at the game's thirty ticks a second a body only held back at the
rope's length loses a fifth of it in six seconds, so its speed on a taut rope
is the one its height gives it, not what is left of its way. Drawn in, the
rope pulls toward the anchor alone, and a swing made shorter gets faster by
itself.

A rope that goes taut on a falling body does not stop it dead: it slips
through the launcher, which holds at six times the body's weight and no more.
*/

#include "vr_rope.h"
#include "vr_sling.h"

#ifndef HALO_GLES

#include <math.h>
#include <string.h>

/* drawn in, a tick: aLTis's hook's 47 metres a second a second, and the brake
before the anchor */
#define VR_ROPE_DRAW 0.017f
#define VR_ROPE_BRAKE (90.0f * VR_ROPE_SPEED / 30.0f)
/* the most it holds a body back in a tick (60 metres a second a second) */
#define VR_ROPE_GRASP (60.0f * VR_ROPE_SPEED / 30.0f)
/* the fastest the arm draws it in */
#define VR_ROPE_TAKE (12.0f * VR_ROPE_SPEED)
/* in the air the spool takes loose rope in this fast, down to this length: a
body flown past its anchor then swings under it, and does not fall all the
rope it was let go of with. It leaves a hand's breadth or two: a body that
rocks between two ropes would else be drawn up by its own rocking */
#define VR_ROPE_LOOSE (4.0f * VR_ROPE_SPEED)
#define VR_ROPE_LOOSE_LEAST (3.0f * VR_ROPE_METRE)
#define VR_ROPE_LOOSE_LEFT (0.25f * VR_ROPE_METRE)
/* a swing slower than this dies down, by this part a second at rest */
#define VR_ROPE_SETTLES (2.5f * VR_ROPE_SPEED)
#define VR_ROPE_SETTLE 0.6f
/* so near (world units) the launcher steadies what it draws in, by this part a
tick at the end: a body that comes a little aside would else whirl about the
anchor */
#define VR_ROPE_NEAR (5.0f * VR_ROPE_METRE)
#define VR_ROPE_STEADY 0.3f
/* the arm turns the body no further from the rope's way than this (a sine: 44 degrees) */
#define VR_ROPE_ASIDE 0.7f
/* a body that is drawn against a wall, and so gets no nearer than this fast,
rubs along it, by this part a tick: with no feet on the ground it would rock to
and fro there, for as long as the launcher draws */
#define VR_ROPE_NEARER (5.0f * VR_ROPE_SPEED)
#define VR_ROPE_RUBS 0.5f
/* the hand's play (metres) */
#define VR_ROPE_PLAY 0.03f
/* over a ledge: up, against the wall under it, and across; how fast that
turns (60 metres a second a second); how far over the ledge the feet go, and
how near under its height they are to go across (world units) */
#define VR_ROPE_RISE (11.0f * VR_ROPE_SPEED)
#define VR_ROPE_LEAN (3.0f * VR_ROPE_SPEED)
#define VR_ROPE_OVER (7.0f * VR_ROPE_SPEED)
#define VR_ROPE_TURN (60.0f * VR_ROPE_SPEED / 30.0f)
#define VR_ROPE_LIP 0.08f
#define VR_ROPE_CLEAR 0.03f
#define VR_ROPE_THERE 0.06f
/* the speed that a stick pushed all the way wishes (7 metres a second) */
#define VR_ROPE_RUN (7.0f * VR_ROPE_SPEED)

static float vr_rope_dot(float const a[3], float const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* from a place to the rope's anchor: how far, and the way */
static float vr_rope_way(struct vr_rope const *rope, float const place[3], float way[3])
{
	float length;
	int axis;

	for (axis = 0; axis < 3; axis++)
		way[axis] = rope->anchor[axis] - place[axis];
	length = sqrtf(vr_rope_dot(way, way));
	for (axis = 0; axis < 3; axis++)
		way[axis] = length > 1e-5f ? way[axis] / length : 0.0f;
	return length;
}

/* the part of `velocity` across `way` */
static void vr_rope_across(float const velocity[3], float const way[3], float across[3])
{
	float along = vr_rope_dot(velocity, way);
	int axis;

	for (axis = 0; axis < 3; axis++)
		across[axis] = velocity[axis] - along * way[axis];
}

/* the arm's steering: the velocity turned across the rope, as fast as it was.
Once it has steered, the way is brought back to VR_ROPE_ASIDE from the rope's
whenever it is further, by the arm or as the claw is passed: else the body would
go round it for good */
static void vr_rope_steer(struct vr_rope *rope, float velocity[3], float const way[3], float near)
{
	float across[3], steer[3], along = vr_rope_dot(velocity, way), squared = vr_rope_dot(velocity, velocity);
	float hard, most = VR_ROPE_ASIDE * sqrtf(squared), limit, aside, part;
	int axis;

	vr_rope_across(rope->steer, way, steer);
	hard = sqrtf(vr_rope_dot(steer, steer));
	if ((!(hard > 0.0f) && !rope->steered) || !(most > 0.0f))
		return;
	vr_rope_across(velocity, way, across);
	/* (brought back as hard as the rope draws) */
	limit = sqrtf(vr_rope_dot(across, across)) - VR_ROPE_DRAW;
	if (limit < most)
		limit = most;
	if (hard > 0.0f)
	{
		/* (softer the nearer it is to that, and to the rope's end) */
		part = vr_rope_dot(across, steer) / (hard * most);
		part = (1.0f - near) * (part < 0.0f ? 1.0f : part > 1.0f ? 0.0f : 1.0f - part);
		for (axis = 0; axis < 3; axis++)
			across[axis] += steer[axis] * part * VR_ROPE_STEER;
		rope->steered = 1;
	}
	aside = sqrtf(vr_rope_dot(across, across));
	part = aside > limit ? limit / aside : 1.0f;
	aside *= part;
	squared -= aside * aside;
	aside = squared > 0.0f ? sqrtf(squared) : 0.0f;
	for (axis = 0; axis < 3; axis++)
		velocity[axis] = across[axis] * part + way[axis] * (along < 0.0f ? -aside : aside);
}

/* the rope drawn in by the launcher */
static void vr_rope_draw(struct vr_rope *rope, float const place[3], float velocity[3], float const anchor[3], float away)
{
	float left = away > VR_ROPE_HOLD ? away - VR_ROPE_HOLD : 0.0f, half = 0.5f * VR_ROPE_BRAKE;
	/* (what the brake, a tick at a time, still stops in what is left) */
	float wanted = sqrtf(2.0f * VR_ROPE_BRAKE * left + half * half) - half, step, along;
	float near = 1.0f - (away - VR_ROPE_HOLD) / VR_ROPE_NEAR, across[3], way[3], rubs = 0.0f, ends;
	int axis;

	memcpy(way, anchor, sizeof(way));
	ends = near < 0.0f ? 0.0f : near > 1.0f ? 1.0f : near;
	if (rope->bent)
	{
		float speed;

		for (axis = 0; axis < 3; axis++)
			way[axis] = rope->round[axis] - place[axis];
		speed = sqrtf(vr_rope_dot(way, way));
		for (axis = 0; axis < 3; axis++)
			way[axis] = speed > 1e-5f ? way[axis] / speed : anchor[axis];
		wanted = VR_ROPE_FASTEST;
		near = 0.0f;
	}
	near = near < 0.0f ? 0.0f : near > 1.0f ? 1.0f : near;
	along = vr_rope_dot(velocity, way);
	if (rope->gave > 0.0f && along < vr_rope_dot(rope->went, way) - 0.5f * rope->gave && along < VR_ROPE_NEARER)
		rubs = VR_ROPE_RUBS * (along > 0.0f ? 1.0f - along / VR_ROPE_NEARER : 1.0f);
	if (rubs < VR_ROPE_STEADY * near)
		rubs = VR_ROPE_STEADY * near;
	/* (it bears the body too on the way: a straight one) */
	velocity[2] += VR_ROPE_GRAVITY * (1.0f - near);
	vr_rope_across(velocity, way, across);
	for (axis = 0; axis < 3; axis++)
		velocity[axis] -= across[axis] * rubs;
	vr_rope_steer(rope, velocity, way, ends);

	/* (one that comes faster than it is drawn in is not held back by that) */
	along = vr_rope_dot(velocity, way);
	step = vr_sling_speed(along, rope->most);
	if (rope->steered)
	{
		/* (what it may be in all, less the way across) */
		float all = vr_rope_dot(velocity, velocity), left_over = vr_sling_speed(sqrtf(all), rope->most);

		left_over = left_over * left_over - (all - along * along);
		left_over = left_over > 0.0f ? sqrtf(left_over) : 0.0f;
		step = left_over > along ? left_over : along;
	}
	if (rope->shared > 0.0f && step > rope->shared)
		step = rope->shared;
	step = (wanted < step ? wanted : step) - along;
	step = step > VR_ROPE_DRAW ? VR_ROPE_DRAW : step < -VR_ROPE_BRAKE ? -VR_ROPE_BRAKE : step;
	for (axis = 0; axis < 3; axis++)
		velocity[axis] += way[axis] * step;
	rope->gave = step;
	rope->load = fabsf(step) / VR_ROPE_DRAW;
	if (rope->length > away)
		rope->length = away > VR_ROPE_HOLD ? away : VR_ROPE_HOLD;
}

/* the body held at the rope's length, `held` its velocity then; 0: slack, 1:
held, 2: the rope slips */
static int vr_rope_hold(struct vr_rope *rope, float const place[3], float held[3], float beyond)
{
	float next[3], way[3], over, grasp = VR_ROPE_GRASP + (beyond > 0.0f ? beyond : 0.0f);
	int axis, slips = 0;

	for (axis = 0; axis < 3; axis++)
		next[axis] = place[axis] + held[axis];
	over = vr_rope_way(rope, next, way) - rope->length;
	if (over <= 0.0f)
		return 0;
	if (over > grasp)
	{
		rope->length += over - grasp;
		over = grasp;
		slips = 1;
	}
	for (axis = 0; axis < 3; axis++)
		held[axis] += way[axis] * over;
	if (rope->load < over / grasp)
		rope->load = over / grasp;
	return slips ? 2 : 1;
}

void vr_rope_tick(struct vr_rope *ropes, int count, float const place[3], float velocity[3], int grounded)
{
	float frame[3] = { 0.0f, 0.0f, 0.0f }, free_velocity[3], held[3], way[3];
	float energy = 0.0f, away[2] = { 0.0f, 0.0f }, speed, wanted;
	int axis, index, pass, holds = 0, drawn = 0;

	if (count < 1 || count > 2)
		return;
	/* (one rope: as its anchor sees it, which may be on something that moves) */
	if (count == 1)
		memcpy(frame, ropes[0].moved, sizeof(frame));
	for (axis = 0; axis < 3; axis++)
	{
		/* (without the gravity, which the height gives) */
		float pushed = velocity[axis] + (axis == 2 ? VR_ROPE_GRAVITY : 0.0f) - frame[axis];

		energy += pushed * pushed;
		free_velocity[axis] = velocity[axis] - frame[axis];
	}
	for (index = 0; index < count; index++)
	{
		struct vr_rope *rope = &ropes[index];

		rope->load = 0.0f;
		away[index] = vr_rope_way(rope, place, way);
		if (rope->reel)
		{
			vr_rope_draw(rope, place, free_velocity, way, away[index]);
			drawn = 1;
		}
		else
		{
			rope->gave = 0.0f;
			rope->steered = 0;
		}
		if (rope->take > 0.0f)
		{
			float shorter = rope->length < away[index] ? rope->length : away[index];

			shorter -= rope->take < VR_ROPE_TAKE ? rope->take : VR_ROPE_TAKE;
			if (shorter < VR_ROPE_HOLD)
				shorter = VR_ROPE_HOLD;
			if (shorter < rope->length)
				rope->length = shorter;
			rope->take = 0.0f;
			drawn = 1;
		}
		if (!rope->reel && !rope->taut && !grounded)
		{
			float least = away[index] + VR_ROPE_LOOSE_LEFT;

			if (least < VR_ROPE_LOOSE_LEAST)
				least = VR_ROPE_LOOSE_LEAST;
			if (rope->length > least)
				rope->length = rope->length - VR_ROPE_LOOSE > least ? rope->length - VR_ROPE_LOOSE : least;
		}
	}
	memcpy(held, free_velocity, sizeof(held));
	/* (two pull against one another: held by each in turn, till both do) */
	for (pass = 0; pass < (count > 1 ? 4 : 1); pass++)
	{
		for (index = 0; index < count; index++)
		{
			int hold = vr_rope_hold(&ropes[index], place, held, away[index] - ropes[index].length);

			if (hold > holds)
				holds = hold;
			if (count > 1 && hold)
				ropes[index].taut = 1;
		}
	}
	speed = sqrtf(vr_rope_dot(held, held));
	if (count == 1)
	{
		/* (at the top of a swing there is none left: as it falls out) */
		wanted = energy - 2.0f * VR_ROPE_GRAVITY * held[2];
		if (holds == 1 && ropes[0].taut && !drawn && !grounded && speed > 1e-6f && wanted > 0.0f)
		{
			for (axis = 0; axis < 3; axis++)
				held[axis] *= sqrtf(wanted) / speed;
		}
		ropes[0].taut = holds == 1 && !grounded;
	}
	if (holds && !drawn && speed < VR_ROPE_SETTLES)
	{
		for (axis = 0; axis < 3; axis++)
			held[axis] *= 1.0f - VR_ROPE_SETTLE / 30.0f * (1.0f - speed / VR_ROPE_SETTLES);
	}
	for (axis = 0; axis < 3; axis++)
		velocity[axis] = held[axis] + frame[axis];
	speed = sqrtf(vr_rope_dot(velocity, velocity));
	for (axis = 0; axis < 3 && speed > VR_ROPE_FASTEST; axis++)
		velocity[axis] *= VR_ROPE_FASTEST / speed;
	for (index = 0; index < count; index++)
	{
		for (axis = 0; axis < 3; axis++)
			ropes[index].went[axis] = velocity[axis] - frame[axis];
	}
}

float vr_rope_play(float *play, float step)
{
	float taken = 0.0f;

	*play += step;
	if (*play < 0.0f)
		*play = 0.0f;
	if (*play > VR_ROPE_PLAY)
	{
		taken = *play - VR_ROPE_PLAY;
		*play = VR_ROPE_PLAY;
	}
	return taken;
}

int vr_rope_vault(float const place[3], float under, float const ledge[3], float velocity[3])
{
	float over = ledge[2] + VR_ROPE_CLEAR - (place[2] - under), wished[3], change[3], far, speed, most;
	int axis;

	wished[0] = ledge[0] - place[0];
	wished[1] = ledge[1] - place[1];
	far = sqrtf(wished[0] * wished[0] + wished[1] * wished[1]);
	if (far <= VR_ROPE_THERE && over <= VR_ROPE_CLEAR)
	{
		velocity[0] = velocity[1] = velocity[2] = 0.0f;
		return 0;
	}
	/* (leaning on the wall on the way up, all the way across once over it;
	slower before it stops) */
	speed = over > VR_ROPE_LIP ? VR_ROPE_LEAN : VR_ROPE_OVER;
	most = sqrtf(2.0f * VR_ROPE_TURN * far) * 0.8f;
	speed = speed > most ? most : speed;
	speed = speed > far ? far : speed;
	for (axis = 0; axis < 2; axis++)
		wished[axis] = far > 1e-5f ? wished[axis] / far * speed : 0.0f;
	most = over > 0.0f ? sqrtf(2.0f * VR_ROPE_TURN * over) * 0.8f : 0.0f;
	wished[2] = over > most ? most : over;
	wished[2] = wished[2] > VR_ROPE_RISE ? VR_ROPE_RISE : wished[2];
	for (axis = 0; axis < 3; axis++)
		change[axis] = wished[axis] - velocity[axis];
	speed = sqrtf(vr_rope_dot(change, change));
	for (axis = 0; axis < 3; axis++)
		velocity[axis] += speed > VR_ROPE_TURN ? change[axis] * (VR_ROPE_TURN / speed) : change[axis];
	return 1;
}

void vr_rope_air(float const velocity[2], float const wished[2], float most, float steer, float next[2])
{
	float speed = sqrtf(wished[0] * wished[0] + wished[1] * wished[1]);
	float going = sqrtf(velocity[0] * velocity[0] + velocity[1] * velocity[1]), way[2], along, more, side;
	int axis;

	next[0] = velocity[0];
	next[1] = velocity[1];
	if (!(speed > 1e-6f))
		return;
	way[0] = wished[0] / speed;
	way[1] = wished[1] / speed;
	along = velocity[0] * way[0] + velocity[1] * way[1];
	/* (turned, not when it wishes to go back: that brakes. A stick little
	pushed turns it little) */
	steer *= speed < VR_ROPE_RUN ? speed / VR_ROPE_RUN : 1.0f;
	if (steer > 0.0f && going > 1e-6f && along > -0.5f * going)
	{
		side = (velocity[0] * way[1] - velocity[1] * way[0]) / going;
		/* (no further than the wish) */
		if (along <= 0.0f || fabsf(side) * going > steer)
		{
			more = side < 0.0f ? -steer : steer;
			next[0] -= velocity[1] / going * more;
			next[1] += velocity[0] / going * more;
			more = going / sqrtf(going * going + steer * steer);
			next[0] *= more;
			next[1] *= more;
		}
		else
		{
			next[0] = way[0] * going;
			next[1] = way[1] * going;
		}
		along = next[0] * way[0] + next[1] * way[1];
	}
	more = speed > along ? speed - along : 0.0f;
	more = more > most ? most : more;
	for (axis = 0; axis < 2; axis++)
		next[axis] += way[axis] * more;
}

#endif
