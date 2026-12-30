/*
VR_SWORD.C

The energy sword in a headset's player's hand (vr.energy_sword; energy_sword.c
makes it a weapon, port/linux/src/vr_blade.c tells a stroke from a touch).

It is held as an Elite holds it: the fist on the bar, the blades ahead of the
knuckles; the game's own model, at the headset's rate, one to one with the
hand. Drawn or taken, the blade comes out of the handle, and it is out as long
as the hand has it.

It cuts where it passes. Each frame the two edges of the blade are laid from
where they were to where they are, in steps no further apart than a body is
thick, and what they go through is cut there: a living thing by the tag's own
blow (what an Elite's sword does to a player), as much of it as the stroke was
fast, once a pass, from where the player stands, on the stroke's way; a pane of
glass; a door that a blow opens; a vehicle is shoved. In what is solid it burns
a line and throws sparks. A friend is hurt as by any other weapon's melee, a
third of the sword's; and not at all where running arms bring it through them.

This machine deals the damage as it deals its player's melee: a client's is
told to the host as a melee blow is (network_damage.c), which checks it, so a
client deals whole blows alone, as the host would take each for one, and none
to a friend.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "halo_vr.h"
#include "energy_sword.h"
#include "vr_blade.h"
#include "vr_input.h"
#include "vr_math.h"
#include "vr_sword.h"
#include "vr_wind_sound.h"
#include "effects/decals.h"
#include "effects/effects.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "networking/network_game_globals.h"
#include "objects/damage.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "physics/breakable_surfaces.h"
#include "physics/collision_usage.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "tag_files/tag_groups.h"
#include "units/bipeds.h"
#include "units/units.h"
#include "units/vehicles.h"
#include "devices/device_machines.h"
#include "render/render.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	/* collision_result's flags (as units.c has them) */
	_collision_result_breakable_surface_bit = 3
};

#define VR_SWORD_METRE (1.0f / 3.048f)
/* the middle of the bar along the handle from its node (metres) */
#define VR_SWORD_BAR 0.016f
/* the edges of the blade, each from near the fist to the point (metres ahead,
and to the thumb's side), as the model has them */
static float const vr_sword_edges[2][2][2] =
{
	{ { 0.12f, 0.15f }, { 1.06f, 0.03f } },
	{ { 0.12f, -0.12f }, { 1.06f, 0.01f } }
};
/* the steps from a frame to the next: the point goes no further in one than
this (metres), nor are there more; past this it is no movement of an arm's */
#define VR_SWORD_STEP 0.12f
#define VR_SWORD_STEPS 10
#define VR_SWORD_LEAP 2.5f
/* what one edge goes through at once, and how far past each it looks on */
#define VR_SWORD_THROUGH 4
#define VR_SWORD_PAST (0.06f * VR_SWORD_METRE)
/* the cuts that wait for the tick */
#define VR_SWORD_CUTS 16
/* a whole blow's push of a vehicle, of the game's melee's (0.035 of the
vehicle's acceleration scale), and of a body it kills or cuts (world units a
tick: 2.5 m/s) */
#define VR_SWORD_SHOVE 0.035f
#define VR_SWORD_SENDS (2.5f * VR_SWORD_METRE / 30.0f)
/* of the sword's blow, what a friend has: a melee's 40 to 60 of its 151 */
#define VR_SWORD_FRIEND 0.33f
/* the marks in what is solid: this far apart (metres), sparks no closer in
time than this (seconds), and the mark's size */
#define VR_SWORD_MARK 0.045f
#define VR_SWORD_SPARKS 0.07f
#define VR_SWORD_BURN 0.3f
/* what is felt: the blade at rest, and at a stroke's speed; at rest it fades
away after this long (seconds), and in as much more */
#define VR_SWORD_HUM 0.05f
#define VR_SWORD_SWUNG 0.30f
#define VR_SWORD_RESTS 2.5f
/* a stroke's speed at the blade's middle (metres a second) */
#define VR_SWORD_FAST 8.0f
/* what is heard: a second of each loop, at this rate */
#define VR_SWORD_RATE 24000
#define VR_SWORD_LOOP 24000
#define VR_SWORD_LOUD_HUM 0.16f
#define VR_SWORD_LOUD_HISS 0.5f

