/*
VR_TWIRL.C

After its melee's blow the game's pistol is turned right round in the hand
and caught again (its animation's last third). A headset's player strikes
with their own arm, over which the animation is not played (vr_view.c); the
twirl alone is, the weapon from the wrist as the animation has it, the wrist
the player's. A weapon has one if, once the blow is over, it turns away in
the hand that holds it, never far from it, and comes back as it was held.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_arms.h"
#include "vr_twirl.h"
#include "vr_math.h"
#include "models/model_animation_definitions.h"

#include <math.h>
#include <string.h>

/* no further from its hold than this on the way (metres: one that is passed
to the other hand is), and turned at least so far (the cosine: 120 degrees) */
#define VR_TWIRL_FURTHEST 0.30f
#define VR_TWIRL_TURNED -0.5f
/* two holds no further apart than this (metres, or an axis's end) are one */
#define VR_TWIRL_SAME 0.02f
/* frames from the weapon at rest to the twirl's first; frames a second */
#define VR_TWIRL_LEAD 3
#define VR_TWIRL_FRAMES 30.0f

/* ---------- globals */

/* each hand's weapon's: the melee it was looked for in, its first and last
frames (last 0: it has none), and whether it twirls and how far on it is
(frames, the lead's too) */
static struct
{
	struct animation *melee;
	struct model *hands;
	short wrist, gun, first, last;
	short parents[MAXIMUM_NODES_PER_ANIMATION];
	boolean on;
	real at;
} vr_twirls[2];

/* ---------- private code */

/* the weapon from the wrist in a frame of the melee */
static void vr_twirl_held(
	short other,
	short frame,
	short count,
	real_matrix4x3 *held)
{
	real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION];

	vr_arms_animated(vr_twirls[other].melee, frame, vr_twirls[other].parents, count, matrices);
	vr_arms_detach(&matrices[vr_twirls[other].wrist], &matrices[vr_twirls[other].gun], held);
}

static real vr_twirl_apart(
	float const a[3],
	float const b[3])
{
	return (real)sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

static boolean vr_twirl_same(
	real_matrix4x3 const *a,
	real_matrix4x3 const *b)
{
	return vr_twirl_apart(a->position.n, b->position.n) < VR_TWIRL_SAME * VR_UNITS_PER_METRE &&
		vr_twirl_apart(a->forward.n, b->forward.n) < VR_TWIRL_SAME && vr_twirl_apart(a->up.n, b->up.n) < VR_TWIRL_SAME;
}

static void vr_twirl_learn(
	short other,
	struct animation_graph *graph,
	struct model *hands,
	struct animation *melee,
	short count)
{
	real_matrix4x3 rest, struck, held;
	real turned = 1.0f;
	short key = melee ? melee->private_key_frame_index : 0, first = 0, last = 0, frame, index;

	vr_twirls[other].melee = melee;
	vr_twirls[other].hands = hands;
	vr_twirls[other].last = 0;
	vr_twirls[other].gun = NONE;
	if (!melee || melee->type != _animation_base || melee->node_count != count || key <= 0 ||
		key >= melee->frame_count - 1)
	{
		return;
	}
	vr_twirls[other].wrist = vr_arms_weapon_hand(graph, hands, count, vr_twirls[other].parents);
	for (index = 0; index < count && vr_twirls[other].gun == NONE; index++)
	{
		if (strstr(vr_arms_graph_node_name(graph, index), "gun"))
			vr_twirls[other].gun = index;
	}
	if (vr_twirls[other].wrist == NONE || vr_twirls[other].gun == NONE)
		return;
	vr_twirl_held(other, (short)(melee->frame_count - 1), count, &rest);
	vr_twirl_held(other, key, count, &struck);
	/* (held for the blow as it is through it; then away; then at rest) */
	for (frame = key; frame < melee->frame_count; frame++)
	{
		vr_twirl_held(other, frame, count, &held);
		if (vr_twirl_apart(held.position.n, rest.position.n) > VR_TWIRL_FURTHEST * VR_UNITS_PER_METRE)
			return;
		if (vr_twirl_same(&held, &struck))
			first = frame;
		if (!vr_twirl_same(&held, &rest))
			last = (short)(frame + 1);
		turned = MIN(turned, held.forward.i * rest.forward.i + held.forward.j * rest.forward.j +
			held.forward.k * rest.forward.k);
	}
	if (turned < VR_TWIRL_TURNED && last > first && last < melee->frame_count)
	{
		vr_twirls[other].first = first;
		vr_twirls[other].last = last;
	}
}

/* ---------- public code */

void vr_twirl_begin(
	short other)
{
	vr_twirls[other].on = TRUE;
	vr_twirls[other].at = 0.0f;
}

boolean vr_twirl(
	short other,
	struct animation_graph *graph,
	struct model *hands,
	struct animation *melee,
	boolean busy,
	real seconds,
	real_matrix4x3 *matrices,
	short count)
{
	real_matrix4x3 before, after, held, was;
	boolean of_gun[MAXIMUM_NODES_PER_ANIMATION];
	float forward[3], up[3];
	real part = vr_twirls[other].at;
	short from, to, index;

	if (!vr_twirls[other].on)
		return FALSE;
	if (vr_twirls[other].melee != melee || vr_twirls[other].hands != hands)
		vr_twirl_learn(other, graph, hands, melee, count);
	if (busy || !vr_twirls[other].last ||
		part >= (real)(VR_TWIRL_LEAD + vr_twirls[other].last - vr_twirls[other].first))
	{
		vr_twirls[other].on = FALSE;
		return FALSE;
	}
	vr_twirls[other].at += PIN(seconds, 0.0f, 0.1f) * VR_TWIRL_FRAMES;
	if (part < (real)VR_TWIRL_LEAD)
	{
		from = (short)(melee->frame_count - 1);
		to = vr_twirls[other].first;
		part /= (real)VR_TWIRL_LEAD;
	}
	else
	{
		from = (short)(part - (real)VR_TWIRL_LEAD);
		part -= (real)(VR_TWIRL_LEAD + from);
		from = (short)(from + vr_twirls[other].first);
		to = (short)(from + 1);
	}
	vr_twirl_held(other, from, count, &before);
	vr_twirl_held(other, to, count, &after);
	held = before;
	for (index = 0; index < 3; index++)
	{
		held.position.n[index] += (after.position.n[index] - before.position.n[index]) * part;
		forward[index] = before.forward.n[index] + (after.forward.n[index] - before.forward.n[index]) * part;
		up[index] = before.up.n[index] + (after.up.n[index] - before.up.n[index]) * part;
	}
	vr_arms_set_axes(&held, forward, up, vr_arms_winding(&before));
	/* (the weapon and its parts, as they are in it; a node's parent is always
	before it) */
	was = matrices[vr_twirls[other].gun];
	vr_arms_attach(&matrices[vr_twirls[other].wrist], &held, &matrices[vr_twirls[other].gun]);
	for (index = 0; index < count; index++)
	{
		short parent = vr_twirls[other].parents[index];

		of_gun[index] = index == vr_twirls[other].gun || (parent != NONE && of_gun[parent]);
		if (of_gun[index] && index != vr_twirls[other].gun)
		{
			real_matrix4x3 local;

			vr_arms_detach(&was, &matrices[index], &local);
			vr_arms_attach(&matrices[vr_twirls[other].gun], &local, &matrices[index]);
		}
	}
	return TRUE;
}

void vr_twirl_reset(
	void)
{
	memset(vr_twirls, 0, sizeof(vr_twirls));
}

#endif
