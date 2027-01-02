/*
VR_SWORD.C

The energy sword in a headset's player's hand (vr.energy_sword; energy_sword.c
makes it a weapon, port/linux/src/vr_blade.c tells a stroke from a touch).

It is held as an Elite holds it: the fist on the bar, the blades ahead of the
knuckles; the game's own model, at the headset's rate, one to one with the
hand. Drawn or taken, the blade comes out of the handle; a tap of the trigger
puts it out, and a press lights it again. Held, the trigger charges it: it
shivers, hums higher, and the hand feels it, more with a foe in reach.

It cuts where it passes. Each frame the two edges of the blade are laid from
where they were to where they are, in steps no further apart than a body is
thick, and what they go through is cut there: a living thing by the tag's own
blow (what an Elite's sword does to a player), as much of it as the stroke was
fast, once a pass, from where the player stands, on the stroke's way; a pane of
glass; a door that a blow opens; a vehicle is shoved. In what is solid it burns
a line and throws sparks. A friend is hurt as by any other weapon's melee, a
third of the sword's; and not at all where running arms bring it through them.

The hand's trigger and a stroke toward a foe out of the arm's reach are Halo 2's
lunge (vr.sword_lunge; port/linux/src/vr_lunge.c): the player is carried along
the ground to a blade's length of the foe, by the game's own movement, walls
and all, and the blow is both blades'. Out of a jump it goes through the air,
straight at the foe. With the blade charged and no foe there it goes where the
player looks, and the first it meets has the blow. Only the place moves:
nothing here turns a view or an aim.

This machine deals the damage as it deals its player's melee. By a VR server's
rules a client's cuts are its host's to deal, told of each (network_vr_blow.c);
on any other server they are told as a melee blow is (network_damage.c), which
is checked, so there a client deals whole blows alone, as the host would take
each for one. To a friend it deals none.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "halo_vr.h"
#include "energy_sword.h"
#include "network_vr_blow.h"
#include "vr_blade.h"
#include "vr_flung.h"
#include "vr_hook.h"
#include "vr_lunge.h"
#include "vr_input.h"
#include "vr_math.h"
#include "vr_sword.h"
#include "vr_wind_sound.h"
#include "effects/decals.h"
#include "effects/effects.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/game_globals.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "networking/network_game_globals.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "physics/breakable_surfaces.h"
#include "physics/collision_usage.h"
#include "physics/collisions.h"
#include "physics/physics.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "tag_files/tag_groups.h"
#include "units/biped_definitions.h"
#include "units/bipeds.h"
#include "units/units.h"
#include "units/vehicles.h"
#include "devices/device_machines.h"
#include "vehicle_riding_bipeds.h"
#include "render/render.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int config_boolean(char const *name);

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
vehicle's acceleration scale) */
#define VR_SWORD_SHOVE 0.035f
/* a cut that is no whole blow is dealt once it grew no deeper for so many ticks */
#define VR_SWORD_RIPE 2
/* of the sword's blow, what a friend has: a melee's 40 to 60 of its 151 */
#define VR_SWORD_FRIEND 0.33f
/* the marks in what is solid: this far apart (metres), sparks no closer in
time than this (seconds), and the mark's size */
#define VR_SWORD_MARK 0.045f
#define VR_SWORD_SPARKS 0.07f
#define VR_SWORD_BURN 0.3f
/* a lunge: a foe's feet no higher or lower than this (metres); the floor is
looked for this far apart on the way, and is one no deeper than this under the
feet */
#define VR_SWORD_LEVEL 1.3f
/* out of a jump, a foe is no further over the player than this (metres), and
with none the way goes up and down no steeper (sines); nor does it bring anyone
down faster than this of what the ground forgives */
#define VR_SWORD_OVER 1.5f
#define VR_SWORD_CLIMBS 0.25f
#define VR_SWORD_DIVES 0.85f
#define VR_SWORD_SOFTLY 0.9f
/* a wall met in the air leaves of its speed across no more than this (m/s):
whoever slides off it at a lunge's is thrown where they never looked */
#define VR_SWORD_GLANCES 2.5f
/* charged so far, the blade takes its player where no foe is */
#define VR_SWORD_CHARGED 0.45f
#define VR_SWORD_FLOOR_STEP 0.25f
#define VR_SWORD_FLOOR_UNDER 0.9f
/* between two bodies' sides as it stops, where those are wider than a man's */
#define VR_SWORD_ROOM 0.12f
/* a stroke this much away from the foe (a cosine) is the arm coming back */
#define VR_SWORD_AWAY (-0.4f)
/* so near where it is to stop, it is there (metres) */
#define VR_SWORD_THERE 0.7f
/* the sign that a foe is in a lunge's reach goes no sooner than this (seconds) */
#define VR_SWORD_READY 0.4f
/* what is felt: the blade at rest, and at a stroke's speed; at rest it fades
away after this long (seconds), and in as much more */
#define VR_SWORD_HUM 0.05f
#define VR_SWORD_SWUNG 0.30f
#define VR_SWORD_RESTS 2.5f
/* ... charged, and as much more with a foe in reach, so many times a second */
#define VR_SWORD_CHARGE 0.14f
#define VR_SWORD_CHARGE_READY 0.22f
#define VR_SWORD_BEATS 11.0f
/* what is seen of it: the blade's shiver (radians), so many times a second */
#define VR_SWORD_SHIVER 0.006f
#define VR_SWORD_SHIVERS 31.0f
/* a stroke's speed at the blade's middle (metres a second) */
#define VR_SWORD_FAST 8.0f
/* what is heard: a second of each loop, at this rate */
#define VR_SWORD_RATE 24000
#define VR_SWORD_LOOP 24000
#define VR_SWORD_READY_HIGHER 0.12f
#define VR_SWORD_CHARGE_HIGHER 0.30f
#define VR_SWORD_LOUD_HUM 0.16f
#define VR_SWORD_LOUD_HISS 0.5f