/* ---------- structures */

struct vr_sword_cut
{
	long object_index;
	/* a pane's (its object NONE) */
	boolean glass;
	byte breakable_surface_index;
	long surface_index;
	short material_type;
	real share;
	real_point3d point;
	real_vector3d way;
	int hand;
	long weapon_index;
};

struct vr_sword
{
	long weapon_index;
	struct vr_blade blade;
	/* its nodes as drawn this frame */
	short node_count;
	real_matrix4x3 nodes[4];
	/* where its handle was as it last cut (the world's) */
	boolean was_valid;
	real_matrix4x3 was;
	/* what each edge burnt last */
	real_point3d marked[2];
	real sparks;
	boolean whistled;
};

/* ---------- globals */

static struct
{
	struct vr_sword hands[VR_HAND_COUNT];
	struct vr_sword_cut cuts[VR_SWORD_CUTS];
	short cut_count;
	void *hum, *hiss;
	boolean sounds_made;
	real out;
} vr_swords;

/* ---------- private code */

static void vr_sword_sound(
	char const *name,
	real_point3d const *place,
	real loud)
{
	long index = tag_loaded('snd!', name);
	struct sound_location location;

	if (index == NONE)
		return;
	csmemset(&location, 0, sizeof(location));
	location.position = *place;
	location.forward.k = 1.0f;
	scenario_location_from_point(&location.game_location, &location.position);
	unattached_impulse_sound_new(index, &location, loud);
}

/* the blade's own sounds, made here: a hum (a low note, its fifth and what
beats between them, a crackle on it) and a hiss (noise with neither its lowest
nor its highest); each a second that goes round with no seam */
static void vr_sword_sounds_new(
	void)
{
	static short samples[VR_SWORD_LOOP * 2];
	float low = 0.0f, band = 0.0f, turn = 6.2831853f / VR_SWORD_LOOP;
	unsigned long seed = 48271;
	int sound, index;

	if (vr_swords.sounds_made)
		return;
	vr_swords.sounds_made = TRUE;
	for (sound = 0; sound < 2; sound++)
	{
		/* (twice round, the second kept: the filters come round to where they
		started) */
		for (index = 0; index < VR_SWORD_LOOP * 2; index++)
		{
			int at = index % VR_SWORD_LOOP;
			float value, t = (float)at * turn;

			if (!at)
				seed = 48271 + sound;
			seed = seed * 1103515245UL + 12345UL;
			value = (float)((seed >> 16) & 0x7fff) / 16384.0f - 1.0f;
			if (!sound)
			{
				low += (value - low) * 0.06f;
				value = 0.42f * sinf(96.0f * t) + 0.26f * sinf(144.0f * t) + 0.20f * sinf(193.0f * t) +
					0.10f * sinf(386.0f * t) * (1.0f + sinf(7.0f * t)) + 0.5f * low * (1.0f + 0.5f * sinf(11.0f * t));
				value *= 0.62f + 0.10f * sinf(3.0f * t);
			}
			else
			{
				low += (value - low) * 0.42f;
				band += (low - band) * 0.09f;
				value = 0.9f * (low - band);
			}
			value = value > 1.0f ? 1.0f : value < -1.0f ? -1.0f : value;
			samples[at * 2] = samples[at * 2 + 1] = (short)(value * 30000.0f);
		}
		*(sound ? &vr_swords.hiss : &vr_swords.hum) = vr_wind_sound_new(samples, VR_SWORD_LOOP, VR_SWORD_RATE);
	}
}

