/*
VR_MAGAZINE.C

The reload by hand, as it is seen (vr.reload_gesture; the gesture itself is
vr_input.c's). The free hand takes a magazine and brings it to the
weapon; the game then reloads as at a press of the button, over the same
time. Here:

- The magazine is drawn in the hand on its way: the weapon's own model, with
  nothing of it but that node of its first-person animations (the "magazine";
  the rocket launcher's "tubes"; the shotgun's shell, its "bullet"). It is
  not in the weapon meanwhile (a shell's place is never seen).
- How the hand holds it, its fingers too, is the game's: somewhere in the
  weapon's reload animation the hand carries the magazine, away from the
  weapon and still in the hand. The frame where it moves least in the hand is
  looked for once, as a weapon comes into the hand. The needler's and the
  flamethrower's animations have no such frame, and plasma weapons no
  reload: those are only felt in the hand, and reload as before.
- Brought to the weapon, it goes from the hand into its place over
  VR_MAGAZINE_SETTLE seconds; and until the game has reloaded, the weapon
  stays as it rests in the player's hand, and the free hand the player's: the
  animation's hands would do again what the player has just done. The
  weapon's other parts move as animated (a bolt drawn back). A shotgun is
  loaded shell after shell from the first on, in its animation as always.

Nothing of the game's changes: the matrices are the drawn weapon's.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_arms.h"
#include "vr_magazine.h"
#include "vr_math.h"
#include "math/real_math.h"
#include "models/model_animation_definitions.h"
#include "tag_files/tag_groups.h"

#include <math.h>
#include <string.h>

/* ---------- constants */

/* the magazine is in the animation's hand where it is this far from its
place in the weapon, and no farther from the wrist (metres) */
#define VR_MAGAZINE_AWAY 0.06f
#define VR_MAGAZINE_REACH 0.45f
/* ... and moves in the hand less than this from the frame before (metres;
a turn as what is this far from its middle moves) */
#define VR_MAGAZINE_SLIP 0.004f
#define VR_MAGAZINE_ARM 0.05f
/* from the hand to its place in the weapon (seconds) */
#define VR_MAGAZINE_SETTLE 0.12f
/* the game begins to reload within this long of the gesture, or does not
(seconds: some ticks, the button's press among them) */
#define VR_MAGAZINE_WAIT 0.5f

/* ---------- globals */

static struct
{
	/* the graph the hold was looked for in, and the node held (NONE: no such
	frame): the node it hangs from, and the axis of its own across the weapon */
	struct animation_graph *graph;
	struct model *hands;
	short count;
	boolean one_round;
	short node, gun, wrist;
	short across;
	short parents[MAXIMUM_NODES_PER_ANIMATION];
	boolean of_magazine[MAXIMUM_NODES_PER_ANIMATION];
	/* the hand's nodes and the magazine from the wrist */
	real_matrix4x3 hold[MAXIMUM_NODES_PER_ANIMATION];

	/* the weapon as it last was idle, from its camera */
	long rest_weapon;
	real_matrix4x3 rest[MAXIMUM_NODES_PER_ANIMATION];

	/* the hand has the magazine; where it was last, from the weapon; how
	much of its way into the weapon is left (1 to 0) */
	boolean held;
	real_matrix4x3 held_from_gun;
	real settle;
	/* the weapon reloaded by hand (NONE), for how long, and whether the game
	reloads it yet */
	unsigned long reloads;
	boolean reloads_valid;
	long by_hand;
	boolean begun;
	real waited;
	/* since the last frame, a stall no more than a tenth */
	real seconds;

	boolean drawn_valid;
	real_matrix4x3 drawn[MAXIMUM_NODES_PER_ANIMATION];
} vr_magazine = { NULL, NULL, 0, FALSE, NONE, NONE, NONE };

/* ---------- private code */

static real vr_magazine_apart(
	float const a[3],
	float const b[3])
{
	float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];

	return (real)sqrt(x * x + y * y + z * z);
}