#define VR_SWORD_LIGHTS "sound\\sfx\\weapons\\plasma rifle\\startcharge"
/* (a Jackal's shield as it falls: a field that gives way) */
#define VR_SWORD_GOES_OUT "sound\\sfx\\weapons\\shield fx\\deplete"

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
	/* how many times over */
	short blows;
	/* the ticks since it was made deeper, and the game's clock then */
	short quiet;
	long time;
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
	struct vr_lunge_hand asks;
	struct vr_lunge_press press;
	/* its player put it out; it was lit as last seen */
	boolean dark, lit;
	/* the time of its shiver (seconds) */
	real shiver;
	/* the trigger is held and a foe is in a lunge's reach: for so long more
	(seconds; 0: no) */
	real ready;
};

/* the player's lunge */
struct vr_sword_lunge
{
	struct vr_lunge going;
	int hand;
	long weapon_index, unit_index, target_index;
	/* out of a jump, through the air */
	boolean flies;
	/* the foe (NONE: none), there as last alive, or the end; the way to it,
	level on the ground */
	real_point3d to;
	real_vector3d way;
	/* the hand as its stroke began (metres, the player's own space) */
	float place[3];
	/* its blow is dealt */
	boolean struck;
	/* what the log tells of it: where from (world units), its fastest */
	real_point3d from;
	real fastest;
};

/* ---------- globals */

static struct
{
	struct vr_sword hands[VR_HAND_COUNT];
	struct vr_sword_cut cuts[VR_SWORD_CUTS];
	short cut_count;
	void *hum, *hiss;
	boolean sounds_made;
	/* how much of a blade is heard, and the frame's time (seconds) */
	real out, seconds;
	/* the game's clock when it last went on: earlier than that, back at a
	saved game */
	long time;
	/* vr.sword_lunge, as a sword was taken */
	boolean lunges;
	struct vr_sword_lunge lunge;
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
out, with its charge and with its speed, and falls away, louder, as it goes in,
whatever hand has it by then; the hiss is its speed's */
static void vr_sword_heard(
	boolean quiet)
{
	real out = 0.0f, fast = 0.0f, charge = 0.0f, loud, high;
	boolean ready = FALSE, falls;
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_sword const *sword = &vr_swords.hands[hand];

		if (sword->weapon_index == NONE || quiet)
			continue;
		out = MAX(out, energy_sword_blade(sword->weapon_index));
		fast = MAX(fast, PIN(sword->blade.heard / VR_SWORD_FAST, 0.0f, 1.5f));
		charge = MAX(charge, sword->press.charge);
		ready = ready || sword->ready > 0.0f || (vr_swords.lunge.going.on && vr_swords.lunge.hand == hand);
	}
	if (!quiet)
		out = MAX(out, vr_swords.out - vr_swords.seconds / ENERGY_SWORD_IN);
	falls = out < vr_swords.out;
	if (out > 0.0f)
		vr_sword_sounds_new();
	vr_swords.out = out;
	loud = falls ? 0.5f + 1.8f * out : out * (1.0f + 1.2f * fast + 0.8f * charge);
	high = falls ? 0.30f + 1.1f * out : 0.55f + 0.45f * out + 0.35f * fast + VR_SWORD_CHARGE_HIGHER * charge +
		(ready ? VR_SWORD_READY_HIGHER : 0.0f);
	if (vr_swords.hum)
	{
		vr_wind_sound_set(vr_swords.hum, out > 0.0f, VR_SWORD_LOUD_HUM * loud, high);
	}
	if (vr_swords.hiss)
	{
		/* (and as it comes out, or goes in) */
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
	cut->blows = 1;
	cut->point = collision->point;
	cut->way = *way;
	cut->hand = hand;
	cut->weapon_index = vr_swords.hands[hand].weapon_index;
	cut->time = game_time_get();
	return cut;
}

/* a body's cut, or the one that waits made so much deeper: a pass whose speed
grows as it goes in is one wound, not three (the first of them, however light,
takes an Elite's whole shield, and the others then all go into the body) */
static void vr_sword_cuts_body(
	int hand,
	long object_index,
	struct collision_result const *collision,
	real share,
	real_vector3d const *way)
{
	struct vr_sword_cut *cut;
	short index;

	for (index = 0; index < vr_swords.cut_count; index++)
	{
		cut = &vr_swords.cuts[index];
		if (cut->object_index == object_index && cut->hand == hand && cut->blows == 1)
		{
			/* (the parts of a whole one are a whole one) */
			cut->share = cut->share + share > 0.999f ? 1.0f : cut->share + share;
			cut->material_type = collision->material_type;
			cut->point = collision->point;
			cut->way = *way;
			cut->quiet = 0;
			cut->time = game_time_get();
			return;
		}
	}
	cut = vr_sword_cut_new(hand, collision, share, way);
	if (cut)
	{
		cut->object_index = object_index;
		vr_haptic(hand, 0.3f, 0.02f);
	}
}

/* a lunge's own blow, of both blades, once */
static boolean vr_sword_lunge_strikes(
	struct vr_sword *sword,
	int hand,
	long object_index,
	struct collision_result const *collision)
{
	struct vr_sword_lunge *lunge = &vr_swords.lunge;
	struct vr_sword_cut *cut;

