/*
VR_CATCH_LIVE.C

The live grenades about a headset's player, caught and thrown back (vr.catch;
port/linux/src/vr_catch.c has the hand).

The grenade in the hand is the one that was thrown: the game's own projectile,
at rest in the hand and not drawn there, for the hand is drawn at the headset's
rate and the game moves it at its own; what is seen is its model, as of one
taken from the chest (vr_grenades.c). Its fuse runs on, its hiss and its light
are its own, and it goes off where it is. The hand feels the fuse: a beat that
hurries.

It leaves as one of the player's own does (network_vr.c): as hard as the arm
threw it, and theirs, for who is hurt by it.

In a game with no network alone: each machine of a network game moves its own
copy of a grenade, and none would know of the hand.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "halo_vr.h"
#include "network_vr.h"
#include "vr_catch_live.h"
#include "vr_input.h"
#include "vr_math.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "items/projectiles.h"
#include "networking/network_game_globals.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/unit_definitions.h"

#include <string.h>

/* ---------- constants */

/* a hand catches what is this near it (the player's metres), and what flies
this near it from a tick ago to a tick and a half ahead */
#define VR_CATCH_NEAR 0.24f
#define VR_CATCH_FLYING 0.32f
#define VR_CATCH_BEFORE 1.0f
#define VR_CATCH_AHEAD 1.5f
/* faster than this it flies (world units a tick: 2 m/s) */
#define VR_CATCH_FLIES 0.022f
/* one caught at the last moment goes off no sooner than this (ticks), a
fragmentation grenade's own half second too: time for an arm to throw it, not
to look at it; and no sooner than this once thrown: time to be far away */
#define VR_CATCH_LEAST_TICKS 45.0f
#define VR_CATCH_FLIGHT_TICKS 24.0f
/* the beats in the hand: this part of what is left of the fuse apart, within
these (seconds) */
#define VR_CATCH_BEAT_PART 0.22f
#define VR_CATCH_BEAT_LEAST 0.07f
#define VR_CATCH_BEAT_MOST 0.45f

/* ---------- globals */

static struct
{
	/* each hand's: the grenade it could catch, the one it holds, its kind, the
	catches and throws as last counted, and the time to the next beat */
	long near_index[VR_HAND_COUNT];
	long held_index[VR_HAND_COUNT];
	int type[VR_HAND_COUNT];
	unsigned long catches[VR_HAND_COUNT], throws[VR_HAND_COUNT];
	real beat[VR_HAND_COUNT];
} vr_catch_live = { { NONE, NONE }, { NONE, NONE } };

/* ---------- code */

void vr_catch_reset(
	void)
{
	int hand;
	float velocity[3];

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		vr_catch_live.near_index[hand] = vr_catch_live.held_index[hand] = NONE;
		vr_catch_live.catches[hand] = vr_input_catches(hand);
		vr_catch_live.throws[hand] = vr_input_catch_throws(hand, velocity);
	}
}

int vr_catch_type(
	int hand)
{
	return vr_catch_live.held_index[hand] == NONE ? NONE : vr_catch_live.type[hand];
}

int vr_render_catch_reach(
	int hand)
{
	return vr_catch_live.near_index[hand] != NONE;
}

int vr_render_catch_gone(
	int hand)
{
	return vr_catch_live.held_index[hand] == NONE;
}

/* the kind of grenade a projectile is, or NONE */
static int vr_catch_kind(
	struct projectile_datum const *projectile)
{
	struct game_globals const *globals = scenario_get_game_globals();
	short type;

	for (type = 0; type < globals->grenades.count && type < NUMBER_OF_UNIT_GRENADE_TYPES; type++)
	{
		if (TAG_BLOCK_GET_ELEMENT(&globals->grenades, type, struct game_globals_grenade)->projectile.index ==
			projectile->definition_index)
		{
			return type;
		}
	}
	return NONE;
}