/* the first node named with `name` that is of neither hand, or NONE */
static short vr_magazine_node(
	struct animation_graph *graph,
	char const *name,
	short count)
{
	short index;

	for (index = 1; index < count; index++)
	{
		char const *of = vr_arms_graph_node_name(graph, index);

		if (strstr(of, name) && !strstr(of, " l ") && !strstr(of, " r "))
			return index;
	}
	return NONE;
}

/* the nodes as an animation has them in a frame, from the root's camera */
static void vr_magazine_animated(
	struct animation *animation,
	short frame,
	short count,
	real_matrix4x3 *matrices)
{
	real_orientation orientations[MAXIMUM_NODES_PER_ANIMATION];
	short index;

	animation_get_node_orientations(NULL, animation, frame, orientations);
	for (index = 0; index < count; index++)
	{
		real_matrix4x3 local;

		matrix4x3_from_orientation(&local, &orientations[index]);
		vr_arms_attach(vr_magazine.parents[index] == NONE ? global_identity4x3 : &matrices[vr_magazine.parents[index]],
			&local, &matrices[index]);
	}
}

/* the hold from the frame of `animation` where the magazine moves least in
the hand, if less than `best`; what it moves there */
static real vr_magazine_learn_from(
	struct animation *animation,
	short count,
	boolean const *of_hand,
	real best)
{
	real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION], rest, last, from_gun, from_wrist;
	short frame, index;

	for (frame = 0; frame < animation->frame_count; frame++)
	{
		real slip;

		vr_magazine_animated(animation, frame, count, matrices);
		vr_arms_detach(&matrices[vr_magazine.gun], &matrices[vr_magazine.node], &from_gun);
		vr_arms_detach(&matrices[vr_magazine.wrist], &matrices[vr_magazine.node], &from_wrist);
		if (frame == 0)
		{
			real_matrix4x3 const *magazine = &matrices[vr_magazine.node];

			/* (the weapon held ahead of the camera: across it is the camera's
			left) */
			rest = from_gun;
			vr_magazine.across = fabs(magazine->forward.j) > fabs(magazine->left.j) ?
				(fabs(magazine->forward.j) > fabs(magazine->up.j) ? 0 : 2) :
				(fabs(magazine->left.j) > fabs(magazine->up.j) ? 1 : 2);
		}
		else
		{
			slip = vr_magazine_apart(from_wrist.position.n, last.position.n) / VR_UNITS_PER_METRE +
				VR_MAGAZINE_ARM * (vr_magazine_apart(from_wrist.forward.n, last.forward.n) +
				vr_magazine_apart(from_wrist.up.n, last.up.n));
			if (slip < best &&
				vr_magazine_apart(from_gun.position.n, rest.position.n) > VR_MAGAZINE_AWAY * VR_UNITS_PER_METRE &&
				vr_magazine_apart(matrices[vr_magazine.node].position.n, matrices[vr_magazine.wrist].position.n) <
				VR_MAGAZINE_REACH * VR_UNITS_PER_METRE)
			{
				best = slip;
				for (index = 0; index < count; index++)
				{
					if (of_hand[index] || index == vr_magazine.node)
						vr_arms_detach(&matrices[vr_magazine.wrist], &matrices[index], &vr_magazine.hold[index]);
				}
			}
		}
		last = from_wrist;
	}
	return best;
}

/* the weapon's magazine among its graph's nodes, and how the hand holds it */
static void vr_magazine_learn(
	struct vr_magazine_frame const *frame,
	short count)
{
	static char const *const names[] = { "magazine", "tubes", "ammo" };
	struct animation_graph *graph = frame->graph;
	boolean of_hand[MAXIMUM_NODES_PER_ANIMATION];
	real best = VR_MAGAZINE_SLIP;
	short index;

	vr_magazine.graph = graph;
	vr_magazine.hands = frame->hands;
	vr_magazine.count = count;
	vr_magazine.one_round = frame->one_round;
	vr_magazine.node = NONE;
	vr_magazine.wrist = vr_arms_off_hand(graph, frame->hands, count, of_hand, vr_magazine.parents);
	if (vr_magazine.wrist == NONE)
		return;
	if (frame->one_round)
	{
		vr_magazine.node = vr_magazine_node(graph, "bullet", count);
	}
	else
	{
		for (index = 0; index < (short)(sizeof(names) / sizeof(names[0])) && vr_magazine.node == NONE; index++)
			vr_magazine.node = vr_magazine_node(graph, names[index], count);
	}
	if (vr_magazine.node == NONE)
		return;
	vr_magazine.gun = vr_magazine.parents[vr_magazine.node];
	if (vr_magazine.gun == NONE)
	{
		vr_magazine.node = NONE;
		return;
	}
	for (index = 0; index < count; index++)
	{
		vr_magazine.of_magazine[index] = index == vr_magazine.node ||
			(vr_magazine.parents[index] != NONE && vr_magazine.of_magazine[vr_magazine.parents[index]]);
	}
	for (index = 0; index < 2; index++)
	{
		struct animation *animation = frame->animations[index];

		if (animation && animation->type == _animation_base && animation->node_count == count)
			best = vr_magazine_learn_from(animation, count, of_hand, best);
	}
	if (!(best < VR_MAGAZINE_SLIP))
		vr_magazine.node = NONE;
}