/* both hands' swords as one sound: the hum rises with the blade as it comes
out and with its speed, the hiss is its speed's */
static void vr_sword_heard(
	boolean quiet)
{
	real out = 0.0f, fast = 0.0f;
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_sword const *sword = &vr_swords.hands[hand];

		if (sword->weapon_index == NONE || quiet)
			continue;
		out = MAX(out, energy_sword_blade(sword->weapon_index));
		fast = MAX(fast, PIN(sword->blade.heard / VR_SWORD_FAST, 0.0f, 1.5f));
	}
	if (out > 0.0f)
		vr_sword_sounds_new();
	vr_swords.out = out;
	if (vr_swords.hum)
	{
		vr_wind_sound_set(vr_swords.hum, out > 0.0f, VR_SWORD_LOUD_HUM * out * (1.0f + 1.2f * fast),
			0.55f + 0.45f * out + 0.35f * fast);
	}
	if (vr_swords.hiss)
	{
		/* (and as it comes out) */
		real hiss = MAX(fast * fast, 4.0f * out * (1.0f - out) * 0.35f);

		vr_wind_sound_set(vr_swords.hiss, out > 0.0f && hiss > 0.003f, VR_SWORD_LOUD_HISS * MIN(hiss, 1.0f),
			0.7f + 0.5f * MIN(fast, 1.0f));
	}
}

/* the place on an edge of the sword whose handle is there */
static void vr_sword_on_edge(
	real_matrix4x3 const *handle,
	short edge,
	short end,
	real_point3d *place)
{
	point_from_line3d(&handle->position, &handle->forward, vr_sword_edges[edge][end][0] * VR_SWORD_METRE, place);
	point_from_line3d(place, &handle->up, vr_sword_edges[edge][end][1] * VR_SWORD_METRE, place);
}

/* between two handles: near enough straight, for a step of a frame */
static void vr_sword_between(
	real_matrix4x3 const *from,
	real_matrix4x3 const *to,
	real t,
	real_matrix4x3 *between)
{
	int axis;

	*between = *to;
	for (axis = 0; axis < 3; axis++)
	{
		between->position.n[axis] = from->position.n[axis] + (to->position.n[axis] - from->position.n[axis]) * t;
		between->forward.n[axis] = from->forward.n[axis] + (to->forward.n[axis] - from->forward.n[axis]) * t;
		between->up.n[axis] = from->up.n[axis] + (to->up.n[axis] - from->up.n[axis]) * t;
	}
	normalize3d(&between->forward);
	normalize3d(&between->up);
}

static boolean vr_sword_friend(
	long unit_index,
	struct object_datum const *object)
{
	return !game_team_is_enemy(object_get(unit_index)->object.owner_team_index, object->object.owner_team_index);
}

static struct vr_sword_cut *vr_sword_cut_new(
	int hand,
	struct collision_result const *collision,
	real share,
	real_vector3d const *way)
{
	struct vr_sword_cut *cut;

	if (vr_swords.cut_count >= VR_SWORD_CUTS)
		return NULL;
	cut = &vr_swords.cuts[vr_swords.cut_count++];
	csmemset(cut, 0, sizeof(*cut));
	cut->object_index = NONE;
	cut->material_type = collision->material_type;
	cut->share = share;
	cut->point = collision->point;
	cut->way = *way;
	cut->hand = hand;
	cut->weapon_index = vr_swords.hands[hand].weapon_index;
	return cut;
}

/* a burnt line and its sparks where the blade is in something solid */
static void vr_sword_burns(
	struct vr_sword *sword,
	int hand,
	short edge,
	struct collision_result const *collision)
{
	static char const *marker = "";
	long decal = tag_loaded('deca', "effects\\decals\\bullet holes\\plasma blue burn");
	long sparks = tag_loaded('effe', "weapons\\plasma rifle\\effects\\charged bolt sparks");
	real_vector3d against, out = collision->plane.n;

