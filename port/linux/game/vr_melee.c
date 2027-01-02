/*
VR_MELEE.C

The melee by the hand (vr.gestures). A headset's player strikes what the
hand, or the weapon in it, touches, wherever the weapon points; the swing
itself is vr_input.c's, the blow the game's (units.c). Here:

- What a hand touches. Lines go from the eyes through the weapon, from its
  butt to its muzzle (or through the empty fist), and a little on: what they
  meet there is touched. From the eyes, so that a hand held through a wall or
  a door touches nothing behind it, and no farther than any player's melee
  reaches; and only what the game's blow, which leaves the body's head,
  lands on. A biped, a vehicle, glass that breaks and a door that a blow
  opens count; walls, the ground, what lies on it and a weapon that a foe
  holds before them do not.
- A closed fist that goes out touches a foe further on along its own way: in a
  headset a body two steps off looks near enough to hit, and there is none of
  the step that a boxer puts in it.
- The way each weapon strikes: its own first-person melee animation's, over
  the last frames before the blow (its key frame). The pistol jabs ahead, the
  assault rifle is shoved ahead and across, the plasma rifle comes down from
  above. A swing that way needs less speed (vr_input.c).

Nothing of the game's changes here.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_arms.h"
#include "vr_melee.h"
#include "infection.h"
#include "devices/device_machines.h"
#include "devices/devices.h"
#include "game/game_allegiance.h"
#include "models/model_animation_definitions.h"
#include "objects/objects.h"
#include "physics/collisions.h"
#include "tag_files/tag_groups.h"

#include <math.h>

/* ---------- constants */

enum
{
	/* collision_result's flags (as units.c has them) */
	_collision_result_breakable_surface_bit = 3
};

/* what is this far beyond the hand or the weapon is touched (metres): a
body has no weight in the hand to feel, and the arm slows before it */
#define VR_MELEE_BEYOND 0.30f
/* ... and further for a living foe. Less far with a weapon shorter than a
rifle, half of what it lacks (metres: a pistol's muzzle is 24 cm from the
grip, a rifle's 55). And up to so far under the eyes, from the first of these
angles below the horizon to the second (their sines): one asleep at the feet
is out of an arm's reach, and the bodies meet first */
#define VR_MELEE_RIFLE 0.55f
#define VR_MELEE_SHORT 0.5f
#define VR_MELEE_UNDER 0.75f
#define VR_MELEE_UNDER_FROM 0.4226f
#define VR_MELEE_UNDER_TO 0.7071f
/* ... and a fist going faster than this (metres a second) as far on along its
way, this much to each side of it (metres) */
#define VR_MELEE_THRUST_SPEED 1.5f
#define VR_MELEE_THRUST 1.15f
#define VR_MELEE_THRUST_BESIDE 0.22f
/* ... and this far beside the line from the eyes */
#define VR_MELEE_BESIDE 0.10f
/* no farther from the eyes than the game's melee reaches from the head
(unit_cause_player_melee_damage's 0.8 world units, less its rays' spread) */
#define VR_MELEE_REACH 0.75f
/* the blow's own reach from the body's head, and how near it a place gives
the blow no way (world units: units.c's) */
#define VR_MELEE_BLOW 0.8f
#define VR_MELEE_NO_WAY 0.05f
/* a weapon at least this long ahead of the grip has a butt this far behind
it (metres); its places looked at are this far apart */
#define VR_MELEE_LONG 0.35f
#define VR_MELEE_BUTT 0.25f
#define VR_MELEE_STEP 0.20f
#define VR_MELEE_MOST_STEPS 6
/* a stroke's way: from this many of its animation's frames before the blow */
#define VR_MELEE_STROKE 3

/* ---------- globals */

/* each hand's weapon's way, from the head: forward, left, up (the
animation's, a right hand's) */
static struct
{
	struct animation_graph *graph;
	struct model *hands;
	struct animation *melee;
	real_vector3d way;
} vr_melee_ways[2];

/* ---------- private code */