/* the magazine's nodes at `place`, those under it as in `matrices` */
static void vr_magazine_put(
	real_matrix4x3 const *matrices,
	real_matrix4x3 const *place,
	real_matrix4x3 *out)
{
	real_matrix4x3 const was = matrices[vr_magazine.node];
	short index;

	for (index = vr_magazine.node; index < vr_magazine.count; index++)
	{
		if (vr_magazine.of_magazine[index])
		{
			real_matrix4x3 local;

			vr_arms_detach(&was, &matrices[index], &local);
			vr_arms_attach(place, &local, &out[index]);
		}
	}
}

/* the weapon as it rests in the hand: its parts but the magazine as they are
animated, from the weapon */
static void vr_magazine_rest(
	real_matrix4x3 *matrices,
	real_matrix4x3 const *camera)
{
	real_matrix4x3 animated[MAXIMUM_NODES_PER_ANIMATION];
	boolean part[MAXIMUM_NODES_PER_ANIMATION];
	short index;

	memcpy(animated, matrices, sizeof(animated[0]) * vr_magazine.count);
	for (index = 0; index < vr_magazine.count; index++)
	{
		short parent = vr_magazine.parents[index];

		part[index] = parent != NONE && !vr_magazine.of_magazine[index] && (parent == vr_magazine.gun || part[parent]);
		if (part[index])
		{
			real_matrix4x3 local;

			vr_arms_detach(&animated[parent], &animated[index], &local);
			vr_arms_attach(&matrices[parent], &local, &matrices[index]);
		}
		else
		{
			vr_arms_attach(camera, &vr_magazine.rest[index], &matrices[index]);
		}
	}
}

/* ---------- public code */

void vr_magazine_reset(
	void)
{
	memset(&vr_magazine, 0, sizeof(vr_magazine));
	vr_magazine.node = vr_magazine.gun = vr_magazine.wrist = NONE;
	vr_magazine.rest_weapon = vr_magazine.by_hand = NONE;
}

void vr_magazine_none(
	void)
{
	vr_magazine.held = vr_magazine.drawn_valid = FALSE;
	vr_magazine.by_hand = NONE;
	vr_magazine.settle = 0.0f;
	vr_magazine.reloads_valid = FALSE;
}

void vr_magazine_weapon(
	real_matrix4x3 *matrices,
	short count,
	struct vr_magazine_frame const *frame)
{
	boolean brought = vr_magazine.reloads_valid && frame->reloads != vr_magazine.reloads;
	short index;