	if (distance3d(&collision->point, &sword->marked[edge]) < VR_SWORD_MARK * VR_SWORD_METRE)
		return;
	sword->marked[edge] = collision->point;
	scale_vector3d(&out, -1.0f, &against);
	if (decal != NONE)
		decal_new_from_collision(decal, collision, &against, VR_SWORD_BURN, FALSE, NONE, NULL);
	if (sword->sparks > 0.0f)
		return;
	sword->sparks = VR_SWORD_SPARKS;
	vr_haptic(hand, 0.35f, 0.04f);
	if (sparks != NONE)
	{
		effect_new_unattached_from_markers(sparks, NONE, NULL, 1, &marker, &collision->point, &out, 0.5f, 0.5f, NULL,
			NULL, FALSE);
	}
	vr_sword_sound("sound\\sfx\\weapons\\plasma rifle\\sparks_plasma", &collision->point, 0.6f);
}

/* what an edge goes through, there */
static void vr_sword_edge_cuts(
	struct vr_sword_view const *view,
	struct vr_sword *sword,
	int hand,
	short edge,
	real_matrix4x3 const *handle,
	boolean last)
{
	real_point3d from, to, at;
	real_vector3d ray;
	long unit_index = view->unit_index;
	short through;

	vr_sword_on_edge(handle, edge, 0, &from);
	vr_sword_on_edge(handle, edge, 1, &to);
	at = from;
	for (through = 0; through < VR_SWORD_THROUGH; through++)
	{
		struct collision_result collision;
		struct vr_sword_cut *cut;
		struct object_datum *object;
		long object_index;
		real reach, share;
		float local[3];
		real_vector3d way;

		vector_from_points3d(&at, &to, &ray);
		if (dot_product3d(&ray, &handle->forward) <= 0.0f || !collision_test_vector((_collision_test_for_projectiles_flags |
			_collision_test_objects_all_types_flags) & ~FLAG(_collision_test_objects_weapons_bit), &at, &ray, unit_index,
			&collision))
		{
			return;
		}
		reach = distance3d(&handle->position, &collision.point) / VR_SWORD_METRE;
		share = vr_blade_cut(&sword->blade, reach);
		vr_blade_velocity(&sword->blade, reach, local);
		vr_local_to_world(local, view->heading, way.n);
		if (!(normalize3d(&way) > 0.0f))
			way = handle->forward;
		if (collision.type == _collision_result_structure)
		{
			if (TEST_FLAG(collision.flags, _collision_result_breakable_surface_bit))
			{
				if (vr_blade_wounds(&sword->blade, -2 - collision.breakable_surface_index, share, TRUE) > 0.0f &&
					(cut = vr_sword_cut_new(hand, &collision, 1.0f, &way)) != NULL)
				{
					cut->glass = TRUE;
					cut->breakable_surface_index = collision.breakable_surface_index;
					cut->surface_index = collision.surface_index;
				}
			}
			else if (last)
				vr_sword_burns(sword, hand, edge, &collision);
			return;
		}
		if (collision.type != _collision_result_object)
			return;
		object_index = collision.object_index;
		object = object_get(object_index);
		/* (what is carried or ridden is who carries it, as the game's melee
		has it) */
		if (object->object.parent_object_index != NONE)
		{
			object_index = object->object.parent_object_index;
			object = object_get(object_index);
		}
		if (object_index != unit_index)
		{
			boolean living = object->object.type == _object_type_biped;

			if (living && (view->running || network_game_distributed_client()) && vr_sword_friend(unit_index, object))
				share = 0.0f;
			share = vr_blade_wounds(&sword->blade, object_index, share, !living || network_game_distributed_client());
			if (share > 0.0f && (cut = vr_sword_cut_new(hand, &collision, share, &way)) != NULL)
				cut->object_index = object_index;
			if (!living && last)
				vr_sword_burns(sword, hand, edge, &collision);
		}
		/* (and on, through it) */
		point_from_line3d(&collision.point, &handle->forward, VR_SWORD_PAST, &at);
	}
}

