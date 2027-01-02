/*
VR_FLUNG.C

The bodies that a headset's player's blows send through the air: a closed
fist's go where the arm sent them, as those that a blast throws, by the weight
their tag gives them; a blade's whole blow gives a push.

A hook's rope draws whoever weighs less. The tag's number is how far a blast
moves a body (the Chief 0.7, a marine or a jackal 1, a grunt 0.9, an elite 0.6,
a hunter 0.5), and the weights are too near each other for a rope to tell: by
them alone a grunt would come little more than half the way. So they are spread:
who is lighter than the Chief comes all of it, a hunter none, an elite half.

A body in the air of a fist is a blow itself: it bowls over the foes it runs
into, who go with some of its speed, and it takes a wall as hard as it meets
it. Whoever sent it has no more to do with that, but for whose blow it is: they
may be in a seat by then, or dead, or gone.

In every build, one with no headset too: such a host does this for its guests
(network_vr_blow.c).
*/

#include "cseries.h"
#include "vr_fist.h"
#include "vr_flung.h"
#include "network_vr_blow.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/players.h"
#include "objects/damage.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "physics/collision_usage.h"
#include "units/biped_definitions.h"
#include "units/bipeds.h"
#include "units/units.h"

void platform_log(char const *format, ...);

/* ---------- constants */

/* world units a tick, of metres a second */
#define VR_FLUNG_TICK (1.0f / (3.048f * 30.0f))
/* a friend who lives takes no more than this of a throw */
#define VR_FLUNG_FRIEND 0.35f
/* a body runs into who is this near (world units: the two's own), at this
speed or more (metres a second), and gives them so much of it */
#define VR_FLUNG_NEAR 0.5f
#define VR_FLUNG_BOWLS 4.0f
#define VR_FLUNG_PASSES 0.6f
#define VR_FLUNG_KEEPS 0.65f
#define VR_FLUNG_BOWLED 9.0f
/* a wall takes this much of its speed in a tick, or it is none (metres a
second), and that is a blow for so much */
#define VR_FLUNG_CRASH 6.0f
#define VR_FLUNG_CRASHED 6.0f
/* it is in the air no longer than this (ticks), nor once this slow (metres a
second) after so many */
#define VR_FLUNG_LONGEST 90
#define VR_FLUNG_SLOW 1.5f
#define VR_FLUNG_LEAVES 5

/* this heavy a body comes no part of the way, and this light all of it */
#define VR_FLUNG_STAYS 0.5f
#define VR_FLUNG_COMES 0.7f
/* the rope's own speed, shared by the two; and no body is drawn faster (metres
a second), nor changes its speed by more in a tick */
#define VR_FLUNG_ROPE 22.0f
#define VR_FLUNG_DRAWN 16.0f
#define VR_FLUNG_DRAW 4.0f
/* it comes this near (world units: 1.5 m, the two bodies' own), so much of the
way left in a tick at the most, and is there this near to that */
#define VR_FLUNG_ARM 0.49f
#define VR_FLUNG_EASES 0.5f
#define VR_FLUNG_THERE 0.06f

/* ---------- structures */

struct vr_flung_body
{
	/* (NONE: none) */
	long object_index;
	/* whose blow sent it, and its damage */
	long unit_index;
	long player_index;
	short team_index;
	long damage_index;
	/* its velocity as last seen (world units a tick), and for how long */
	real_vector3d velocity;
	short ticks;
};

/* ---------- globals */

static struct
{
	struct vr_flung_body bodies[VR_FLUNG_BODIES];
	/* the game's clock at the last tick: earlier than that, back at a saved
	game */
	long time;
} vr_flung;

/* ---------- private code */

static real vr_flung_speed(
	real_vector3d const *velocity)
{
	return magnitude3d(velocity) / VR_FLUNG_TICK;
}

/* a blow with no hand in it, on the way the body goes */
static void vr_flung_hurts(
	struct vr_flung_body const *body,
	long object_index,
	real blow)
{
	struct object_datum *object = object_get(object_index);
	struct damage_data damage;

	if (body->damage_index == NONE || !(blow > 0.0f))
		return;
	damage_data_new(&damage, body->damage_index);
	damage.multiplier = blow;
	SET_FLAG(damage.flags, _damage_area_of_effect_bit, TRUE);
	damage.location = object->object.location;
	damage.owner_object_index = unit_try_and_get(body->unit_index) ? body->unit_index : NONE;
	damage.owner_team_index = body->team_index;
	damage.owner_player_index = body->player_index != NONE && player_try_and_get(body->player_index) ?
		body->player_index : NONE;
	damage.origin = damage.epicenter = object->object.bounding_sphere_center;
	damage.direction = body->velocity;
	normalize3d(&damage.direction);
	/* (a guest's body in the air is no blow that their machine reports) */
	network_damage_vr_dealing(TRUE);
	object_cause_damage(&damage, object_index, NONE, NONE, NONE, NULL);
	network_damage_vr_dealing(FALSE);
}

