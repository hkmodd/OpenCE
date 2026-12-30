/*
VR_PUNCH.C

What a headset's player's closed fist does to what it hits (vr.fists), where
the game is the player's own or their friends'. In a friend's, the host does it
to its own world, told of the blow (network_vr_blow.c). It is
the game's melee blow, from the body's head to where the fist touched
(units.c), as many times as hard as the fist was fast (vr_fist.c), with no wait
between one and the next and no animation of a weapon that is at the back. And
the body goes where the arm sent it, as one that a blast throws: by the weight
its tag gives it: a grunt flies, an elite is knocked back, a hunter staggers.

A body in the air of a punch is a blow itself: it bowls over the foes it runs
into, who go with some of its speed, and it takes a wall as hard as it meets
it.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "halo_vr.h"
#include "vr_fist.h"
#include "vr_punch.h"
#include "network_vr_blow.h"
#include "vr_sword.h"
#include "game/game_allegiance.h"
#include "objects/damage.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "physics/collision_usage.h"
#include "units/bipeds.h"
#include "units/units.h"

#include <math.h>

/* ---------- constants */

/* world units a tick, of metres a second */
#define VR_PUNCH_TICK (1.0f / (3.048f * 30.0f))
/* a friend, or a body with no life in it, takes no more than this of a throw */
#define VR_PUNCH_FRIEND 0.35f
/* a thrown body runs into who is this near (world units: the two's own), at
this speed or more (metres a second), and gives them so much of it */
#define VR_PUNCH_NEAR 0.5f
#define VR_PUNCH_BOWLS 4.0f
#define VR_PUNCH_PASSES 0.6f
#define VR_PUNCH_KEEPS 0.65f
#define VR_PUNCH_BOWLED 9.0f
/* a wall takes this much of its speed in a tick, or it is none (metres a
second), and that is a blow for so much */
#define VR_PUNCH_CRASH 6.0f
#define VR_PUNCH_CRASHED 6.0f
/* it is thrown no longer than this (ticks), nor once this slow (metres a
second) after so many */
#define VR_PUNCH_LONGEST 90
#define VR_PUNCH_SLOW 1.5f
#define VR_PUNCH_LEAVES 5

/* ---------- globals */

static struct
{
	/* each hand's blow that waits for the tick */
	boolean waits[VR_HAND_COUNT];
	struct vr_melee_touch touch[VR_HAND_COUNT];
	real_vector3d velocity[VR_HAND_COUNT];
	/* the one that lands now (else the blow is the game's own) */
	boolean lands;
	int hand;
	real strength;
	struct vr_punch_body thrown[VR_PUNCH_THROWN];
} vr_punch;

/* ---------- private code */

static real vr_punch_speed(
	real_vector3d const *velocity)
{
	return magnitude3d(velocity) / VR_PUNCH_TICK;
}

/* a blow with no hand in it, on the way the body goes */
static void vr_punch_hurts(
	long unit_index,
	long object_index,
	long damage_index,
	real_vector3d const *way,
	real blow)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct object_datum *object = object_get(object_index);
	struct damage_data damage;

	if (damage_index == NONE || !(blow > 0.0f))
		return;
	damage_data_new(&damage, damage_index);
	damage.multiplier = blow;
	SET_FLAG(damage.flags, _damage_area_of_effect_bit, TRUE);
	damage.location = object->object.location;
	damage.owner_object_index = unit_index;
	damage.owner_team_index = unit->object.owner_team_index;
	damage.owner_player_index = unit->unit.player_index;
	damage.origin = damage.epicenter = object->object.bounding_sphere_center;
	damage.direction = *way;
	normalize3d(&damage.direction);
	/* (a guest's body in the air is no blow that their machine reports) */
	network_damage_vr_dealing(TRUE);
	object_cause_damage(&damage, object_index, NONE, NONE, NONE, NULL);
	network_damage_vr_dealing(FALSE);
}