/* all that the blade went through from the last frame's place to this one's */
static void vr_sword_sweeps(
	struct vr_sword_view const *view,
	struct vr_sword *sword,
	int hand,
	real_matrix4x3 const *handle)
{
	real_point3d was, is;
	real far = 0.0f;
	short steps, step, edge;

	if (sword->was_valid)
	{
		vr_sword_on_edge(&sword->was, 0, 1, &was);
		vr_sword_on_edge(handle, 0, 1, &is);
		far = MAX(distance3d(&was, &is), distance3d(&sword->was.position, &handle->position)) / VR_SWORD_METRE;
		if (far > VR_SWORD_LEAP)
			sword->was_valid = FALSE;
	}
	steps = sword->was_valid ? (short)PIN(1 + (int)(far / VR_SWORD_STEP), 1, VR_SWORD_STEPS) : 1;
	for (step = 1; step <= steps; step++)
	{
		real_matrix4x3 at = *handle;

		if (step < steps)
			vr_sword_between(&sword->was, handle, (real)step / (real)steps, &at);
		for (edge = 0; edge < 2; edge++)
			vr_sword_edge_cuts(view, sword, hand, edge, &at, step == steps);
	}
	sword->was = *handle;
	sword->was_valid = TRUE;
}

/* a cut dealt as the game deals its melee (unit_cause_player_melee_damage) */
static void vr_sword_deals(
	long unit_index,
	struct vr_sword_cut const *cut)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct weapon_datum *weapon = weapon_try_and_get(cut->weapon_index);
	struct object_datum *object = cut->object_index == NONE ? NULL : object_try_and_get(cut->object_index);
	struct object_marker head;
	struct damage_data damage;
	long damage_index;

	if (!weapon || (!object && !cut->glass) || object_get_marker_by_name(unit_index, "head", &head, 1) <= 0)
		return;
	damage_index = weapon_definition_get(weapon->definition_index)->weapon.melee_attack_damage.index;
	damage_data_new(&damage, damage_index);
	damage.multiplier = cut->share;
	SET_FLAG(damage.flags, _damage_area_of_effect_bit, TRUE);
	damage.location = unit->object.location;
	damage.owner_object_index = unit_index;
	damage.owner_team_index = unit->object.owner_team_index;
	damage.owner_player_index = unit->unit.player_index;
	damage.origin = head.matrix.position;
	damage.epicenter = unit->object.bounding_sphere_center;
	damage.direction = cut->way;
	damage.material_type = cut->material_type;
	if (cut->glass)
	{
		breakable_surface_damage(cut->breakable_surface_index, &damage, cut->surface_index);
		return;
	}
	switch (object->object.type)
	{
	case _object_type_biped:
	{
		boolean dead = TEST_FLAG(object->object.damage_flags, _object_dead_bit);

		if (vr_sword_friend(unit_index, object))
			damage.multiplier *= VR_SWORD_FRIEND;

		object_cause_damage(&damage, cut->object_index, NONE, NONE, NONE, NULL);
		vr_haptic(cut->hand, 0.4f + 0.6f * cut->share, 0.04f + 0.08f * cut->share);
		vr_sword_sound("sound\\sfx\\weapons\\plasma rifle\\plasmahit", &cut->point, 0.4f + 0.6f * cut->share);
		object = object_try_and_get(cut->object_index);
		if (object && cut->share >= 1.0f && !network_game_distributed_client() && object->object.parent_object_index == NONE &&
			((struct unit_datum *)object)->unit.player_index == NONE)
		{
			/* (it goes the way of the stroke; biped_accelerate gives the
			living half) */
			real_vector3d sent;

			scale_vector3d(&cut->way, VR_SWORD_SENDS * object_definition_get(object->definition_index)->
				object.acceleration_scale, &sent);
			biped_accelerate(cut->object_index, &sent);
		}
		platform_log("vr: the %s hand's sword cuts %08lx, %.2f of a blow%s", cut->hand == VR_HAND_LEFT ? "left" : "right",
			cut->object_index, (double)cut->share,
			!dead && object && TEST_FLAG(object->object.damage_flags, _object_dead_bit) ? ": dead" : "");
		break;
	}
	case _object_type_vehicle:
	{
		real_vector3d shove;

		scale_vector3d(&cut->way, VR_SWORD_SHOVE * object_definition_get(object->definition_index)->
			object.acceleration_scale, &shove);
		vehicle_accelerate(cut->object_index, &shove);
		vr_haptic(cut->hand, 0.8f, 0.06f);
		break;
	}
	case _object_type_machine:
		machine_try_to_open_with_damage(cut->object_index);
		break;
	}
}