	if (!lunge->going.on || lunge->struck || lunge->hand != hand)
		return FALSE;
	/* (with no foe to go to, the first foe it meets) */
	if (lunge->target_index != NONE ? lunge->target_index != object_index :
		object_get(object_index)->object.type != _object_type_biped ||
		TEST_FLAG(object_get(object_index)->object.damage_flags, _object_dead_bit) ||
		vr_sword_friend(lunge->unit_index, object_get(object_index)))
	{
		return FALSE;
	}
	cut = vr_sword_cut_new(hand, collision, 1.0f, &lunge->way);
	if (cut)
	{
		cut->object_index = object_index;
		cut->blows = 2;
		lunge->struck = TRUE;
		/* (and this pass has no other) */
		vr_blade_wounds(&sword->blade, object_index, 1.0f, TRUE);
	}
	return TRUE;
}

static void vr_sword_sparks(
	real_point3d const *place,
	real_vector3d const *way,
	real loud)
{
	static char const *marker = "";
	long sparks = tag_loaded('effe', "weapons\\plasma rifle\\effects\\charged bolt sparks");
	real_vector3d out = *way;

	if (sparks != NONE && normalize3d(&out) > 0.0f)
		effect_new_unattached_from_markers(sparks, NONE, NULL, 1, &marker, place, &out, 0.5f, 0.5f, NULL, NULL, FALSE);
	vr_sword_sound("sound\\sfx\\weapons\\plasma rifle\\sparks_plasma", place, loud);
}

/* a burnt line and its sparks where the blade is in something solid */
static void vr_sword_burns(
	struct vr_sword *sword,
	int hand,
	short edge,
	struct collision_result const *collision)
{
	long decal = tag_loaded('deca', "effects\\decals\\bullet holes\\plasma blue burn");
	real_vector3d against;