/* the object gets this velocity (world units a tick), and is watched, as of
that blow */
static void vr_flung_goes(
	struct vr_flung_body const *blow,
	long object_index,
	real_vector3d const *velocity)
{
	struct object_datum *object = object_try_and_get(object_index);
	struct vr_flung_body sent = *blow;
	real_vector3d acceleration = *velocity;
	short index, place = NONE;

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
	/* (its own place first: one watched twice is hurt twice by one wall) */
	for (index = 0; index < VR_FLUNG_BODIES && place == NONE; index++)
	{
		if (vr_flung.bodies[index].object_index == object_index)
			place = index;
	}
	for (index = 0; index < VR_FLUNG_BODIES && place == NONE; index++)
	{
		if (vr_flung.bodies[index].object_index == NONE)
			place = index;
	}
	/* (else the one that has flown the longest) */
	if (place == NONE)
	{
		for (index = 1, place = 0; index < VR_FLUNG_BODIES; index++)
		{
			if (vr_flung.bodies[index].ticks > vr_flung.bodies[place].ticks)
				place = index;
		}
	}
	sent.object_index = object_index;
	sent.velocity = object->object.translational_velocity;
	sent.ticks = 0;
	vr_flung.bodies[place] = sent;
}

static boolean vr_flung_flies(
	long object_index)
{
	short index;

	for (index = 0; index < VR_FLUNG_BODIES; index++)
	{
		if (vr_flung.bodies[index].object_index == object_index)
			return TRUE;
	}
	return FALSE;
}

/* the foes that a body in the air runs into */
static void vr_flung_runs_into(
	struct vr_flung_body *body,
	real speed)
{
	struct object_datum *object = object_get(body->object_index);
	long near_indices[16];
	short count, index;
	real passed, blow = vr_flung_bowls(speed, &passed);

	if (!(blow > 0.0f))
		return;
	count = objects_in_sphere(_object_mask_biped, _object_mask_biped, &object->object.location,
		&object->object.bounding_sphere_center, VR_FLUNG_NEAR, near_indices, NUMBEROF(near_indices));
	for (index = 0; index < count; index++)
	{
		struct object_datum *other = object_get(near_indices[index]);
		real_vector3d way, sent;
		real weight;

		if (near_indices[index] == body->object_index || near_indices[index] == body->unit_index ||
			TEST_FLAG(other->object.damage_flags, _object_dead_bit) || vr_flung_flies(near_indices[index]) ||
			((struct unit_datum *)other)->unit.player_index != NONE ||
			!game_team_is_enemy(body->team_index, other->object.owner_team_index))
		{
			continue;
		}
		/* (not one it leaves behind) */
		vector_from_points3d(&object->object.bounding_sphere_center, &other->object.bounding_sphere_center, &way);
		if (dot_product3d(&way, &body->velocity) <= 0.0f)
			continue;
		weight = object_definition_get(other->definition_index)->object.acceleration_scale;
		scale_vector3d(&body->velocity, passed * weight, &sent);
		sent.k += 1.5f * weight * VR_FLUNG_TICK;
		vr_flung_hurts(body, near_indices[index], blow);
		scale_vector3d(&object->object.translational_velocity, VR_FLUNG_KEEPS, &object->object.translational_velocity);
		body->velocity = object->object.translational_velocity;
		platform_log("vr: a thrown body bowls over %08lx at %.1f m/s", near_indices[index], (double)speed);
		/* (last: it may take this body's place) */
		vr_flung_goes(body, near_indices[index], &sent);
		return;
	}
}

/* ---------- code */

real vr_flung_bowls(
	real speed,
	real *passed)
{
	*passed = 0.0f;
	if (speed < VR_FLUNG_BOWLS)
		return 0.0f;
	*passed = VR_FLUNG_PASSES;
	return speed / VR_FLUNG_BOWLED;
}

real vr_flung_crashes(
	real before,
	real after)
{
	return before - after < VR_FLUNG_CRASH ? 0.0f : (before - after) / VR_FLUNG_CRASHED;
}

real vr_flung_share_of(
	real weight)
{
	return PIN((weight - VR_FLUNG_STAYS) / (VR_FLUNG_COMES - VR_FLUNG_STAYS), 0.0f, 1.0f);
}

real vr_flung_share(
	long object_index)
{
	struct object_datum *object = object_try_and_get(object_index);

	if (!object || object->object.type != _object_type_biped || object->object.parent_object_index != NONE ||
		((struct unit_datum *)object)->unit.player_index != NONE ||
		TEST_FLAG(biped_definition_get(object->definition_index)->unit.flags, _unit_is_special_bit))
	{
		return 0.0f;
	}
	return vr_flung_share_of(object_definition_get(object->definition_index)->object.acceleration_scale);
}

real vr_flung_comes_at(
	real share)
{
	return MIN(VR_FLUNG_ROPE * share, VR_FLUNG_DRAWN);
}