/* a hand's sword: its place, its blade */
static void vr_sword_hand_frame(
	struct vr_sword_view const *view,
	int hand)
{
	struct vr_sword_hand const *is = &view->hands[hand];
	struct vr_sword *sword = &vr_swords.hands[hand];
	struct object_datum *object;
	real_matrix4x3 handle, inverse, moved, *nodes;
	long weapon_index = view->unit_index != NONE && is->valid ? is->weapon_index : NONE;
	short index;

	sword->node_count = 0;
	if (sword->weapon_index != weapon_index)
	{
		if (weapon_index != NONE)
		{
			/* (the blade springs out: a kick, and the plasma's own sound) */
			vr_haptic(hand, 0.7f, 0.12f);
			vr_sword_sound("sound\\sfx\\weapons\\plasma rifle\\startcharge", &is->grip, 0.7f);
			platform_log("vr: the %s hand has the energy sword %08lx", hand == VR_HAND_LEFT ? "left" : "right", weapon_index);
		}
		vr_blade_reset(&sword->blade);
		sword->was_valid = FALSE;
		sword->weapon_index = weapon_index;
	}
	if (weapon_index == NONE)
		return;
	vr_blade_move(&sword->blade, is->place, is->way, view->seconds);
	sword->sparks = MAX(sword->sparks - view->seconds, 0.0f);
	handle.scale = 1.0f;
	handle.forward = is->along;
	handle.up = is->up;
	cross_product3d(&handle.up, &handle.forward, &handle.left);
	point_from_line3d(&is->grip, &handle.up, -VR_SWORD_BAR * VR_SWORD_METRE, &handle.position);

	/* the model's nodes moved as its handle's */
	object = object_get(weapon_index);
	nodes = (real_matrix4x3 *)object_header_block_get(weapon_index, &object->object.node_matrices);
	sword->node_count = (short)(object->object.node_matrices.size / (long)sizeof(real_matrix4x3));
	if (sword->node_count < 1 || sword->node_count > NUMBEROF(sword->nodes))
	{
		sword->node_count = 0;
		return;
	}
	matrix4x3_inverse(&nodes[0], &inverse);
	matrix4x3_multiply(&handle, &inverse, &moved);
	for (index = 0; index < sword->node_count; index++)
		matrix4x3_multiply(&moved, &nodes[index], &sword->nodes[index]);

	/* (a stroke, once in each) */
	if (sword->blade.heard > VR_SWORD_FAST && !sword->whistled)
	{
		sword->whistled = TRUE;
		vr_sword_sound("sound\\sfx\\impulse\\animations\\elite\\stand_sword_melee_oh", &is->grip, 0.7f);
	}
	else if (sword->blade.heard < 0.4f * VR_SWORD_FAST)
		sword->whistled = FALSE;
	if (energy_sword_blade(weapon_index) < 1.0f)
		sword->was_valid = FALSE;
	else
		vr_sword_sweeps(view, sword, hand, &handle);
}

/* ---------- code */