	if (distance3d(&collision->point, &sword->marked[edge]) < VR_SWORD_MARK * VR_SWORD_METRE)
		return;
	sword->marked[edge] = collision->point;
	scale_vector3d(&collision->plane.n, -1.0f, &against);
	if (decal != NONE)
		decal_new_from_collision(decal, collision, &against, VR_SWORD_BURN, FALSE, NONE, NULL);
	if (sword->sparks > 0.0f)
		return;
	sword->sparks = VR_SWORD_SPARKS;
	vr_haptic(hand, 0.35f, 0.04f);
	vr_sword_sparks(&collision->point, &collision->plane.n, 0.6f);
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
	long unit_index = view->unit_index, hull_index = NONE;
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
		/* (into the seat of one that they ride, its canopy off: its driver) */
		(void)vr_board_meets(unit_index, &at, &ray, &collision);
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
		/* (what is carried or ridden is who carries it, as the game's melee has
		it; but a foe in a seat is cut himself, unless through its hull) */
		if (object->object.parent_object_index != NONE &&
			(object->object.parent_object_index == hull_index || !vr_board_target(unit_index, object_index)))
		{
			object_index = object->object.parent_object_index;
			object = object_get(object_index);
		}
		if (object->object.type == _object_type_vehicle)
			hull_index = object_index;
		if (object_index != unit_index)
		{
			boolean living = object->object.type == _object_type_biped;

			boolean asks = network_vr_blow_asks();

			/* (nor by a guest's: their host is not to be asked for it) */
			if (living && (view->running || network_game_distributed_client()) && vr_sword_friend(unit_index, object))
				share = 0.0f;
			/* (carried to it, any touch is the lunge's blow) */
			if (vr_sword_lunge_strikes(sword, hand, object_index, &collision))
				return;
			/* (a hit that another's host is told of by the game's report has no share) */
			share = vr_blade_wounds(&sword->blade, object_index, share, !living || (network_game_distributed_client() && !asks));
			if (share > 0.0f)
				vr_sword_cuts_body(hand, object_index, &collision, share, &way);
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

/* the cut told to the host, whose it is to deal: TRUE */
static boolean vr_sword_told(
	long unit_index,
	struct vr_sword_cut const *cut)
{
	struct network_vr_blow blow;
	real_point3d origin;

	if (!network_vr_blow_asks())
		return FALSE;
	csmemset(&blow, 0, sizeof(blow));
	blow.blade = TRUE;
	blow.hand = (short)cut->hand;
	blow.object_index = cut->object_index;
	/* (glass, by its place alone) */
	object_get_origin(cut->object_index == NONE ? unit_index : cut->object_index, &origin);
	vector_from_points3d(&origin, &cut->point, &blow.place);
	blow.way = cut->way;
	blow.share = cut->share * cut->blows;
	network_vr_blow_send(unit_index, &blow);
	return TRUE;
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
	short blow;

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
		(void)vr_sword_told(unit_index, cut);
		return;
	}
	switch (object->object.type)
	{
	case _object_type_biped:
	{
		boolean dead = TEST_FLAG(object->object.damage_flags, _object_dead_bit);

		if (vr_sword_friend(unit_index, object))
			damage.multiplier *= VR_SWORD_FRIEND;

		for (blow = vr_sword_told(unit_index, cut) ? cut->blows : 0; blow < cut->blows; blow++)
			object_cause_damage(&damage, cut->object_index, NONE, NONE, NONE, NULL);
		vr_board_struck(unit_index, cut->object_index, cut->share * cut->blows);
		vr_haptic(cut->hand, 0.4f + 0.6f * cut->share, 0.04f + 0.08f * cut->share);
		vr_sword_sound("sound\\sfx\\weapons\\plasma rifle\\plasmahit", &cut->point, 0.4f + 0.6f * cut->share);
		object = object_try_and_get(cut->object_index);
		/* (it goes the way of the stroke) */
		if (cut->share >= 1.0f && !network_game_distributed_client())
			vr_flung_by_blade(cut->object_index, &cut->way);
		platform_log("vr: the %s hand's sword %s %08lx, %.2f of a blow%s", cut->hand == VR_HAND_LEFT ? "left" : "right",
			cut->blows > 1 ? "lunges at" : "cuts", cut->object_index, (double)cut->share * cut->blows,
			!dead && object && TEST_FLAG(object->object.damage_flags, _object_dead_bit) ? ": dead" : "");
		break;
	}
	case _object_type_vehicle:
	{
		real_vector3d shove;

		scale_vector3d(&cut->way, VR_SWORD_SHOVE * object_definition_get(object->definition_index)->
			object.acceleration_scale, &shove);
		vehicle_accelerate(cut->object_index, &shove);
		(void)vr_sword_told(unit_index, cut);
		vr_board_struck(unit_index, cut->object_index, cut->share);
		vr_haptic(cut->hand, 0.8f, 0.06f);
		break;
	}
	case _object_type_machine:
		machine_try_to_open_with_damage(cut->object_index);
		(void)vr_sword_told(unit_index, cut);
		break;
	}
}

/* the foe that this hand would lunge at now (NONE: none), on the ground or out
of a jump */
static long vr_sword_foe(
	struct vr_sword_view const *view,
	int hand,
	boolean flies)
{
	struct unit_datum const *unit = unit_get(view->unit_index);
	struct object_iterator iterator;
	real best = 0.0f;
	long target_index = NONE;

	object_iterator_new(&iterator, _object_mask_biped, 0);
	while (object_iterator_next(&iterator))
	{
		struct object_datum const *foe = object_get(iterator.index);
		struct collision_result collision;
		real_vector3d seen, pointed, away;
		real choice;

		if (iterator.index == view->unit_index || TEST_FLAG(foe->object.damage_flags, _object_dead_bit) ||
			foe->object.parent_object_index != NONE ||
			!game_team_is_enemy(unit->object.owner_team_index, foe->object.owner_team_index))
		{
			continue;
		}
		vector_from_points3d(&unit->object.position, &foe->object.position, &away);
		if (flies ? away.k > VR_SWORD_OVER * VR_SWORD_METRE : fabsf(away.k) > VR_SWORD_LEVEL * VR_SWORD_METRE)
			continue;
		if (!flies)
			away.k = 0.0f;
		vector_from_points3d(&view->eyes, &foe->object.bounding_sphere_center, &seen);
		vector_from_points3d(&view->hands[hand].grip, &foe->object.bounding_sphere_center, &pointed);
		normalize3d(&seen);
		normalize3d(&pointed);
		choice = vr_lunge_choice(dot_product3d(&seen, &view->look), dot_product3d(&pointed, &view->hands[hand].along),
			magnitude3d(&away) / VR_SWORD_METRE);
		if (choice <= best)
			continue;
		/* (nothing between) */
		vector_from_points3d(&view->eyes, &foe->object.bounding_sphere_center, &seen);
		if (collision_test_vector((_collision_test_for_projectiles_flags | _collision_test_objects_all_types_flags) &
			~FLAG(_collision_test_objects_weapons_bit) & ~FLAG(_collision_test_objects_projectiles_bit), &view->eyes, &seen,
			view->unit_index, &collision) && (collision.type != _collision_result_object ||
			collision.object_index != iterator.index))
		{
			continue;
		}
		best = choice;
		target_index = iterator.index;
	}
	return target_index;
}

/* the hand's trigger and its stroke: a lunge begins, or one is ready; and the
hand that lunges, drawn back */
static void vr_sword_lunge_frame(
	struct vr_sword_view const *view,
	struct vr_sword *sword,
	int hand)
{
	struct vr_sword_hand const *is = &view->hands[hand];
	struct vr_sword_lunge *lunge = &vr_swords.lunge;
	float velocity[3];
	real_vector3d going;
	boolean asked, held = is->trigger >= 0.5f;
	boolean flies = TEST_FLAG(biped_get(view->unit_index)->biped.flags, _biped_airborne_bit);
	long target_index;

	vr_blade_velocity(&sword->blade, 0.0f, velocity);
	vr_local_to_world(velocity, view->heading, going.n);
	if (lunge->going.on && lunge->hand == hand)
	{
		float gone[3];
		real_vector3d hand_gone;
		int axis;

		for (axis = 0; axis < 3; axis++)
			gone[axis] = is->place[axis] - lunge->place[axis];
		vr_local_to_world(gone, view->heading, hand_gone.n);
		if (vr_lunge_drawn_back(&lunge->going, dot_product3d(&hand_gone, &lunge->way), dot_product3d(&going, &lunge->way),
			magnitude3d(&going)))
		{
			platform_log("vr: the lunge stopped, the arm drawn back");
		}
	}
	/* (who holds on to a rope or a foe's vehicle goes where that does) */
	asked = vr_lunge_asked(&sword->asks, is->place, is->trigger, vr_blade_cut(&sword->blade, 1.0f), magnitude3d(&going),
		view->seconds);
	if (!vr_swords.lunges || lunge->going.on || (!asked && !held) || vr_hook_flying() || vr_board_riding())
	{
		sword->ready = 0.0f;
		return;
	}
	target_index = vr_sword_foe(view, hand, flies);
	if (asked && (target_index != NONE || sword->press.charge >= VR_SWORD_CHARGED))
	{
		struct unit_datum const *unit = unit_get(view->unit_index);
		real_vector3d way;
		int axis;

		if (target_index != NONE)
			vector_from_points3d(&unit->object.position, &object_get(target_index)->object.position, &way);
		else
			way = view->look;
		way.k = !flies ? 0.0f : target_index != NONE ? way.k : PIN(way.k, -VR_SWORD_DIVES, VR_SWORD_CLIMBS);
		/* (one who looks at their feet goes nowhere) */
		if (!(normalize3d(&way) > (target_index != NONE ? 0.0f : 0.3f)))
			return;
		/* (an arm that comes back from its last stroke asks for none) */
		if (dot_product3d(&going, &way) < VR_SWORD_AWAY * magnitude3d(&going))
			return;
		vr_lunge_given(&sword->asks);
		csmemset(lunge, 0, sizeof(*lunge));
		lunge->hand = hand;
		lunge->weapon_index = is->weapon_index;
		lunge->unit_index = view->unit_index;
		lunge->target_index = target_index;
		lunge->flies = flies;
		lunge->from = unit->object.position;
		if (target_index != NONE)
			lunge->to = object_get(target_index)->object.position;
		else
			point_from_line3d(&unit->object.position, &way, VR_LUNGE_LEAPS * VR_SWORD_METRE, &lunge->to);
		lunge->way = way;
		for (axis = 0; axis < 3; axis++)
			lunge->place[axis] = sword->asks.from[axis];
		vr_lunge_begin(&lunge->going, dot_product3d(&unit->object.translational_velocity, &lunge->way) * TICKS_PER_SECOND /
			VR_SWORD_METRE);
		vr_haptic(hand, 0.8f, 0.1f);
		vr_sword_sound("sound\\sfx\\impulse\\animations\\elite\\stand_sword_melee_oh", &is->grip, 1.0f);
		sword->whistled = TRUE;
		sword->ready = 0.0f;
		return;
	}
	/* (one light tick as a foe comes in reach, and the hum a little higher) */
	if (target_index != NONE)
	{
		if (!(sword->ready > 0.0f))
			vr_haptic(hand, 0.25f, 0.03f);
		sword->ready = VR_SWORD_READY;
	}
	else
		sword->ready = MAX(sword->ready - view->seconds, 0.0f);
}

/* how far along the way there is a floor (world units, up to `most`): no lunge
carries anyone off an edge */
static real vr_sword_floor(
	struct biped_physics const *physics,
	real_vector3d const *way,
	real most)
{
	real reach;

	for (reach = VR_SWORD_FLOOR_STEP * VR_SWORD_METRE; reach < most + physics->width; reach += VR_SWORD_FLOOR_STEP * VR_SWORD_METRE)
	{
		struct collision_result collision;
		real_point3d over;
		real_vector3d under;

		point_from_line3d(&physics->position, way, reach, &over);
		over.z += VR_SWORD_LEVEL * 0.5f * VR_SWORD_METRE;
		set_real_vector3d(&under, 0.0f, 0.0f, -(physics->width + (VR_SWORD_LEVEL * 0.5f + VR_SWORD_FLOOR_UNDER) * VR_SWORD_METRE));
		if (!collision_test_vector(_collision_test_for_bipeds_living_flags, &over, &under, physics->biped_index, &collision))
			return MAX(reach - VR_SWORD_FLOOR_STEP * VR_SWORD_METRE - physics->width, 0.0f);
	}
	return most;
}

/* it is there: its blow is dealt though the blade has touched nothing on the
way, a slash being over before the player comes so far */
static void vr_sword_lunge_arrives(
	struct object_datum const *target)
{
	struct vr_sword_lunge *lunge = &vr_swords.lunge;
	struct vr_sword *sword = &vr_swords.hands[lunge->hand];
	struct collision_result at;