	vr_magazine.drawn_valid = FALSE;
	vr_magazine.reloads = frame->reloads;
	vr_magazine.reloads_valid = TRUE;
	vr_magazine.seconds = frame->seconds > 0.0f && frame->seconds < 0.1f ? frame->seconds : 0.1f;
	if (vr_magazine.graph != frame->graph || vr_magazine.hands != frame->hands || vr_magazine.count != count ||
		vr_magazine.one_round != frame->one_round)
	{
		vr_magazine_learn(frame, count);
		vr_magazine.held = FALSE;
		vr_magazine.settle = 0.0f;
	}
	if (vr_magazine.node == NONE)
	{
		vr_magazine.held = FALSE;
		vr_magazine.by_hand = NONE;
		return;
	}
	if (frame->idle)
	{
		vr_magazine.rest_weapon = frame->weapon_index;
		for (index = 0; index < count; index++)
			vr_arms_detach(&frame->camera, &matrices[index], &vr_magazine.rest[index]);
	}
	if (brought && !frame->one_round && vr_magazine.rest_weapon == frame->weapon_index)
	{
		vr_magazine.by_hand = frame->weapon_index;
		vr_magazine.begun = FALSE;
		vr_magazine.waited = 0.0f;
		vr_magazine.settle = vr_magazine.held ? 1.0f : 0.0f;
	}
	vr_magazine.held = frame->held;
	if (vr_magazine.by_hand != NONE)
	{
		vr_magazine.waited += vr_magazine.seconds;
		if (vr_magazine.by_hand != frame->weapon_index ||
			(!frame->reloading && (vr_magazine.begun || vr_magazine.waited > VR_MAGAZINE_WAIT)))
		{
			vr_magazine.by_hand = NONE;
		}
		else if (frame->reloading)
		{
			vr_magazine.begun = TRUE;
			vr_magazine_rest(matrices, &frame->camera);
		}
	}
}

boolean vr_magazine_by_hand(
	void)
{
	return vr_magazine.by_hand != NONE;
}

real_matrix4x3 const *vr_magazine_hold(
	void)
{
	return vr_magazine.node != NONE ? vr_magazine.hold : NULL;
}

void vr_magazine_place(
	real_matrix4x3 *matrices,
	short count)
{
	real_matrix4x3 const *gun;
	real_matrix4x3 place;
	short index;
	int k;

	if (vr_magazine.node == NONE || count != vr_magazine.count)
		return;
	gun = &matrices[vr_magazine.gun];
	if (vr_magazine.held)
	{
		vr_arms_attach(&matrices[vr_magazine.wrist], &vr_magazine.hold[vr_magazine.node], &place);
		/* (in a mirrored hand it is not mirrored: turned over across the
		weapon, whose two sides are alike) */
		if (vr_arms_winding(&place) < 0.0f)
		{
			real_vector3d *across = vr_magazine.across == 0 ? &place.forward :
				vr_magazine.across == 1 ? &place.left : &place.up;

			for (k = 0; k < 3; k++)
				across->n[k] = -across->n[k];
		}
		vr_arms_detach(gun, &place, &vr_magazine.held_from_gun);
		for (index = 0; index < count; index++)
		{
			vr_magazine.drawn[index] = place;
			vr_magazine.drawn[index].scale = 0.0f;
		}
		vr_magazine_put(matrices, &place, vr_magazine.drawn);
		vr_magazine.drawn_valid = TRUE;
		/* (gathered to a point, as an arm not drawn is) */
		for (index = 0; index < count && !vr_magazine.one_round; index++)
		{
			if (vr_magazine.of_magazine[index])
				matrices[index].scale = 0.0f;
		}
	}
	else if (vr_magazine.settle > 0.0f)
	{
		real_matrix4x3 const *rest = &matrices[vr_magazine.node];
		real_matrix4x3 from;
		float t = (float)vr_magazine.settle, forward[3], up[3];

		vr_arms_attach(gun, &vr_magazine.held_from_gun, &from);
		t = t * t * (3.0f - 2.0f * t);
		place = *rest;
		for (k = 0; k < 3; k++)
		{
			place.position.n[k] += (from.position.n[k] - rest->position.n[k]) * t;
			forward[k] = rest->forward.n[k] + (from.forward.n[k] - rest->forward.n[k]) * t;
			up[k] = rest->up.n[k] + (from.up.n[k] - rest->up.n[k]) * t;
		}
		vr_arms_set_axes(&place, forward, up, vr_arms_winding(rest));
		vr_magazine_put(matrices, &place, matrices);
		vr_magazine.settle -= vr_magazine.seconds / VR_MAGAZINE_SETTLE;
	}
}

real_matrix4x3 const *vr_magazine_drawn(
	void)
{
	return vr_magazine.drawn_valid ? vr_magazine.drawn : NULL;
}

#endif