boolean vr_flung_draws(
	long object_index,
	real_point3d const *chest,
	real share)
{
	struct biped_datum *biped;
	real_vector3d way, change;
	real left, speed;

	/* (it got into a seat, or is gone) */
	if (!(vr_flung_share(object_index) > 0.0f))
		return TRUE;
	biped = biped_get(object_index);
	vector_from_points3d(&biped->object.bounding_sphere_center, chest, &way);
	left = normalize3d(&way) - VR_FLUNG_ARM;
	speed = MIN(vr_flung_comes_at(share) * VR_FLUNG_TICK, MAX(left, 0.0f) * VR_FLUNG_EASES);
	change.i = way.i * speed - biped->object.translational_velocity.i;
	change.j = way.j * speed - biped->object.translational_velocity.j;
	change.k = way.k * speed - biped->object.translational_velocity.k;
	speed = magnitude3d(&change);
	/* (it starts so, and stops as it must) */
	if (speed > VR_FLUNG_DRAW * VR_FLUNG_TICK && dot_product3d(&change, &way) > 0.0f)
		scale_vector3d(&change, VR_FLUNG_DRAW * VR_FLUNG_TICK / speed, &change);
	/* (off the ground as by a blast, which turns it to where it goes; from then
	on it is not turned about) */
	if (!TEST_FLAG(biped->biped.flags, _biped_airborne_bit) && dot_product3d(&change, &way) > 0.0f)
	{
		/* (biped_accelerate gives the living half) */
		if (!TEST_FLAG(biped->object.damage_flags, _object_dead_bit))
			scale_vector3d(&change, 2.0f, &change);
		biped_accelerate(object_index, &change);
	}
	else
	{
		biped->object.translational_velocity.i += change.i;
		biped->object.translational_velocity.j += change.j;
		biped->object.translational_velocity.k += change.k;
		SET_FLAG(biped->object.flags, _object_at_rest_bit, FALSE);
		SET_FLAG(biped->biped.flags, _biped_airborne_bit, TRUE);
	}
	return left < VR_FLUNG_THERE;
}

void vr_flung_reset(
	void)
{
	short index;

	csmemset(&vr_flung, 0, sizeof(vr_flung));
	for (index = 0; index < VR_FLUNG_BODIES; index++)
		vr_flung.bodies[index].object_index = NONE;
}

void vr_flung_tick(
	void)
{
	long time = game_time_get();
	short index;

	/* (what flew then stands in a saved game: no wall stopped it) */
	if (time < vr_flung.time)
		vr_flung_reset();
	vr_flung.time = time;
	for (index = 0; index < VR_FLUNG_BODIES; index++)
	{
		struct vr_flung_body *body = &vr_flung.bodies[index];
		struct object_datum *object = body->object_index == NONE ? NULL : object_try_and_get(body->object_index);
		real before, now, blow;

		if (!object || object->object.parent_object_index != NONE || ++body->ticks > VR_FLUNG_LONGEST)
		{
			body->object_index = NONE;
			continue;
		}
		before = vr_flung_speed(&body->velocity);
		now = vr_flung_speed(&object->object.translational_velocity);
		blow = vr_flung_crashes(before, now);
		if (blow > 0.0f && !TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		{
			platform_log("vr: a thrown body crashes, %.1f to %.1f m/s", (double)before, (double)now);
			vr_flung_hurts(body, body->object_index, blow);
		}
		body->velocity = object->object.translational_velocity;
		if (now < VR_FLUNG_SLOW && body->ticks > VR_FLUNG_LEAVES)
			body->object_index = NONE;
		else
			vr_flung_runs_into(body, now);
	}
}

void vr_flung_by_fist(
	long unit_index,
	long object_index,
	long damage_index,
	real_vector3d const *velocity,
	boolean foe)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct object_datum *object = object_try_and_get(object_index);
	struct vr_flung_body blow;
	real_vector3d sent;
	real strength = vr_fist_strength(magnitude3d(velocity));

	if (!unit || !object || object->object.type != _object_type_biped)
		return;
	if (!foe && !TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		strength *= VR_FLUNG_FRIEND;
	vr_fist_throw(velocity->n, strength, object_definition_get(object->definition_index)->object.acceleration_scale,
		sent.n);
	platform_log("vr: the fist, %.1f m/s, throws %08lx at %.1f m/s", (double)magnitude3d(velocity), object_index,
		(double)magnitude3d(&sent));
	scale_vector3d(&sent, VR_FLUNG_TICK, &sent);
	csmemset(&blow, 0, sizeof(blow));
	blow.unit_index = unit_index;
	blow.player_index = unit->unit.player_index;
	blow.team_index = unit->object.owner_team_index;
	blow.damage_index = damage_index;
	vr_flung_goes(&blow, object_index, &sent);
}

void vr_flung_by_blade(
	long object_index,
	real_vector3d const *way)
{
	struct object_datum *object = object_try_and_get(object_index);
	real_vector3d sent;

	if (!object || object->object.type != _object_type_biped || object->object.parent_object_index != NONE ||
		((struct unit_datum *)object)->unit.player_index != NONE)
	{
		return;
	}
	/* (biped_accelerate gives the living half) */
	scale_vector3d(way, VR_FLUNG_BLADE * object_definition_get(object->definition_index)->object.acceleration_scale, &sent);
	biped_accelerate(object_index, &sent);
}