/* how far `point` is from where the grenade is and will soon be */
static real vr_catch_distance(
	struct projectile_datum const *projectile,
	real_point3d const *point)
{
	real_vector3d const *velocity = &projectile->object.translational_velocity;
	real_vector3d to;
	real_point3d nearest;
	real speed = dot_product3d(velocity, velocity), along = 0.0f;

	vector_from_points3d(&projectile->object.position, point, &to);
	if (speed > 0.0f)
		along = PIN(dot_product3d(&to, velocity) / speed, -VR_CATCH_BEFORE, VR_CATCH_AHEAD);
	point_from_line3d(&projectile->object.position, velocity, along, &nearest);
	return distance3d(&nearest, point);
}

/* the grenade nearest each hand, of those in its reach */
static void vr_catch_look(
	struct vr_catch_view const *view)
{
	struct object_iterator iterator;
	struct projectile_datum *projectile;
	real nearest[VR_HAND_COUNT];
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		vr_catch_live.near_index[hand] = NONE;
		nearest[hand] = 1.0f;
	}
	object_iterator_new(&iterator, _object_mask_projectile, 0);
	while ((projectile = object_iterator_next(&iterator)) != NULL)
	{
		real reach = magnitude3d(&projectile->object.translational_velocity) > VR_CATCH_FLIES ? VR_CATCH_FLYING : VR_CATCH_NEAR;

		if (projectile->object.parent_object_index != NONE || projectile_is_attached(projectile) ||
			vr_catch_kind(projectile) == NONE || projectile_fuse(iterator.index) == 0.0f ||
			iterator.index == vr_catch_live.held_index[VR_HAND_LEFT] || iterator.index == vr_catch_live.held_index[VR_HAND_RIGHT])
		{
			continue;
		}
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			/* (parts of its reach, so that one at rest is not further than one
			that flies) */
			real apart = vr_catch_distance(projectile, &view->hand[hand]) / (reach * view->metre);

			if (view->valid[hand] && apart < nearest[hand])
			{
				nearest[hand] = apart;
				vr_catch_live.near_index[hand] = iterator.index;
			}
		}
	}
}

static struct projectile_datum *vr_catch_held(
	int hand)
{
	return vr_catch_live.held_index[hand] == NONE ? NULL :
		object_try_and_get_and_verify_type(vr_catch_live.held_index[hand], _object_mask_projectile);
}

/* it leaves the hand, its velocity the hand's (LOCAL's; NULL: it falls) */
static void vr_catch_leaves(
	struct vr_catch_view const *view,
	int hand,
	float const local[3])
{
	long projectile_index = vr_catch_live.held_index[hand];
	struct unit_datum *unit = unit_try_and_get(view->unit_index);
	real_vector3d velocity;
	real speed;

	vr_catch_live.held_index[hand] = NONE;
	object_set_visibility(projectile_index, TRUE);
	set_real_vector3d(&velocity, 0.0f, 0.0f, 0.0f);
	if (local && unit)
	{
		vr_local_to_world(local, view->heading, velocity.n);
		scale_vector3d(&velocity, 1.0f / (3.048f * TICKS_PER_SECOND), &velocity);
		speed = magnitude3d(&velocity);
		scale_vector3d(&velocity, network_vr_throw_scale(speed,
			unit_definition_get(unit->definition_index)->unit.grenade_velocity / TICKS_PER_SECOND), &velocity);
		platform_log("vr: a caught grenade thrown back by the %s hand at %.1f m/s, %.1f s of its fuse left",
			hand == VR_HAND_LEFT ? "left" : "right", (double)(speed * 3.048f * TICKS_PER_SECOND),
			(double)(projectile_fuse(projectile_index) / TICKS_PER_SECOND));
	}
	projectile_let_go(projectile_index, &velocity, local ? VR_CATCH_FLIGHT_TICKS : 0.0f, unit ? view->unit_index : NONE);
}