	if (lunge->struck || !target)
		return;
	csmemset(&at, 0, sizeof(at));
	at.point = target->object.bounding_sphere_center;
	at.material_type = NONE;
	lunge->going.on = TRUE;
	vr_sword_lunge_strikes(sword, lunge->hand, lunge->target_index, &at);
	lunge->going.on = FALSE;
}

/* the trigger by itself: the blade lit, put out, or charged */
static void vr_sword_press(
	struct vr_sword_view const *view,
	struct vr_sword *sword,
	int hand,
	real_matrix4x3 const *handle)
{
	struct vr_sword_hand const *is = &view->hands[hand];
	real charge = sword->press.charge;
	int told = vr_lunge_trigger(&sword->press, !sword->dark, is->trigger, sword->blade.heard,
		sword->ready > 0.0f || (vr_swords.lunge.going.on && vr_swords.lunge.hand == hand), view->seconds);

	sword->shiver += view->seconds;
	if (sword->shiver > 60.0f)
		sword->shiver -= 60.0f;
	/* (a click as it is charged) */
	if (charge < 1.0f && sword->press.charge >= 1.0f)
		vr_haptic(hand, 0.5f, 0.03f);
	if (told == VR_LUNGE_NOTHING)
		return;
	sword->dark = told == VR_LUNGE_DARKENS;
	sword->lit = !sword->dark;
	if (sword->dark)
	{
		vr_haptic(hand, 0.45f, 0.22f);
		vr_sword_sound(VR_SWORD_GOES_OUT, &is->grip, 0.8f);
	}
	else
	{
		real_point3d place;

		vr_haptic(hand, 1.0f, 0.16f);
		point_from_line3d(&handle->position, &handle->forward, 0.5f * VR_SWORD_METRE * vr_sword_edges[0][0][0], &place);
		vr_sword_sparks(&place, &handle->forward, 0.5f);
		vr_sword_sound(VR_SWORD_LIGHTS, &is->grip, 1.0f);
	}
	platform_log("vr: the %s hand %s the energy sword", hand == VR_HAND_LEFT ? "left" : "right",
		sword->dark ? "puts out" : "lights");
}

/* a hand's sword: its place, its blade */
static void vr_sword_hand_frame(
	struct vr_sword_view const *view,
	int hand)
{
	struct vr_sword_hand const *is = &view->hands[hand];
	struct vr_sword *sword = &vr_swords.hands[hand];
	struct object_datum *object;
	real_matrix4x3 handle, shaken, inverse, moved, *nodes;
	long weapon_index = view->unit_index != NONE && is->valid ? is->weapon_index : NONE;
	short index, axis;

	sword->node_count = 0;
	if (sword->weapon_index != weapon_index)
	{
		if (weapon_index != NONE)
		{
			/* (the blade springs out: a kick, and the plasma's own sound) */
			vr_haptic(hand, 0.7f, 0.12f);
			vr_swords.lunges = config_boolean("vr.sword_lunge");
			vr_sword_sound(VR_SWORD_LIGHTS, &is->grip, 0.7f);
			platform_log("vr: the %s hand has the energy sword %08lx", hand == VR_HAND_LEFT ? "left" : "right", weapon_index);
		}
		/* (let go or put away, lit: it goes out) */
		else if (sword->lit && view->unit_index != NONE && object_try_and_get(sword->weapon_index))
			vr_sword_sound(VR_SWORD_GOES_OUT, &is->grip, 0.6f);
		vr_blade_reset(&sword->blade);
		sword->was_valid = FALSE;
		sword->dark = FALSE;
		sword->lit = weapon_index != NONE;
		vr_lunge_taken(&sword->press);
		sword->weapon_index = weapon_index;
		sword->ready = 0.0f;
		/* (a trigger already held asks for nothing) */
		vr_lunge_given(&sword->asks);
	}
	if (weapon_index == NONE)
		return;
	/* (kept where it was, not seen: nor is the leap to where it is seen again
	a stroke) */
	if (is->kept)
		vr_blade_reset(&sword->blade);
	else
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
	matrix4x3_multiply(&moved, &nodes[0], &sword->nodes[0]);
	/* (charged, the blade shivers on a handle that does not: seen, and no
	stroke) */
	shaken = handle;
	if (sword->press.charge > 0.0f)
	{
		real much = VR_SWORD_SHIVER * sword->press.charge * (sword->ready > 0.0f ? 2.0f : 1.0f);
		real turn = sword->shiver * VR_SWORD_SHIVERS * 6.2831853f;
		real aside = much * sinf(turn), over = much * sinf(1.37f * turn + 1.0f);

		for (axis = 0; axis < 3; axis++)
			shaken.forward.n[axis] += handle.left.n[axis] * aside + handle.up.n[axis] * over;
		normalize3d(&shaken.forward);
		cross_product3d(&shaken.up, &shaken.forward, &shaken.left);
		normalize3d(&shaken.left);
		cross_product3d(&shaken.forward, &shaken.left, &shaken.up);
	}
	matrix4x3_multiply(&shaken, &inverse, &moved);
	for (index = 1; index < sword->node_count; index++)
		matrix4x3_multiply(&moved, &nodes[index], &sword->nodes[index]);

	/* (a stroke, once in each) */
	if (sword->blade.heard > VR_SWORD_FAST && !sword->whistled)
	{
		sword->whistled = TRUE;
		vr_sword_sound("sound\\sfx\\impulse\\animations\\elite\\stand_sword_melee_oh", &is->grip, 0.7f);
	}
	else if (sword->blade.heard < 0.4f * VR_SWORD_FAST)
		sword->whistled = FALSE;
	/* (not in a pause: its menu has the trigger) */
	if (game_time_get_paused() || is->kept)
		vr_lunge_taken(&sword->press);
	else
		vr_sword_press(view, sword, hand, &handle);
	/* (nor in a pause, its menu's arm no stroke) */
	if (energy_sword_blade(weapon_index) < 1.0f || game_time_get_paused() || is->kept)
	{
		sword->was_valid = FALSE;
		vr_lunge_given(&sword->asks);
	}
	else
	{
		vr_sword_lunge_frame(view, sword, hand);
		vr_sword_sweeps(view, sword, hand, &handle);
	}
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
	/* (a level with a sword in it: its sounds, as it loads) */
	if (vr_active() && config_boolean("vr.energy_sword") &&
		tag_loaded('weap', "weapons\\energy sword\\energy sword") != NONE)
	{
		vr_sword_sounds_new();
	}
}

void vr_sword_checkpoint(
	void)
{
	vr_swords.lunge.going.on = FALSE;
	vr_swords.cut_count = 0;
}

void vr_sword_unseen(
	void)
{
	int hand;

	vr_sword_checkpoint();
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		vr_swords.hands[hand].weapon_index = NONE;
		vr_swords.hands[hand].was_valid = FALSE;
		vr_swords.hands[hand].node_count = 0;
	}
	vr_sword_heard(TRUE);
}

/* back at a saved game, by the clock */
static void vr_sword_reverted(
	void)
{
	long time = game_time_get();

	if (time < vr_swords.time)
		vr_sword_checkpoint();
	vr_swords.time = time;
}

void vr_sword_frame(
	struct vr_sword_view const *view)
{
	int hand;