/* the body gets this velocity (world units a tick), and is watched: thrown by
the unit's blow, of that damage */
static void vr_punch_throws(
	long thrower_index,
	long damage_index,
	long object_index,
	real_vector3d const *velocity)
{
	struct object_datum *object = object_try_and_get(object_index);
	real_vector3d acceleration = *velocity;
	short index, place = 0;

	/* (nor a player: theirs is their own machine's) */
	if (!object || object->object.type != _object_type_biped || object->object.parent_object_index != NONE ||
		((struct unit_datum *)object)->unit.player_index != NONE)
	{
		return;
	}
	/* (biped_accelerate gives the living half) */
	if (!TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		scale_vector3d(&acceleration, 2.0f, &acceleration);
	biped_accelerate(object_index, &acceleration);
	for (index = 0; index < VR_PUNCH_THROWN; index++)
	{
		if (vr_punch.thrown[index].unit_index == object_index || vr_punch.thrown[index].unit_index == NONE)
		{
			place = index;
			break;
		}
		if (vr_punch.thrown[index].ticks > vr_punch.thrown[place].ticks)
			place = index;
	}
	vr_punch.thrown[place].unit_index = object_index;
	vr_punch.thrown[place].thrower_index = thrower_index;
	vr_punch.thrown[place].damage_index = damage_index;
	vr_punch.thrown[place].velocity = object->object.translational_velocity;
	vr_punch.thrown[place].ticks = 0;
}

static boolean vr_punch_flies(
	long unit_index)
{
	short index;

	for (index = 0; index < VR_PUNCH_THROWN; index++)
	{
		if (vr_punch.thrown[index].unit_index == unit_index)
			return TRUE;
	}
	return FALSE;
}

/* the foes that a thrown body runs into */
static void vr_punch_runs_into(
	long unit_index,
	struct vr_punch_body *body,
	real speed)
{
	struct object_datum *object = object_get(body->unit_index);
	long near_indices[16];
	short count, index;
	real passed, blow = vr_punch_bowls(speed, &passed);

	if (!(blow > 0.0f))
		return;
	count = objects_in_sphere(_object_mask_biped, _object_mask_biped, &object->object.location,
		&object->object.bounding_sphere_center, VR_PUNCH_NEAR, near_indices, NUMBEROF(near_indices));
	for (index = 0; index < count; index++)
	{
		struct object_datum *other = object_get(near_indices[index]);
		real_vector3d way, thrown;
		real weight;

		if (near_indices[index] == body->unit_index || near_indices[index] == unit_index ||
			TEST_FLAG(other->object.damage_flags, _object_dead_bit) || vr_punch_flies(near_indices[index]) ||
			((struct unit_datum *)other)->unit.player_index != NONE ||
			!game_team_is_enemy(object_get(unit_index)->object.owner_team_index, other->object.owner_team_index))
		{
			continue;
		}
		/* (not one it leaves behind) */
		vector_from_points3d(&object->object.bounding_sphere_center, &other->object.bounding_sphere_center, &way);
		if (dot_product3d(&way, &body->velocity) <= 0.0f)
			continue;
		weight = object_definition_get(other->definition_index)->object.acceleration_scale;
		scale_vector3d(&body->velocity, passed * weight, &thrown);
		thrown.k += 1.5f * weight * VR_PUNCH_TICK;
		vr_punch_hurts(unit_index, near_indices[index], body->damage_index, &body->velocity, blow);
		vr_punch_throws(unit_index, body->damage_index, near_indices[index], &thrown);
		scale_vector3d(&object->object.translational_velocity, VR_PUNCH_KEEPS, &object->object.translational_velocity);
		body->velocity = object->object.translational_velocity;
		platform_log("vr: a thrown body bowls over %08lx at %.1f m/s", near_indices[index], (double)speed);
		return;
	}
}

static void vr_punch_bodies(
	long unit_index)
{
	short index;

	for (index = 0; index < VR_PUNCH_THROWN; index++)
	{
		struct vr_punch_body *body = &vr_punch.thrown[index];
		struct object_datum *object = body->unit_index == NONE ? NULL : object_try_and_get(body->unit_index);
		real before, now, blow;

		if (body->unit_index != NONE && body->thrower_index != unit_index)
			continue;
		if (!object || object->object.parent_object_index != NONE || ++body->ticks > VR_PUNCH_LONGEST)
		{
			body->unit_index = NONE;
			continue;
		}
		before = vr_punch_speed(&body->velocity);
		now = vr_punch_speed(&object->object.translational_velocity);
		blow = vr_punch_crashes(before, now);
		if (blow > 0.0f && !TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		{
			platform_log("vr: a thrown body crashes, %.1f to %.1f m/s", (double)before, (double)now);
			vr_punch_hurts(unit_index, body->unit_index, body->damage_index, &body->velocity, blow);
		}
		body->velocity = object->object.translational_velocity;
		if (now < VR_PUNCH_SLOW && body->ticks > VR_PUNCH_LEAVES)
			body->unit_index = NONE;
		else
			vr_punch_runs_into(unit_index, body, now);
	}
}

/* ---------- code */

real vr_punch_bowls(
	real speed,
	real *passed)
{
	*passed = 0.0f;
	if (speed < VR_PUNCH_BOWLS)
		return 0.0f;
	*passed = VR_PUNCH_PASSES;
	return speed / VR_PUNCH_BOWLED;
}

real vr_punch_crashes(
	real before,
	real after)
{
	return before - after < VR_PUNCH_CRASH ? 0.0f : (before - after) / VR_PUNCH_CRASHED;
}

void vr_punch_strikes(
	int hand,
	struct vr_melee_touch const *touch,
	real_vector3d const *velocity)
{
	vr_punch.waits[hand] = touch->kind != VR_TOUCH_NONE;
	vr_punch.touch[hand] = *touch;
	vr_punch.velocity[hand] = *velocity;
}

void vr_punch_reset(
	void)
{
	short index;

	csmemset(&vr_punch, 0, sizeof(vr_punch));
	for (index = 0; index < VR_PUNCH_THROWN; index++)
		vr_punch.thrown[index].unit_index = NONE;
}

void vr_player_punches(
	long unit_index)
{
	int hand;

	if (vr_render_punching_unit(unit_index))
		vr_sword_tick(unit_index);
	/* (a guest's too, on their host) */
	vr_punch_bodies(unit_index);
	if (!vr_render_fists() || !vr_render_punching_unit(unit_index))
		return;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (!vr_punch.waits[hand])
			continue;
		vr_punch.waits[hand] = FALSE;
		vr_punch.hand = hand;
		vr_punch.lands = TRUE;
		vr_punch.strength = vr_fist_strength(magnitude3d(&vr_punch.velocity[hand]));
		unit_cause_player_melee_damage(unit_index);
		vr_punch.lands = FALSE;
	}
}

int vr_player_punch_point(
	long unit_index,
	real_point3d *point,
	long *object_index)
{
	if (!vr_punch.lands || !vr_render_punching_unit(unit_index))
		return FALSE;
	vr_melee_place(&vr_punch.touch[vr_punch.hand], point);
	*object_index = vr_punch.touch[vr_punch.hand].object_index;
	return TRUE;
}

float vr_player_punch_damage(
	long unit_index)
{
	return !vr_punch.lands || !vr_render_punching_unit(unit_index) ? 1.0f : vr_fist_damage(vr_punch.strength);
}

float vr_player_punch_shove(
	long unit_index)
{
	return !vr_punch.lands || !vr_render_punching_unit(unit_index) ? 1.0f : vr_fist_shove(vr_punch.strength);
}

int vr_player_punch_told(
	long unit_index,
	long object_index)
{
	struct network_vr_blow blow;
	real_point3d origin, point;

	if (!vr_punch.lands || !vr_render_punching_unit(unit_index) || !network_vr_blow_asks())
		return FALSE;
	if (object_index == NONE)
		return TRUE;
	csmemset(&blow, 0, sizeof(blow));
	blow.hand = (short)vr_punch.hand;
	blow.object_index = object_index;
	/* (what stood before what the hand touched is struck where it was going) */
	vr_melee_place(&vr_punch.touch[vr_punch.hand], &point);
	object_get_origin(object_index, &origin);
	vector_from_points3d(&origin, &point, &blow.place);
	scale_vector3d(&vr_punch.velocity[vr_punch.hand], VR_PUNCH_TICK, &blow.way);
	network_vr_blow_send(unit_index, &blow);
	return TRUE;
}

void vr_punch_throws_body(
	long unit_index,
	long object_index,
	long damage_index,
	real_vector3d const *velocity,
	int foe)
{
	struct object_datum *object = object_try_and_get(object_index);
	real_vector3d thrown;
	real strength = vr_fist_strength(magnitude3d(velocity));

	if (!object || object->object.type != _object_type_biped)
		return;
	if (!foe && !TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		strength *= VR_PUNCH_FRIEND;
	vr_fist_throw(velocity->n, strength, object_definition_get(object->definition_index)->object.acceleration_scale,
		thrown.n);
	platform_log("vr: the fist, %.1f m/s, throws %08lx at %.1f m/s", (double)magnitude3d(velocity), object_index,
		(double)magnitude3d(&thrown));
	scale_vector3d(&thrown, VR_PUNCH_TICK, &thrown);
	vr_punch_throws(unit_index, damage_index, object_index, &thrown);
}

void vr_player_punched(
	long unit_index,
	long object_index,
	long damage_index)
{
	if (vr_punch.lands && vr_render_punching_unit(unit_index))
	{
		vr_punch_throws_body(unit_index, object_index, damage_index, &vr_punch.velocity[vr_punch.hand],
			vr_punch.touch[vr_punch.hand].kind == VR_TOUCH_FOE);
	}
}

#endif