/* it stays in the hand: there, unless a wall stands between it and the eyes */
static void vr_catch_stays(
	struct vr_catch_view const *view,
	int hand)
{
	struct collision_result collision;
	real_vector3d offset;
	real left = projectile_fuse(vr_catch_live.held_index[hand]) / TICKS_PER_SECOND;

	vector_from_points3d(&view->eyes, &view->hand[hand], &offset);
	if (view->valid[hand] && !collision_test_vector(FLAG(_collision_test_structure_bit) |
		FLAG(_collision_test_front_facing_surfaces_bit), &view->eyes, &offset, view->unit_index, &collision))
	{
		object_translate(vr_catch_live.held_index[hand], &view->hand[hand], NULL);
	}
	vr_catch_live.beat[hand] -= view->seconds;
	if (left >= 0.0f && vr_catch_live.beat[hand] <= 0.0f)
	{
		vr_catch_live.beat[hand] = PIN(left * VR_CATCH_BEAT_PART, VR_CATCH_BEAT_LEAST, VR_CATCH_BEAT_MOST);
		vr_haptic(hand, 0.35f, 0.025f);
	}
}

void vr_catch_frame(
	struct vr_catch_view const *view)
{
	int hand;
	/* (a local game's own server takes no one else: vr_rules_active) */
	boolean can = view->unit_index != NONE && (game_connection() == _game_connection_local || network_game_is_splitscreen_local());

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		float velocity[3];
		unsigned long catches = vr_input_catches(hand), throws = vr_input_catch_throws(hand, velocity);
		boolean caught = catches != vr_catch_live.catches[hand], threw = throws != vr_catch_live.throws[hand];
		struct projectile_datum *projectile;

		vr_catch_live.catches[hand] = catches;
		vr_catch_live.throws[hand] = throws;
		/* (went off, or was taken away with its level) */
		if (vr_catch_live.held_index[hand] != NONE && !vr_catch_held(hand))
			vr_catch_live.held_index[hand] = NONE;
		if (vr_catch_live.held_index[hand] != NONE && (threw || !can || !vr_input_catch_held(hand)))
			vr_catch_leaves(view, hand, threw && can ? velocity : NULL);
		/* (the one the hand was at the frame before, if it is still there) */
		if (caught && can && vr_input_catch_held(hand) && vr_catch_live.near_index[hand] != NONE &&
			vr_catch_live.near_index[hand] != vr_catch_live.held_index[!hand])
		{
			vr_catch_live.held_index[hand] = vr_catch_live.near_index[hand];
			projectile = vr_catch_held(hand);
			if (!projectile || projectile_is_attached(projectile))
			{
				vr_catch_live.held_index[hand] = NONE;
			}
			else
			{
				vr_catch_live.type[hand] = vr_catch_kind(projectile);
				vr_catch_live.beat[hand] = 0.12f;
				platform_log("vr: a live grenade (%d) caught by the %s hand, at %.1f m/s, %.1f s of its fuse left",
					vr_catch_live.type[hand], hand == VR_HAND_LEFT ? "left" : "right",
					(double)(magnitude3d(&projectile->object.translational_velocity) * 3.048f * TICKS_PER_SECOND),
					(double)(projectile_fuse(vr_catch_live.held_index[hand]) / TICKS_PER_SECOND));
				projectile_hold(vr_catch_live.held_index[hand], VR_CATCH_LEAST_TICKS);
				object_set_visibility(vr_catch_live.held_index[hand], FALSE);
				vr_haptic(hand, 0.9f, 0.05f);
			}
		}
		if (vr_catch_live.held_index[hand] != NONE)
			vr_catch_stays(view, hand);
	}
	if (can)
		vr_catch_look(view);
	else
		vr_catch_live.near_index[VR_HAND_LEFT] = vr_catch_live.near_index[VR_HAND_RIGHT] = NONE;
}

#endif