	vr_sword_reverted();
	vr_swords.seconds = view->seconds;
	/* (it may be the menu that pauses the game) */
	if (view->unit_index != NONE && game_time_get_paused())
		vr_swords.lunges = config_boolean("vr.sword_lunge");
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
		vr_sword_hand_frame(view, hand);
	/* (its hand opened, or its player in a seat, dead or in a film) */
	if (vr_swords.lunge.going.on &&
		vr_swords.hands[vr_swords.lunge.hand].weapon_index != vr_swords.lunge.weapon_index)
	{
		vr_swords.lunge.going.on = FALSE;
	}
	vr_sword_heard(game_time_get_paused());
}

void vr_sword_tick(
	long unit_index)
{
	short count, index;

	vr_sword_reverted();
	count = vr_swords.cut_count;
	vr_swords.cut_count = 0;
	for (index = 0; index < count; index++)
	{
		struct vr_sword_cut cut = vr_swords.cuts[index];

		/* (its player died, or was in a seat, since: no blow of now) */
		if (vr_swords.time - cut.time > VR_SWORD_RIPE + 2)
			continue;
		/* (a part of a blow waits to be the whole of its pass) */
		if (cut.share < 1.0f && ++cut.quiet <= VR_SWORD_RIPE)
			vr_swords.cuts[vr_swords.cut_count++] = cut;
		else
			vr_sword_deals(unit_index, &cut);
	}
}

void vr_sword_lets_go(
	long unit_index)
{
	short index;

	if (!network_vr_blow_asks() || !unit_try_and_get(unit_index))
		return;
	for (index = 0; index < vr_swords.cut_count; index++)
		vr_sword_deals(unit_index, &vr_swords.cuts[index]);
	vr_swords.cut_count = 0;
}

void vr_sword_biped_prepare(
	struct biped_physics *physics)
{
	struct vr_sword_lunge *lunge = &vr_swords.lunge;
	struct object_datum const *target;
	real_vector3d to;
	real left, went, speed, room, facing, stops = lunge->target_index == NONE ? 0.0f : VR_LUNGE_STOPS * VR_SWORD_METRE;
	real leaves = 0.0f;