/* what a line met: its kind (VR_TOUCH_), the object, and the place */
static short vr_melee_met(
	long unit_index,
	real_point3d const *from,
	real_vector3d const *ray,
	long *object_index,
	real_point3d *point)
{
	struct collision_result collision;
	struct object_datum *object;

	*object_index = NONE;
	/* (through a weapon, one in a foe's hands too, as a headset's blow goes:
	units.c) */
	if (!collision_test_vector((_collision_test_for_projectiles_flags | _collision_test_objects_all_types_flags) &
		~FLAG(_collision_test_objects_weapons_bit), from, ray, unit_index, &collision))
	{
		return VR_TOUCH_NONE;
	}
	/* (into the opened vehicle that the player rides) */
	if (vr_board_meets(unit_index, from, ray, &collision))
		return VR_TOUCH_NONE;
	*point = collision.point;
	if (collision.type == _collision_result_structure)
		return TEST_FLAG(collision.flags, _collision_result_breakable_surface_bit) ? VR_TOUCH_ANY : VR_TOUCH_NONE;
	if (collision.type != _collision_result_object)
		return VR_TOUCH_NONE;
	*object_index = collision.object_index;
	object = object_get(*object_index);
	/* (what is carried or ridden: who carries it, the vehicle, as the
	game's melee has it) */
	if (object->object.parent_object_index != NONE && !infection_melee_rider_target(unit_index, *object_index) &&
		!vr_board_target(unit_index, *object_index))
	{
		*object_index = object->object.parent_object_index;
		object = object_get(*object_index);
	}
	switch (object->object.type)
	{
	case _object_type_biped:
		return !TEST_FLAG(object->object.damage_flags, _object_dead_bit) &&
			game_team_is_enemy(object_get(unit_index)->object.owner_team_index, object->object.owner_team_index) ?
			VR_TOUCH_FOE : VR_TOUCH_ANY;
	case _object_type_vehicle:
		return VR_TOUCH_ANY;
	case _object_type_machine:
		return TEST_FLAG(machine_get(*object_index)->machine.flags, _machine_opened_by_melee_attack_bit) ?
			VR_TOUCH_ANY : VR_TOUCH_NONE;
	}
	return VR_TOUCH_NONE;
}

/* a blow from the body's head toward a place lands on what is touched there
(the headset's eyes may be round a corner that the body's are not) */
static boolean vr_melee_lands(
	long unit_index,
	real_point3d const *head,
	real_point3d const *point,
	long object_index)
{
	real_vector3d ray;
	real_point3d met;
	long met_index;

	vector_from_points3d(head, point, &ray);
	if (!(normalize3d(&ray) > VR_MELEE_NO_WAY))
		return FALSE;
	ray.i *= VR_MELEE_BLOW;
	ray.j *= VR_MELEE_BLOW;
	ray.k *= VR_MELEE_BLOW;
	return vr_melee_met(unit_index, head, &ray, &met_index, &met) != VR_TOUCH_NONE && met_index == object_index;
}

/* ---------- code */

void vr_melee_touch(
	long unit_index,
	real_point3d const *eyes,
	real_point3d const *head,
	struct vr_melee_hand const *hand,
	real metre,
	struct vr_melee_touch *touch)
{
	real length = 0.0f, from = 0.0f, nearest = 0.0f;
	short steps = 0, step, lines = 0;
	real_vector3d thrust = hand->thrust;