void vr_sword_reset(
	void)
{
	void *hum = vr_swords.hum, *hiss = vr_swords.hiss;
	boolean made = vr_swords.sounds_made;
	int hand;

	csmemset(&vr_swords, 0, sizeof(vr_swords));
	vr_swords.hum = hum;
	vr_swords.hiss = hiss;
	vr_swords.sounds_made = made;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
		vr_swords.hands[hand].weapon_index = NONE;
	vr_sword_heard(TRUE);
}

void vr_sword_frame(
	struct vr_sword_view const *view)
{
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
		vr_sword_hand_frame(view, hand);
	vr_sword_heard(game_time_get_paused());
}

void vr_sword_tick(
	long unit_index)
{
	short count = vr_swords.cut_count, index;

	vr_swords.cut_count = 0;
	for (index = 0; index < count; index++)
		vr_sword_deals(unit_index, &vr_swords.cuts[index]);
}

boolean vr_sword_held(
	int hand)
{
	return vr_swords.hands[hand].weapon_index != NONE;
}

real_matrix4x3 *vr_sword_node_matrices(
	long object_index,
	real_matrix4x3 *nodes)
{
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (vr_swords.hands[hand].weapon_index == object_index && vr_swords.hands[hand].node_count)
			return vr_swords.hands[hand].nodes;
	}
	return nodes;
}

real vr_sword_felt(
	long weapon_index)
{
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_sword const *sword = &vr_swords.hands[hand];

		if (weapon_index != NONE && sword->weapon_index == weapon_index)
		{
			real fast = PIN(sword->blade.heard / VR_SWORD_FAST, 0.0f, 1.0f);
			real rests = PIN(2.0f - sword->blade.still / VR_SWORD_RESTS, 0.0f, 1.0f);

			return energy_sword_blade(weapon_index) * (VR_SWORD_HUM * rests + VR_SWORD_SWUNG * fast * fast);
		}
	}
	return 0.0f;
}

long vr_render_sword_weapon(
	int hand)
{
	return vr_swords.hands[hand].node_count && weapon_try_and_get(vr_swords.hands[hand].weapon_index) ?
		vr_swords.hands[hand].weapon_index : NONE;
}

/* its model for the hand (render): the handle is always the hand's; the blade
goes in front of the world as the hand does, till it is in something or behind
it, and is then drawn in the world, which hides what is inside */
long vr_render_sword(
	short index,
	real_matrix4x3 *matrices,
	int *before)
{
	int hand = index / 2;
	boolean blade = (index & 1) != 0;
	struct vr_sword *sword = &vr_swords.hands[hand];
	real_matrix4x3 const *nodes;
	struct collision_result collision;
	real_vector3d ray;
	real_point3d point;
	short node;

	if (sword->weapon_index == NONE || !sword->node_count || !weapon_try_and_get(sword->weapon_index))
		return NONE;
	nodes = object_get_node_matrices(sword->weapon_index);
	csmemcpy(matrices, nodes, sword->node_count * sizeof(*matrices));
	for (node = 0; node < sword->node_count; node++)
	{
		if ((node > 0) != blade)
			matrices[node].scale = 0.0f;
	}
	*before = TRUE;
	if (blade)
	{
		point_from_line3d(&nodes[0].position, &nodes[0].forward, vr_sword_edges[0][1][0] * VR_SWORD_METRE *
			energy_sword_blade(sword->weapon_index), &point);
		vector_from_points3d(&nodes[0].position, &point, &ray);
		*before = !collision_test_vector(_collision_test_for_projectiles_flags | _collision_test_objects_all_types_flags,
			&nodes[0].position, &ray, object_get_ultimate_parent(sword->weapon_index), &collision);
		if (*before)
		{
			vector_from_points3d(&render.camera.position, &point, &ray);
			*before = !collision_test_vector(_collision_test_for_projectiles_flags | _collision_test_objects_all_types_flags,
				&render.camera.position, &ray, object_get_ultimate_parent(sword->weapon_index), &collision);
		}
	}
	return object_definition_get(object_get(sword->weapon_index)->definition_index)->object.model.index;
}

#endif