	if (!lunge->going.on || physics->biped_index != lunge->unit_index)
		return;
	/* (the hand opened, a death, the hook's rope, a foe's vehicle ridden) */
	if (vr_swords.hands[lunge->hand].weapon_index != lunge->weapon_index ||
		TEST_FLAG(physics->in_flags, _biped_physics_in_dead_bit) || vr_hook_flying() || vr_board_riding())
	{
		platform_log("vr: the lunge stopped");
		lunge->going.on = FALSE;
		return;
	}
	target = object_try_and_get(lunge->target_index);
	/* (or its foe got in a seat, or on somebody: its place is by what carries
	it) */
	if (target && target->object.parent_object_index != NONE)
	{
		platform_log("vr: the lunge stopped, its foe carried");
		lunge->going.on = FALSE;
		return;
	}
	if (target && target->object.type == _object_type_biped)
	{
		if (!TEST_FLAG(target->object.damage_flags, _object_dead_bit))
			lunge->to = target->object.position;
		stops = MAX(stops, physics->width + biped_definition_get(target->definition_index)->biped.collision_radius +
			VR_SWORD_ROOM * VR_SWORD_METRE);
	}
	else
		target = NULL;
	/* (landed on its way, it goes on along the ground) */
	if (lunge->flies && !TEST_FLAG(physics->in_flags, _biped_physics_in_airborne_bit) && lunge->going.seconds > 0.0f)
		lunge->flies = FALSE;
	vector_from_points3d((real_point3d const *)&physics->position, &lunge->to, &to);
	/* (feet to feet) */
	to.k = lunge->flies ? to.k + physics->width : 0.0f;
	left = normalize3d(&to) - stops;
	/* (past the place it leapt to, which it flies over: it is not to turn
	back to it) */
	if (!target && dot_product3d(&to, &lunge->way) <= 0.0f)
		left = 0.0f;
	if (left > 0.0f)
		lunge->way = to;
	/* (with no foe at its end a leap does not stop in the air: it flies on) */
	if (lunge->flies && lunge->target_index == NONE)
		leaves = VR_LUNGE_FLIES * VR_LUNGE_FLIES / (2.0f * VR_LUNGE_BRAKES);
	went = dot_product3d(&physics->velocity, &lunge->way) * TICKS_PER_SECOND / VR_SWORD_METRE;
	room = lunge->flies ? left : left > 0.0f ? vr_sword_floor(physics, &lunge->way, left) : 0.0f;
	speed = vr_lunge_tick(&lunge->going, leaves > 0.0f && left <= 0.0f ? 0.0f : MIN(left, room) / VR_SWORD_METRE + leaves, went);
	lunge->fastest = MAX(lunge->fastest, went);
	if (!lunge->going.on)
	{
		platform_log("vr: the lunge: %.2f m in %.2f s, %.1f m/s at most%s", (double)(distance2d(
			(real_point2d const *)&lunge->from, (real_point2d const *)&physics->position) / VR_SWORD_METRE), (double)lunge->going.seconds, (double)lunge->fastest,
			room < left ? ", to an edge" : lunge->going.held > 1 ? ", something in the way" : "");
		if (left <= VR_SWORD_THERE * VR_SWORD_METRE)
			vr_sword_lunge_arrives(target);
		/* (over a step down, or thrown up: they fall on as they flew) */
		if (TEST_FLAG(biped_get(physics->biped_index)->biped.flags, _biped_airborne_bit))
		{
			real across = sqrtf(physics->velocity.i * physics->velocity.i + physics->velocity.j * physics->velocity.j);
			real most = VR_SWORD_GLANCES * VR_SWORD_METRE / TICKS_PER_SECOND;

			if (lunge->going.held > 1 && across > most)
			{
				physics->velocity.i *= most / across;
				physics->velocity.j *= most / across;
			}
			return;
		}
	}
	/* the game's own movement, wished along the way, and as fast as that at
	once (what it wishes is by where the body faces) */
	speed *= VR_SWORD_METRE / TICKS_PER_SECOND;
	if (lunge->flies && lunge->going.on)
	{
		real softly = VR_SWORD_SOFTLY * vr_hook_unhurt(biped_get(physics->biped_index));

		/* (down no faster than lands unhurt; the air takes what it wishes across,
		and its own fall off this) */
		if (-lunge->way.k * speed > softly)
			speed = softly / -lunge->way.k;
		physics->velocity.k = lunge->way.k * speed + global_gravity;
	}
	if (physics->movement_penalty < 0.95f)
		speed /= 1.0f - physics->movement_penalty;
	facing = physics->forward.i * physics->forward.i + physics->forward.j * physics->forward.j;
	if (!(facing > 0.01f))
		return;
	physics->movement_desired.i = speed * (lunge->way.i * physics->forward.i + lunge->way.j * physics->forward.j) / facing;
	physics->movement_desired.j = speed * (lunge->way.j * physics->forward.i - lunge->way.i * physics->forward.j) / facing;
	physics->movement_desired.k = 0.0f;
	physics->acceleration_maximum = REAL_MAX;
	physics->airborne_acceleration_maximum = REAL_MAX;
}

int vr_sword_turns(
	long unit_index,
	long target_object_index,
	long damage_effect_index,
	real_point3d const *blow)
{
	struct unit_datum const *foe = unit_try_and_get(unit_index);
	long weapon_index = foe && foe->unit.current_weapon_index != NONE ?
		foe->unit.weapon_object_indices[foe->unit.current_weapon_index] : NONE;
	int hand;

	/* (in another's co-op the host deals the blow, and knows no blade) */
	if (network_game_distributed_client() || weapon_index == NONE || foe->object.type != _object_type_biped ||
		!energy_sword_stays(weapon_index))
	{
		return FALSE;
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_sword *sword = &vr_swords.hands[hand];
		struct unit_datum const *unit;
		long parent_index;
		real_point3d from, to, held, point, at;
		real_vector3d away;
		int axis;

		/* (`was`: this frame's, once it is lit) */
		if (sword->weapon_index == NONE || !sword->was_valid || !object_try_and_get(sword->weapon_index))
			continue;
		parent_index = object_get_ultimate_parent(sword->weapon_index);
		unit = unit_try_and_get(parent_index);
		if (!unit || unit == foe || !game_team_is_enemy(unit->object.owner_team_index, foe->object.owner_team_index))
			continue;
		/* (a blow that would reach them: at them, or all about it) */
		if (target_object_index != NONE ? target_object_index != parent_index :
			distance3d(blow, &unit->object.bounding_sphere_center) > unit->object.bounding_sphere_radius +
				damage_effect_definition_get(damage_effect_index)->cutoff_radius)
		{
			continue;
		}
		vector_from_points3d(&unit->object.bounding_sphere_center, &foe->object.bounding_sphere_center, &away);
		point_from_line3d(&sword->was.position, &sword->was.forward, vr_sword_edges[0][1][0] * VR_SWORD_METRE, &point);
		for (axis = 0; axis < 3; axis++)
		{
			from.n[axis] = foe->object.bounding_sphere_center.n[axis] / VR_SWORD_METRE;
			to.n[axis] = unit->object.bounding_sphere_center.n[axis] / VR_SWORD_METRE;
			held.n[axis] = sword->was.position.n[axis] / VR_SWORD_METRE;
			point.n[axis] /= VR_SWORD_METRE;
		}
		if (!vr_blade_across(from.n, to.n, held.n, point.n, at.n))
			continue;
		for (axis = 0; axis < 3; axis++)
			at.n[axis] *= VR_SWORD_METRE;
		/* (both feel it: the arm, and the foe a step back) */
		vr_haptic(hand, 1.0f, 0.18f);
		vr_sword_sparks(&at, &away, 1.0f);
		vr_sword_sound("sound\\sfx\\weapons\\plasma rifle\\plasmahit", &at, 1.0f);
		if (foe->object.parent_object_index == NONE && normalize3d(&away) > 0.0f)
		{
			scale_vector3d(&away, VR_FLUNG_BLADE * object_definition_get(foe->definition_index)->object.acceleration_scale,
				&away);
			biped_accelerate(unit_index, &away);
		}
		platform_log("vr: the %s hand's sword turns %08lx's", hand == VR_HAND_LEFT ? "left" : "right", unit_index);
		return TRUE;
	}
	return FALSE;
}

int vr_sword_dark(
	long weapon_index)
{
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (weapon_index != NONE && vr_swords.hands[hand].weapon_index == weapon_index)
			return vr_swords.hands[hand].dark;
	}
	return FALSE;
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
			real charge = sword->press.charge * (sword->ready > 0.0f ? VR_SWORD_CHARGE + VR_SWORD_CHARGE_READY : VR_SWORD_CHARGE) *
				(0.7f + 0.3f * sinf(sword->shiver * VR_SWORD_BEATS * 6.2831853f));

			return energy_sword_blade(weapon_index) * MAX(VR_SWORD_HUM * rests + VR_SWORD_SWUNG * fast * fast, charge);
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