	touch->kind = VR_TOUCH_NONE;
	touch->object_index = NONE;
	if (hand->armed)
	{
		real_vector3d ahead;

		vector_from_points3d(&hand->grip, &hand->muzzle, &ahead);
		length = MAX(dot_product3d(&ahead, &hand->barrel) / metre, 0.0f);
		from = length > VR_MELEE_LONG ? -VR_MELEE_BUTT : 0.0f;
		steps = (short)MIN((length - from) / VR_MELEE_STEP + 1.0f, (real)VR_MELEE_MOST_STEPS);
	}
	/* (the fist's own way, after all else) */
	if (!hand->armed && normalize3d(&thrust) > VR_MELEE_THRUST_SPEED)
		lines = 1;
	for (step = 0; step <= steps + lines; step++)
	{
		boolean thrusts = step > steps;
		real along = steps ? from + (length - from) * (real)step / (real)steps : 0.0f;
		real_point3d place;
		real_vector3d ahead, across, over;
		real distance, reach, touched, under, beside = VR_MELEE_BESIDE;
		short line;

		/* (ahead of the grip toward the muzzle, a little over it; behind it
		along the barrel) */
		if (along > 0.0f)
		{
			vector_from_points3d(&hand->grip, &hand->muzzle, &ahead);
			point_from_line3d(&hand->grip, &ahead, along / length, &place);
		}
		else if (along < 0.0f)
		{
			point_from_line3d(&hand->grip, &hand->barrel, along * metre, &place);
		}
		else
		{
			place = hand->grip;
		}
		vector_from_points3d(eyes, &place, &ahead);
		distance = normalize3d(&ahead);
		if (!(distance > 0.05f * metre))
			continue;
		touched = MIN(distance + VR_MELEE_BEYOND * metre, VR_MELEE_REACH);
		under = (-ahead.k - VR_MELEE_UNDER_FROM) / (VR_MELEE_UNDER_TO - VR_MELEE_UNDER_FROM);
		under = VR_MELEE_BEYOND + (VR_MELEE_UNDER - VR_MELEE_BEYOND) * PIN(under, 0.0f, 1.0f);
		reach = VR_MELEE_BEYOND + VR_MELEE_SHORT * MAX(VR_MELEE_RIFLE - length, 0.0f);
		reach = MIN(distance + MAX(reach, under) * metre, VR_MELEE_REACH);
		if (thrusts)
		{
			real_point3d end;

			/* (a foe alone: what else it goes at, it touches or not) */
			point_from_line3d(&place, &thrust, VR_MELEE_THRUST * metre, &end);
			vector_from_points3d(eyes, &end, &ahead);
			reach = normalize3d(&ahead);
			reach = MIN(reach, VR_MELEE_REACH);
			touched = 0.0f;
			beside = VR_MELEE_THRUST_BESIDE;
		}
		normalize3d(perpendicular3d(&ahead, &across));
		cross_product3d(&ahead, &across, &over);
		for (line = 0; line < 5; line++)
		{
			real aside = line == 1 ? 1.0f : line == 2 ? -1.0f : 0.0f, above = line == 3 ? 1.0f : line == 4 ? -1.0f : 0.0f;
			real_point3d point;
			real_vector3d ray;
			long object_index;
			real apart;
			short kind;

			ray.i = ahead.i * reach + (across.i * aside + over.i * above) * beside * metre;
			ray.j = ahead.j * reach + (across.j * aside + over.j * above) * beside * metre;
			ray.k = ahead.k * reach + (across.k * aside + over.k * above) * beside * metre;
			kind = vr_melee_met(unit_index, eyes, &ray, &object_index, &point);
			if (kind == VR_TOUCH_NONE || (kind != VR_TOUCH_FOE && distance3d(eyes, &point) > touched))
				continue;
			/* (a foe before all else; then where the weapon is nearest) */
			apart = distance3d(&place, &point);
			if ((kind > touch->kind || (kind == touch->kind && apart < nearest)) &&
				vr_melee_lands(unit_index, head, &point, object_index))
			{
				real_point3d origin = { 0.0f, 0.0f, 0.0f };

				if (object_index != NONE)
					object_get_origin(object_index, &origin);
				touch->kind = kind;
				touch->object_index = object_index;
				touch->point = point;
				vector_from_points3d(&origin, &point, &touch->place);
				touch->along = along;
				nearest = apart;
			}
		}
	}
}

void vr_melee_place(
	struct vr_melee_touch const *touch,
	real_point3d *point)
{
	real_point3d origin;

	*point = touch->point;
	if (touch->object_index != NONE && object_try_and_get(touch->object_index))
	{
		object_get_origin(touch->object_index, &origin);
		point_from_line3d(&origin, &touch->place, 1.0f, point);
	}
}

void vr_melee_way(
	short other,
	struct animation_graph *graph,
	struct model *hands,
	struct animation *melee,
	boolean left,
	float way[3])
{
	real_vector3d *stroke = &vr_melee_ways[other].way;

	if (vr_melee_ways[other].graph != graph || vr_melee_ways[other].hands != hands ||
		vr_melee_ways[other].melee != melee || !graph)
	{
		real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION];
		short parents[MAXIMUM_NODES_PER_ANIMATION];
		short count = graph ? (short)MIN(graph->nodes.count, MAXIMUM_NODES_PER_ANIMATION) : 0;
		short wrist = graph ? vr_arms_weapon_hand(graph, hands, count, parents) : NONE;

		vr_melee_ways[other].graph = graph;
		vr_melee_ways[other].hands = hands;
		vr_melee_ways[other].melee = melee;
		stroke->i = 1.0f;
		stroke->j = stroke->k = 0.0f;
		if (wrist != NONE && melee && melee->type == _animation_base && melee->node_count == count &&
			melee->private_key_frame_index > 0 && melee->private_key_frame_index < melee->frame_count)
		{
			real_point3d before;
			real_vector3d moved;

			vr_arms_animated(melee, (short)MAX(melee->private_key_frame_index - VR_MELEE_STROKE, 0), parents, count,
				matrices);
			before = matrices[wrist].position;
			vr_arms_animated(melee, melee->private_key_frame_index, parents, count, matrices);
			vector_from_points3d(&before, &matrices[wrist].position, &moved);
			/* (a stroke of less than a centimetre has no way) */
			if (normalize3d(&moved) > 0.003f)
				*stroke = moved;
		}
	}
	way[0] = left ? stroke->j : -stroke->j;
	way[1] = stroke->k;
	way[2] = -stroke->i;
}

void vr_melee_reset(
	void)
{
	csmemset(vr_melee_ways, 0, sizeof(vr_melee_ways));
}

#endif
