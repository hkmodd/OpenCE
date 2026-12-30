/*
VR_BOARD.C

A vehicle taken from the foe who drives it, by the headset's player
(vr.board_foes). A bare hand closed on a Ghost or a Banshee, or the grappling
hook's rope that holds it (vr_hook.c), and the player rides: astride a
Banshee's flank beside its canopy, or a Ghost's tail behind its driver, the
legs clamped to it and both hands free. The canopy is beaten open, or torn up
by its rim; the driver beaten off, or taken hold of and thrown. In the tick the
seat empties the player is in it, by the game's own entry. A jump leaps off,
and so do both hands that held on and open together.

The player's biped is in no seat and attached to nothing: it is moved to its
place on the vehicle's node each tick (vr_board_biped_pull), after the vehicle
has moved, and meets only the level. So it strikes, looks and hooks as on foot,
nothing of a ride is in the game's state, and whatever ends one (the vehicle's
death or its turning over, a checkpoint, a film, a wall that sweeps the player
off) leaves a player in the air with the vehicle's speed, no more. The seats'
code takes no unit that is attached without a seat, and the bipeds' leaves out
the blows, the jumps and the hands of one.

The view is level whatever the vehicle does, and turns only as it turns, as in
its seat (vr_seat_heading). The vehicle's jolts up and down are taken by the
legs. A vehicle that is boarded flies on by its driver's own steering, but
gently (vr_board_steers): who fights with one hand steers with the other.

In a game of this machine's alone, and on a VR server. There each player has a
ride, on every machine: a client's own player's is that machine's to begin, to
fight and to end, and it tells the host of all that (network_vr_board.c). The
host has them ride its own copy of the vehicle, throws its driver off and seats
them; to the others a rider is a body on a vehicle. No machine corrects where a
rider is: two copies of a vehicle that flies are metres apart.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_board.h"
#include "vr_hook.h"
#include "network_vr.h"
#include "network_vr_board.h"
#include "network_vr_hook.h"
#include "network_distributed.h"
#include "vr_input.h"
#include "ai/ai.h"
#include "cutscene/cinematics.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "objects/damage.h"
#include "objects/objects.h"
#include "physics/collision_bsp.h"
#include "physics/collision_models.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "sound/sound_manager.h"
#include "tag_files/tag_groups.h"
#include "units/biped_definitions.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "units/vehicles.h"
#include "units/vehicle_definitions.h"
#include "vehicle_riding_bipeds.h"

#include <math.h>

/* ---------- constants */

/* the models' centimetre and the engine's metre a second, in world units (a
tick) */
#define VR_BOARD_CM (1.0f / 304.8f)
#define VR_BOARD_SPEED (1.0f / (3.048f * TICKS_PER_SECOND))
/* a metre of another machine's player, whatever the size of their world */
#define VR_BOARD_METRE (1.0f / 3.048f)

/* metres: how far from its place on the vehicle the chest may be for the
hook's rope to bring the player on, or a hand; how near its hull a palm is on
it, and the driver's nearest bone */
#define VR_BOARD_FROM 3.4f
#define VR_BOARD_PALM 0.30f
#define VR_BOARD_BODY 0.32f
/* the chest over the feet (world units), as the hook has it */
#define VR_BOARD_CHEST 0.4f

/* metres and metres a second: how far a hand that holds the driver, or the
canopy's rim, goes from where it took hold, and how fast at least once, to throw
or to tear it open. One that goes this far toward the driver instead, within so
much of straight at him (the cosine), has let go of him: it is a blow */
#define VR_BOARD_PULL 0.25f
#define VR_BOARD_PULL_SPEED 1.0f
#define VR_BOARD_JAB 0.10f
#define VR_BOARD_JAB_AT 0.5f

/* the blows a canopy takes, and a driver whose shield still stands (a blow's
strength is 1 as the game's own) */
#define VR_BOARD_CANOPY_BLOWS 2.0f
#define VR_BOARD_DRIVER_BLOWS 4.0f

/* metres a second: a driver's way off, thrown or beaten, over the vehicle's
own, and how much of it is up; a leap's off, and the most the player comes to
their place at */
#define VR_BOARD_THROW 6.0f
#define VR_BOARD_THROW_MOST 10.0f
#define VR_BOARD_THROW_UP 3.0f
#define VR_BOARD_LEAP_UP 5.0f
#define VR_BOARD_LEAP_AWAY 2.5f
#define VR_BOARD_COMES 24.0f

/* seconds and metres: a view's way from where it was to its place, and back:
at so many metres a second, within these */
#define VR_BOARD_GLIDE 7.0f
#define VR_BOARD_GLIDE_LEAST 0.20f
#define VR_BOARD_GLIDE_MOST 0.45f
/* the legs, as a spring: how quick (a second), and how far they give (metres) */
#define VR_BOARD_LEGS 9.0f
#define VR_BOARD_LEGS_GIVE 0.15f

/* the fastest that the view turns with it (radians a second) */
#define VR_BOARD_VIEW_TURN (45.0f * _pi / 180.0f)

/* a vector's flags that say which surfaces of a model it meets */
#define VR_BOARD_SURFACES (FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_back_facing_surfaces_bit) | \
	FLAG(_collision_test_ignore_two_sided_surfaces_bit) | FLAG(_collision_test_ignore_invisible_surfaces_bit) | \
	FLAG(_collision_test_ignore_breakable_surfaces_bit))

/* seconds: both hands held on for so long, and opened within so long of each
other, let go once they have been open for so long */
#define VR_BOARD_HELD 0.30f
#define VR_BOARD_TOGETHER 0.12f
#define VR_BOARD_OPEN 0.25f

/* metres and ticks: pressed so far from its place by the level, for so long,
the player is off; a vehicle on its side is no seat (its up's height) */
#define VR_BOARD_SWEPT 0.6f
#define VR_BOARD_SWEPT_TICKS 4
/* a hook in the level takes the player off once it has held this long (ticks):
one that a fist's trigger shot is let go as the fist lands */
#define VR_BOARD_HOOKED_TICKS 10
#define VR_BOARD_OVER 0.2f
/* the ticks before a place not yet reached counts as swept off it */
#define VR_BOARD_COMING_TICKS 20
/* the ticks before the same vehicle is taken again by the rope that has just
let go */
#define VR_BOARD_AGAIN_TICKS 20

/* ticks and world units: who has just come off a vehicle is not run over by it
while they are so near or have not come down, for so long at most */
#define VR_BOARD_APART_TICKS 150
#define VR_BOARD_APART 0.3f
/* metres: so much further on may the host's copy of a vehicle be than the one
that a client's player took hold of */
#define VR_BOARD_BEHIND 5.0f
/* ticks: a client's player is on a vehicle that the host says nothing of, or
that nobody drives, for no longer; and who came off one is not corrected for so
long, by the word of a host that had them on its own copy */
#define VR_BOARD_KNOWN_TICKS 90
#define VR_BOARD_EMPTY_TICKS 60
#define VR_BOARD_SETTLES 30
/* ticks: the host tells of a ride that goes on so often */
#define VR_BOARD_TELLS 90
/* metres a second: who comes off a vehicle has no more than this over its own */
#define VR_BOARD_OFF_MOST 12.0f

/* a boarded vehicle's flight: how fast it turns (radians a tick), how steeply
it goes, and its throttle's part */
#define VR_BOARD_TURN (15.0f * _pi / 180.0f / TICKS_PER_SECOND)
#define VR_BOARD_STEEP 0.18f
#define VR_BOARD_THROTTLE 0.5f

/* a vehicle's definition as far as its type (vehicles.c's layout; its header
keeps it opaque, as vr_view.c has it) */
enum
{
	_vr_board_alien_scout = 4,
	_vr_board_alien_fighter = 5
};
struct vr_board_vehicle_definition
{
	struct unit_definition unit;
	unsigned long flags;
	short type;
};

/* where one sits on a vehicle of the type, from its first seat's marker (cm of
the model: ahead, out to the side that they are on, up): the hips, the eyes,
and the outer and the inner foot's ankle and which way its knee is. Measured on
the game's models (the Banshee's flank is 25 cm wide, 60 to 85 out, its top up to
14 over the marker; the Ghost's tail 80 wide, its top 50 over its own) */
struct vr_board_place
{
	short type;
	/* a canopy over the driver */
	boolean canopy;
	real_point3d hips, eyes;
	real_point3d feet[2];
	real_vector3d knees[2];
};
static struct vr_board_place const vr_board_places[] =
{
	{ _vr_board_alien_fighter, TRUE, { 6.0f, 76.0f, 12.0f }, { 12.0f, 80.0f, 86.0f },
		{ { -12.0f, 108.0f, -46.0f }, { 8.0f, 66.0f, -7.0f } },
		{ { 1.0f, 0.5f, 0.3f }, { 1.0f, 0.0f, 0.0f } } },
	{ _vr_board_alien_scout, FALSE, { -76.0f, 0.0f, 66.0f }, { -70.0f, 0.0f, 146.0f },
		{ { -58.0f, 56.0f, -4.0f }, { -58.0f, -56.0f, -4.0f } },
		{ { 1.0f, 0.6f, 0.3f }, { 1.0f, -0.6f, 0.3f } } },
};

/* what a hand holds */
enum
{
	_vr_board_nothing,
	_vr_board_hull,
	_vr_board_canopy,
	_vr_board_driver
};

/* ---------- globals */

static struct vr_board_ride
{
	/* the player's biped, and the vehicle they ride (NONE: none) */
	long unit_index;
	long vehicle_index;
	long driver_index;
	struct vr_board_place const *place;
	/* the side they are on: 1 to the left, -1 */
	real side;
	real metre;
	/* the game's last tick seen: an earlier one is a checkpoint's */
	long time;
	/* the ticks since they got on, and pressed off their place */
	short ticks;
	short swept;
	/* and that a hook has held in the level */
	short hooked;
	real_point3d wanted;
	/* the vehicle's speed (world units a tick), which who comes off it keeps */
	real_vector3d carried;
	/* the canopy's blows, and the driver's; whether the last of those is yet to
	be answered; the way the driver goes off, once that is known */
	real canopy_blows;
	real driver_blows;
	boolean struck;
	boolean open;
	boolean thrown;
	real_vector3d throw_way;
	/* where the driver's hips are, in the vehicle's root node */
	real_point3d sat;
	real throw_speed;
	/* the way the vehicle is steered (radians) */
	real course;
	/* off it, in the biped's next tick, at this speed */
	boolean leaves;
	real_vector3d leaves_at;
	/* and that vehicle, for so many ticks more not to be taken again */
	long left_index;
	short again;
	boolean jump_was;
	/* who has just come off it, the player and the driver, not yet clear of it */
	struct
	{
		long biped_index, vehicle_index;
		short ticks;
	} apart[2];

	struct
	{
		short holds;
		boolean closed;
		/* near a vehicle that may be taken, or what is ridden */
		boolean near_hull, near_driver;
		/* where it took hold, in the vehicle's root node, where it was a
		frame ago, and the fastest it has gone since (metres a second) */
		real_point3d from, was;
		real fastest;
		real held, opened;
	} hand[2];
	/* both held on */
	boolean both;

	/* the view: where the eyes were, what of that is left over, for how long
	of how long; the vehicle's yaw and height as drawn, and the legs' give */
	boolean seen;
	real_point3d eyes;
	real_vector3d from;
	real glide, glide_whole;
	real yaw, owed;
	real height, rise, give, giving;

	/* (a network game) which ride of the player's it is, and whether the host
	has them on it too; the ticks its seat has stood empty, and since they came
	off; what the other machines were last told that they ride */
	byte count;
	boolean known;
	/* they came to their place on it */
	boolean reached;
	short empty;
	short settles;
	long told_index;
} vr_boards[MAXIMUM_TRACKED_PLAYERS + 1] = { { NONE, NONE, NONE } };

/* the headset's own player's ride, and the other machines' players' by their
player's index after it; and the one at hand: the own, but within a function
that takes up another and puts it back */
#define vr_board_own (&vr_boards[0])
static struct vr_board_ride *vr_board = vr_board_own;

/* ---------- private code */

/* the ride of the unit's player (NULL: none) */
static struct vr_board_ride *vr_board_of(
	long unit_index)
{
	short index;

	for (index = 0; index < NUMBEROF(vr_boards) && unit_index != NONE; index++)
	{
		if (vr_boards[index].unit_index == unit_index)
			return &vr_boards[index];
	}
	return NULL;
}

static void vr_board_clear(
	void)
{
	csmemset(vr_board, 0, sizeof(*vr_board));
	vr_board->unit_index = vr_board->vehicle_index = vr_board->driver_index = vr_board->left_index = NONE;
	vr_board->told_index = NONE;
}

/* the ride at hand is this machine's player's, and another machine is the host */
static boolean vr_board_asks(
	void)
{
	return vr_board == vr_board_own && network_game_distributed_client();
}

static struct biped_datum *vr_board_biped(
	void)
{
	struct biped_datum *biped = vr_board->unit_index == NONE ? NULL : (struct biped_datum *)
		object_try_and_get_and_verify_type(vr_board->unit_index, _object_mask_biped);

	return biped && biped->object.parent_object_index == NONE &&
		!TEST_FLAG(biped->object.damage_flags, _object_dead_bit) ? biped : NULL;
}

static struct unit_datum *vr_board_vehicle(
	long vehicle_index)
{
	struct unit_datum *vehicle = vehicle_index == NONE ? NULL : (struct unit_datum *)
		object_try_and_get_and_verify_type(vehicle_index, _object_mask_vehicle);

	return vehicle && !TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ? vehicle : NULL;
}

/* one alive in the vehicle's driver's seat, or NONE */
static long vr_board_driver(
	struct unit_datum const *vehicle)
{
	struct unit_datum const *driver = vehicle->unit.driver_object_index == NONE ? NULL :
		unit_try_and_get(vehicle->unit.driver_object_index);

	return driver && !TEST_FLAG(driver->object.damage_flags, _object_dead_bit) ? vehicle->unit.driver_object_index : NONE;
}

static struct vr_board_place const *vr_board_place_get(
	struct unit_datum const *vehicle)
{
	short type = ((struct vr_board_vehicle_definition const *)tag_get(VEHICLE_DEFINITION_TAG,
		vehicle->definition_index))->type;
	short index;

	for (index = 0; index < (short)(sizeof(vr_board_places) / sizeof(vr_board_places[0])); index++)
	{
		if (vr_board_places[index].type == type)
			return &vr_board_places[index];
	}
	return NULL;
}

/* a place of the table's in the world, the vehicle's nodes as they are now */
static boolean vr_board_point_of(
	struct vr_board_ride const *ride,
	real_point3d const *place,
	real_point3d *point)
{
	struct unit_definition const *definition = unit_definition_get(unit_get(ride->vehicle_index)->definition_index);
	struct unit_seat const *seat = definition->unit.seats.count > 0 ?
		TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, 0, struct unit_seat) : NULL;
	real_matrix4x3 const *root = object_get_node_matrix(ride->vehicle_index, 0);
	struct object_marker marker;
	real_point3d local;

	if (!seat || object_get_marker_by_name(ride->vehicle_index, seat->marker_name, &marker, 1) <= 0)
		return FALSE;
	matrix4x3_inverse_transform_point(root, &marker.matrix.position, &local);
	local.x += place->x * VR_BOARD_CM;
	local.y += place->y * ride->side * VR_BOARD_CM;
	local.z += place->z * VR_BOARD_CM;
	matrix4x3_transform_point(root, &local, point);
	return TRUE;
}

static boolean vr_board_point(
	real_point3d const *place,
	real_point3d *point)
{
	return vr_board_point_of(vr_board, place, point);
}

static void vr_board_sound(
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

/* the ride's end; the player has nothing of it but the vehicle's speed */
static void vr_board_forget(
	void)
{
	int hand;

	vr_board->vehicle_index = vr_board->driver_index = NONE;
	vr_board->both = FALSE;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
		vr_board->hand[hand].holds = _vr_board_nothing;
}

/* who comes off the vehicle (0: the player, 1: its driver) is inside its hull,
which moves: to the engine it runs them over */
static void vr_board_part(
	short which,
	long biped_index,
	long vehicle_index)
{
	vr_board->apart[which].biped_index = biped_index;
	vr_board->apart[which].vehicle_index = vehicle_index;
	vr_board->apart[which].ticks = VR_BOARD_APART_TICKS;
}

static void vr_board_parted(
	void)
{
	short which;

	for (which = 0; which < 2; which++)
	{
		struct object_datum const *biped, *vehicle;

		if (vr_board->apart[which].ticks <= 0)
			continue;
		biped = object_try_and_get(vr_board->apart[which].biped_index);
		vehicle = object_try_and_get(vr_board->apart[which].vehicle_index);
		vr_board->apart[which].ticks--;
		if (!biped || !vehicle || (!TEST_FLAG(((struct biped_datum const *)biped)->biped.flags, _biped_airborne_bit) &&
			distance3d(&biped->object.bounding_sphere_center, &vehicle->object.bounding_sphere_center) >
			vehicle->object.bounding_sphere_radius + VR_BOARD_APART))
		{
			vr_board->apart[which].ticks = 0;
		}
	}
}

/* off it, for `why`: with its speed, and a leap's if they leap */
static void vr_board_let_go(
	char const *why,
	boolean leaps)
{
	struct object_datum const *object = object_try_and_get(vr_board->vehicle_index);

	platform_log("vr board: off the vehicle %08lx: %s", vr_board->vehicle_index, why);
	vr_board->leaves = TRUE;
	vr_board->leaves_at = vr_board->carried;
	vr_board->settles = VR_BOARD_SETTLES;
	if (leaps)
		vr_board->leaves_at.k = MAX(vr_board->leaves_at.k, 0.0f) + VR_BOARD_LEAP_UP * VR_BOARD_SPEED;
	if (leaps && object && vr_board->place->canopy)
	{
		real_matrix4x3 const *root = object_get_node_matrix(vr_board->vehicle_index, 0);
		real away = vr_board->side * VR_BOARD_LEAP_AWAY * VR_BOARD_SPEED;

		vr_board->leaves_at.i += root->left.i * away;
		vr_board->leaves_at.j += root->left.j * away;
	}
	vr_board->left_index = vr_board->vehicle_index;
	vr_board_part(0, vr_board->unit_index, vr_board->vehicle_index);
	vr_board->again = VR_BOARD_AGAIN_TICKS;
	if (vr_board == vr_board_own)
		vr_hook_soften(vr_board->unit_index);
	else
		network_vr_hook_lands_softly(vr_board->unit_index);
	if (vr_board_asks())
		network_vr_board_send(vr_board->unit_index, _network_vr_board_off, vr_board->vehicle_index, 0, vr_board->count, &vr_board->leaves_at);
	vr_board_forget();
}

void vr_board_checkpoint(
	void)
{
	short index;

	for (index = 0; index < NUMBEROF(vr_boards); index++)
	{
		vr_board = &vr_boards[index];
		/* (what the others were told of it stands till the tick tells them) */
		vr_board_forget();
		vr_board->leaves = FALSE;
		vr_board->seen = FALSE;
		vr_board->glide = 0.0f;
		vr_board->again = vr_board->settles = 0;
		vr_board->apart[0].ticks = vr_board->apart[1].ticks = 0;
	}
	vr_board = vr_board_own;
}

/* back at a checkpoint, by the clock */
static void vr_board_reverted(
	void)
{
	long time = game_time_get();

	if (time < vr_board->time)
		vr_board_checkpoint();
	vr_board->time = time;
}

static boolean vr_board_foe(
	long driver_index)
{
	struct biped_datum const *biped = vr_board_biped();

	return biped && game_team_is_enemy(biped->object.owner_team_index, object_get(driver_index)->object.owner_team_index);
}

/* a foe drives it, upright, and it has a place for the player */
static struct vr_board_place const *vr_board_takes(
	long vehicle_index)
{
	struct unit_datum const *vehicle = vr_board_vehicle(vehicle_index);
	long driver_index = vehicle ? vr_board_driver(vehicle) : NONE;

	if (driver_index == NONE || vehicle->object.up.k < VR_BOARD_OVER || !vr_board_foe(driver_index))
		return NULL;
	return vr_board_place_get(vehicle);
}

/* where the driver sits, in the vehicle's root node */
static void vr_board_sees_driver(
	long driver_index)
{
	if (driver_index != NONE)
	{
		matrix4x3_inverse_transform_point(object_get_node_matrix(vr_board->vehicle_index, 0),
			&object_get_node_matrix(driver_index, 0)->position, &vr_board->sat);
	}
}

/* it is steered on from the way it faces (vr_board_steered) */
static void vr_board_sets_course(
	struct unit_datum const *vehicle)
{
	vr_board->course = (real)atan2(vehicle->object.forward.j, vehicle->object.forward.i);
}

/* the player is on it, if their place there is near enough */
static boolean vr_board_mount(
	long vehicle_index,
	real_point3d const *chest,
	char const *how)
{
	struct vr_board_place const *place = vr_board_takes(vehicle_index);
	struct unit_datum const *vehicle;
	real_point3d local, hips;
	int hand;

	if (!place)
		return FALSE;
	vehicle = unit_get(vehicle_index);
	matrix4x3_inverse_transform_point(object_get_node_matrix(vehicle_index, 0), chest, &local);
	vr_board->vehicle_index = vehicle_index;
	vr_board->place = place;
	/* (the other machine's word for theirs) */
	if (vr_board == vr_board_own)
		vr_board->side = local.y < 0.0f ? -1.0f : 1.0f;
	if (!vr_board_point(&place->hips, &hips) || distance3d(chest, &hips) > (VR_BOARD_FROM +
		(vr_board == vr_board_own ? 0.0f : VR_BOARD_BEHIND)) * vr_board->metre)
	{
		vr_board->vehicle_index = NONE;
		return FALSE;
	}
	vr_board->driver_index = vr_board_driver(vehicle);
	vr_board_sees_driver(vr_board->driver_index);
	vr_board->wanted = hips;
	vr_board->carried = vehicle->object.translational_velocity;
	vr_board->ticks = vr_board->swept = vr_board->hooked = 0;
	vr_board->canopy_blows = vr_board->driver_blows = 0.0f;
	vr_board->struck = vr_board->thrown = vr_board->leaves = vr_board->both = FALSE;
	vr_board->open = !place->canopy;
	vr_board_sets_course(vehicle);
	vr_board->seen = FALSE;
	vr_board->empty = 0;
	vr_board->known = vr_board->reached = FALSE;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
		vr_board->hand[hand].holds = _vr_board_nothing;
	if (vr_board != vr_board_own)
		return TRUE;
	if (vr_board_asks())
	{
		vr_board->count++;
		network_vr_board_send(vr_board->unit_index, _network_vr_board_on, vehicle_index, vr_board->side > 0.0f, vr_board->count, NULL);
	}
	vr_hook_release();
	vr_haptic(VR_HAND_LEFT, 0.7f, 0.08f);
	vr_haptic(VR_HAND_RIGHT, 0.7f, 0.08f);
	vr_board_sound("sound\\sfx\\impulse\\impacts\\metalhit", &hips, 0.8f);
	platform_log("vr board: on the vehicle %08lx by the %s, %.1f m from the place on its %s, driven by %08lx", vehicle_index,
		how, distance3d(chest, &hips) / vr_board->metre, !place->canopy ? "tail" : vr_board->side > 0.0f ? "left" : "right",
		vr_board->driver_index);
	return TRUE;
}

/* the palm is on the vehicle's hull (beside it, or what is before the hand or
gone through by it, seen from the eyes) */
static boolean vr_board_touches(
	long vehicle_index,
	real_point3d const *eyes,
	real_point3d const *palm)
{
	real reach = VR_BOARD_PALM * vr_board->metre;
	short line;

	for (line = 0; line < 7; line++)
	{
		struct collision_result collision;
		real_point3d from = *palm;
		real_vector3d ray;

		if (line == 6)
		{
			/* (nothing stops the player's own hand: it goes into the hull) */
			real apart;

			vector_from_points3d(eyes, palm, &ray);
			apart = normalize3d(&ray);
			if (!(apart > 0.0f))
				continue;
			from = *eyes;
			scale_vector3d(&ray, apart + reach, &ray);
		}
		else
		{
			ray = *global_zero_vector3d;
			ray.n[line / 2] = line & 1 ? -reach : reach;
		}
		if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_back_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) |
			FLAG(_collision_test_objects_vehicles_bit), &from, &ray, vr_board->unit_index, &collision) &&
			collision.type == _collision_result_object && collision.object_index == vehicle_index)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* how far the palm is from the driver's nearest bone (metres) */
static real vr_board_from_driver(
	long driver_index,
	real_point3d const *palm)
{
	struct object_datum const *driver = object_get(driver_index);
	long count = driver->object.node_matrices.size / (long)sizeof(real_matrix4x3), index;
	real nearest = REAL_MAX;

	for (index = 0; index < count; index++)
		nearest = MIN(nearest, distance3d(palm, &object_get_node_matrix(driver_index, (short)index)->position));
	return nearest / vr_board->metre;
}

/* the canopy up, by blows or by the hand */
static void vr_board_open(
	char const *how)
{
	struct unit_datum *vehicle = unit_get(vr_board->vehicle_index);

	vr_board->open = TRUE;
	if (vr_board_asks())
		network_vr_board_send(vr_board->unit_index, _network_vr_board_open, vr_board->vehicle_index, 0, vr_board->count, NULL);
	else
		unit_open(vr_board->vehicle_index);
	vr_board_sound("sound\\sfx\\impulse\\impacts\\metalhit", &vehicle->object.bounding_sphere_center, 1.0f);
	platform_log("vr board: its canopy is %s", how);
}

/* the driver out of the seat: `alive`, by the game's own way out of one; and
off, thrown that way over the vehicle's own speed */
static void vr_board_off(
	long driver_index,
	boolean alive)
{
	struct unit_datum *vehicle = unit_get(vr_board->vehicle_index);
	struct unit_datum *driver = unit_try_and_get(driver_index);
	real speed = PIN(vr_board->throw_speed, VR_BOARD_THROW, VR_BOARD_THROW_MOST) * VR_BOARD_SPEED;
	real_vector3d way = vr_board->throw_way;
	real_point3d place;

	if (!driver)
		return;
	matrix4x3_transform_point(object_get_node_matrix(vr_board->vehicle_index, 0), &vr_board->sat, &place);
	if (alive)
	{
		ai_handle_exit_vehicle(driver_index, vr_board->vehicle_index);
		unit_exit_seat_end(driver_index);
	}
	if (driver->object.parent_object_index != NONE)
		return;
	vr_board_part(1, driver_index, vr_board->vehicle_index);
	way.k = 0.0f;
	if (!(normalize3d(&way) > 0.0f))
		scale_vector3d(&object_get_node_matrix(vr_board->vehicle_index, 0)->left, -vr_board->side, &way);
	/* (from where they sat: the game's exit has them two metres to the right of
	a Banshee, on the player's own side, to be thrown back into its hull) */
	point_from_line3d(&place, &way, 0.5f * vr_board->metre, &place);
	place.z -= 0.5f * vr_board->metre;
	object_set_position(driver_index, &place, NULL, NULL);
	driver->object.translational_velocity.i = vehicle->object.translational_velocity.i + way.i * speed;
	driver->object.translational_velocity.j = vehicle->object.translational_velocity.j + way.j * speed;
	driver->object.translational_velocity.k = vehicle->object.translational_velocity.k + VR_BOARD_THROW_UP * VR_BOARD_SPEED;
	if (driver->object.type == _object_type_biped)
		SET_FLAG(((struct biped_datum *)driver)->biped.flags, _biped_airborne_bit, TRUE);
	platform_log("vr board: the driver %08lx is off, %s, at %.1f m/s", driver_index, alive ? "alive" : "dead",
		speed / VR_BOARD_SPEED);
}

/* the player in the driver's seat: the first that takes them, as the game has
the action choose it. FALSE: none does */
static boolean vr_board_sits(
	void)
{
	long vehicle_index = vr_board->vehicle_index;
	struct unit_definition const *definition = unit_definition_get(unit_get(vehicle_index)->definition_index);
	short seat_index;

	for (seat_index = 0; seat_index < definition->unit.seats.count; seat_index++)
	{
		struct unit_seat const *seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat_index, struct unit_seat);

		if (!TEST_FLAG(seat->flags, _unit_seat_driver_bit) ||
			!unit_can_enter_seat(vr_board->unit_index, vehicle_index, seat_index, NULL))
		{
			continue;
		}
		vr_board_forget();
		if (!unit_enter_seat(vr_board->unit_index, vehicle_index, seat_index))
		{
			vr_board->vehicle_index = vehicle_index;
			return FALSE;
		}
		platform_log("vr board: the player has the vehicle %08lx, seat %d", vehicle_index, (int)seat_index);
		network_vr_board_tell(vr_board->unit_index, _network_vr_board_seat, vehicle_index, seat_index, vr_board->count);
		vr_board->told_index = NONE;
		return TRUE;
	}
	return FALSE;
}

/* the hand has gone `moved` (in the vehicle's root node) from where it took hold
of the driver: toward him, as a fist does, and not as one that pulls */
static boolean vr_board_jabs(
	struct vr_board_hands const *hands,
	real_vector3d const *moved)
{
	struct object_datum const *driver = object_try_and_get(vr_board->driver_index);
	real_vector3d way, at;
	real gone;

	if (!driver)
		return FALSE;
	matrix4x3_transform_vector(object_get_node_matrix(vr_board->vehicle_index, 0), moved, &way);
	vector_from_points3d(&hands->eyes, &driver->object.bounding_sphere_center, &at);
	gone = magnitude3d(&way);
	return gone > VR_BOARD_JAB * vr_board->metre && normalize3d(&at) > 0.0f &&
		dot_product3d(&way, &at) > VR_BOARD_JAB_AT * gone;
}

/* the hand of a player who rides: what it holds, and what it does to that */
static void vr_board_hand_rides(
	struct vr_board_hands const *hands,
	int index)
{
	real_matrix4x3 const *root = object_get_node_matrix(vr_board->vehicle_index, 0);
	real_point3d const *palm = &hands->hand[index].palm;
	boolean closes = hands->hand[index].closed && !vr_board->hand[index].closed;
	real_point3d local;
	real_vector3d moved, way;

	matrix4x3_inverse_transform_point(root, palm, &local);
	if (!hands->hand[index].closed || !hands->hand[index].empty)
	{
		if (vr_board->hand[index].holds != _vr_board_nothing)
			vr_board->hand[index].opened = 0.0f;
		vr_board->hand[index].holds = _vr_board_nothing;
		vr_board->hand[index].opened += hands->seconds;
		vr_board->hand[index].was = local;
		return;
	}
	if (closes)
	{
		vr_board->hand[index].holds = _vr_board_nothing;
		if (vr_board->hand[index].near_driver)
			vr_board->hand[index].holds = _vr_board_driver;
		else if (vr_board->hand[index].near_hull)
			vr_board->hand[index].holds = vr_board->open ? _vr_board_hull : _vr_board_canopy;
		vr_board->hand[index].from = vr_board->hand[index].was = local;
		vr_board->hand[index].fastest = vr_board->hand[index].held = 0.0f;
		if (vr_board->hand[index].holds != _vr_board_nothing)
			vr_haptic(index, vr_board->hand[index].holds == _vr_board_driver ? 0.8f : 0.4f, 0.05f);
	}
	if (vr_board->hand[index].holds == _vr_board_nothing)
		return;
	vr_board->hand[index].held += hands->seconds;
	if (hands->seconds > 0.0f)
	{
		vr_board->hand[index].fastest = MAX(vr_board->hand[index].fastest,
			distance3d(&local, &vr_board->hand[index].was) / (vr_board->metre * hands->seconds));
	}
	vr_board->hand[index].was = local;
	vector_from_points3d(&vr_board->hand[index].from, &local, &moved);
	if (vr_board->hand[index].holds == _vr_board_driver && vr_board_jabs(hands, &moved))
	{
		vr_board->hand[index].holds = _vr_board_nothing;
		return;
	}
	if (vr_board->hand[index].fastest < VR_BOARD_PULL_SPEED)
		return;
	if (vr_board->hand[index].holds == _vr_board_canopy && moved.k > VR_BOARD_PULL * vr_board->metre)
	{
		vr_board->hand[index].holds = _vr_board_hull;
		vr_haptic(index, 1.0f, 0.12f);
		if (!vr_board->open)
			vr_board_open("torn open");
	}
	else if (vr_board->hand[index].holds == _vr_board_driver && magnitude3d(&moved) > VR_BOARD_PULL * vr_board->metre)
	{
		matrix4x3_transform_vector(root, &moved, &way);
		vr_board->hand[index].holds = _vr_board_nothing;
		vr_board->thrown = TRUE;
		vr_board->throw_way = way;
		vr_board->throw_speed = VR_BOARD_THROW + vr_board->hand[index].fastest;
		vr_haptic(index, 1.0f, 0.15f);
	}
}

/* both hands that held on have opened together */
static boolean vr_board_opened(
	void)
{
	real least = MIN(vr_board->hand[0].opened, vr_board->hand[1].opened);
	real most = MAX(vr_board->hand[0].opened, vr_board->hand[1].opened);

	if (vr_board->hand[0].holds == _vr_board_hull && vr_board->hand[1].holds == _vr_board_hull)
	{
		vr_board->both = MIN(vr_board->hand[0].held, vr_board->hand[1].held) > VR_BOARD_HELD;
		return FALSE;
	}
	/* (one has opened before the other: that one fights) */
	if (vr_board->hand[0].holds != _vr_board_nothing || vr_board->hand[1].holds != _vr_board_nothing)
	{
		if (MAX(vr_board->hand[0].holds == _vr_board_nothing ? vr_board->hand[0].opened : 0.0f,
			vr_board->hand[1].holds == _vr_board_nothing ? vr_board->hand[1].opened : 0.0f) > VR_BOARD_TOGETHER)
		{
			vr_board->both = FALSE;
		}
		return FALSE;
	}
	if (!vr_board->both || least < VR_BOARD_OPEN)
		return FALSE;
	vr_board->both = FALSE;
	return most - least < VR_BOARD_TOGETHER;
}

/* a hook holds something else than what they ride. One that a hand shot into
that, or into who sits on it (a fist clenched as it strikes closes the trigger
too), comes back */
static boolean vr_board_hooked_elsewhere(
	void)
{
	boolean here = FALSE, level = FALSE;
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		long object_index = vr_hook_holds(hand);
		struct object_datum const *object = object_index == NONE ? NULL : object_try_and_get(object_index);

		level = level || vr_hook_holds_level(hand);
		if (!object)
			continue;
		if (object_index != vr_board->vehicle_index && object->object.parent_object_index != vr_board->vehicle_index)
			return TRUE;
		here = TRUE;
	}
	if (here)
		vr_hook_release();
	vr_board->hooked = level && !here ? vr_board->hooked + 1 : 0;
	return vr_board->hooked > VR_BOARD_HOOKED_TICKS;
}

/* ---------- code */

int vr_board_allowed(
	void)
{
	return vr_active() && config_boolean("vr.board_foes") &&
		(vr_render_alone() || vr_rules_active()) && player_input_enabled() && !cinematic_in_progress();
}

void vr_board_reset(
	void)
{
	short index;

	for (index = 0; index < NUMBEROF(vr_boards); index++)
	{
		vr_board = &vr_boards[index];
		vr_board_clear();
	}
	vr_board = vr_board_own;
}

int vr_render_board_hold(
	int hand)
{
	return vr_board_own->hand[hand].near_hull || vr_board_own->hand[hand].near_driver ||
		vr_board_own->hand[hand].holds != _vr_board_nothing;
}

int vr_render_board_pull(
	int hand)
{
	return vr_board_own->hand[hand].holds == _vr_board_driver;
}

void vr_board_frame(
	struct vr_board_hands const *hands)
{
	int index;

	vr_board = vr_board_own;
	vr_board_reverted();
	/* (none in a film: the tick ends the ride) */
	if (hands->unit_index != NONE && vr_board->unit_index != hands->unit_index)
	{
		byte count = vr_board->count;

		vr_board_clear();
		vr_board->count = count;
		vr_board->unit_index = hands->unit_index;
		vr_board->time = game_time_get();
	}
	vr_board->metre = hands->metre;
	for (index = 0; index < VR_HAND_COUNT; index++)
		vr_board->hand[index].near_hull = vr_board->hand[index].near_driver = FALSE;
	if (hands->unit_index != NONE && vr_board_biped() && vr_board_allowed())
	{
		if (vr_board->vehicle_index != NONE && vr_board_vehicle(vr_board->vehicle_index))
		{
			long driver_index = vr_board_driver(unit_get(vr_board->vehicle_index));

			for (index = 0; index < VR_HAND_COUNT; index++)
			{
				if (hands->hand[index].empty)
				{
					vr_board->hand[index].near_driver = driver_index != NONE && vr_board->open &&
						vr_board_from_driver(driver_index, &hands->hand[index].palm) < VR_BOARD_BODY;
					vr_board->hand[index].near_hull = vr_board_touches(vr_board->vehicle_index, &hands->eyes,
						&hands->hand[index].palm);
				}
				vr_board_hand_rides(hands, index);
			}
			if (vr_board_opened())
				vr_board_let_go("both hands opened", FALSE);
		}
		else if (vr_board->vehicle_index == NONE && vr_board->again <= 0)
		{
			struct object_iterator iterator;
			struct object_datum *object;

			object_iterator_new(&iterator, _object_mask_vehicle, 0);
			while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
			{
				if (distance3d(&object->object.bounding_sphere_center, &hands->eyes) >
					object->object.bounding_sphere_radius + 1.5f * hands->metre || !vr_board_takes(iterator.index))
				{
					continue;
				}
				for (index = 0; index < VR_HAND_COUNT; index++)
				{
					real_point3d chest = vr_board_biped()->object.position;

					if (!hands->hand[index].empty || !vr_board_touches(iterator.index, &hands->eyes, &hands->hand[index].palm))
						continue;
					vr_board->hand[index].near_hull = TRUE;
					chest.z += VR_BOARD_CHEST;
					if (hands->hand[index].closed && !vr_board->hand[index].closed &&
						vr_board_mount(iterator.index, &chest, index == VR_HAND_LEFT ? "left hand" : "right hand"))
					{
						vr_board->hand[index].holds = _vr_board_hull;
						vr_board->hand[index].held = 0.0f;
						break;
					}
				}
				if (vr_board->vehicle_index != NONE)
					break;
			}
		}
	}
	for (index = 0; index < VR_HAND_COUNT; index++)
		vr_board->hand[index].closed = hands->hand[index].closed;
}

/* the driver, beaten or thrown off, and the player in the empty seat */
static void vr_board_fights(
	struct unit_datum *vehicle)
{
	long driver_index = vr_board_driver(vehicle);

	vr_board_sees_driver(driver_index);
	/* (another player who rode it too has the seat) */
	if (driver_index != NONE && !vr_board_foe(driver_index))
	{
		vr_board_let_go("a friend drives it", FALSE);
		return;
	}
	if (driver_index != NONE && driver_index == vr_board->driver_index)
	{
		struct unit_datum const *driver = unit_get(driver_index);
		/* (another's waits for them to come to their place: this machine's copy may be on the way yet) */
		boolean off = vr_board->thrown && (vr_board == vr_board_own || vr_board->reached);

		if (vr_board->struck && !off)
		{
			/* (his shield gone, or none to go, a blow has him off) */
			off = driver->object.shield_vitality <= 0.0f || vr_board->driver_blows >= VR_BOARD_DRIVER_BLOWS;
			platform_log("vr board: %.1f blows on the driver, shield %.2f, body %.2f", vr_board->driver_blows,
				driver->object.shield_vitality, driver->object.body_vitality);
		}
		vr_board->struck = FALSE;
		if (!off)
			return;
		vr_board_off(driver_index, TRUE);
	}
	else if (vr_board->driver_index != NONE)
	{
		/* (dead of a blow: the game has them out; or gone by themselves) */
		if (vr_board->struck)
			vr_board_off(vr_board->driver_index, FALSE);
		vr_board->struck = FALSE;
	}
	vr_board->thrown = FALSE;
	vr_board->driver_index = vr_board_driver(vehicle);
	if (vr_board->driver_index == NONE && !vr_board_sits())
		vr_board_let_go("no seat to take", FALSE);
}

/* (a client's own player) all that is the host's to do: what the hands did is
told, and what a blow did comes of the blow (network_vr_blow.c) */
static void vr_board_waits(
	struct unit_datum const *vehicle)
{
	long driver_index = vr_board_driver(vehicle);

	if (driver_index != NONE && !vr_board_foe(driver_index))
	{
		vr_board_let_go("a friend drives it", FALSE);
		return;
	}
	if (vr_board->thrown && driver_index != NONE)
	{
		real_vector3d way = vr_board->throw_way;

		if (normalize3d(&way) > 0.0f)
		{
			scale_vector3d(&way, PIN(vr_board->throw_speed, VR_BOARD_THROW, VR_BOARD_THROW_MOST) * VR_BOARD_SPEED, &way);
			network_vr_board_send(vr_board->unit_index, _network_vr_board_throw, vr_board->vehicle_index, 0, vr_board->count, &way);
		}
	}
	vr_board->thrown = vr_board->struck = FALSE;
	vr_board->empty = driver_index == NONE ? vr_board->empty + 1 : 0;
	if (driver_index != NONE)
		vr_board->driver_index = driver_index;
	if (!vr_board->known && vr_board->ticks > VR_BOARD_KNOWN_TICKS)
		vr_board_let_go("the host has the player on nothing", FALSE);
	else if (vr_board->empty > VR_BOARD_EMPTY_TICKS)
		vr_board_let_go("no seat to take", FALSE);
}

static void vr_board_ages(
	void)
{
	vr_board_parted();
	if (vr_board->again > 0)
		vr_board->again--;
	if (vr_board->settles > 0)
		vr_board->settles--;
}

/* another machine's player's ride: here it only holds them; the host's fights */
static void vr_board_tick_theirs(
	void)
{
	struct biped_datum *biped = vr_board_biped();
	struct unit_datum *vehicle;

	vr_board_ages();
	if (!biped)
	{
		vr_board_forget();
		vr_board->leaves = FALSE;
		return;
	}
	if (vr_board->vehicle_index == NONE)
		return;
	vehicle = vr_board_vehicle(vr_board->vehicle_index);
	if (network_game_distributed_client())
	{
		if (vehicle)
			biped_riding_clear(biped);
		else
			vr_board_forget();
	}
	else if (cinematic_in_progress())
		vr_board_let_go("the game goes on without the player", FALSE);
	else if (!vehicle)
		vr_board_let_go("it is no more", TRUE);
	else if (vehicle->object.up.k < VR_BOARD_OVER)
		vr_board_let_go("it turned over", FALSE);
	else
	{
		vr_board->ticks++;
		biped_riding_clear(biped);
		vr_board_fights(vehicle);
	}
}

static void vr_board_tick_own(
	void)
{
	struct biped_datum *biped;
	struct unit_datum *vehicle;
	boolean jump;
	int hand;

	vr_board_ages();
	biped = vr_board_biped();
	jump = biped && TEST_FLAG(biped->unit.control_flags, _unit_control_jump_bit);
	if (!biped || !vr_board_allowed())
	{
		/* (a film: off as from any ride; a seat or a death: no more of it) */
		if (biped && vr_board->vehicle_index != NONE)
			vr_board_let_go("the game goes on without the player", FALSE);
		vr_board_forget();
		vr_board->leaves = vr_board->leaves && biped;
		/* (nor do the eyes come from the ride's place once the film is over) */
		if (cinematic_in_progress())
		{
			vr_board->seen = FALSE;
			vr_board->glide = 0.0f;
		}
		vr_board->jump_was = jump;
		return;
	}
	if (vr_board->vehicle_index == NONE)
	{
		real_point3d chest = biped->object.position;

		chest.z += VR_BOARD_CHEST;
		for (hand = 0; hand < VR_HAND_COUNT && vr_board->vehicle_index == NONE; hand++)
		{
			long object_index = vr_hook_holds(hand);
			struct object_datum const *object = object_index == NONE ? NULL : object_try_and_get(object_index);

			/* (its driver, or what else sits on it) */
			if (object && object->object.parent_object_index != NONE)
				object_index = object->object.parent_object_index;
			if (object && vr_board->metre > 0.0f && (vr_board->again <= 0 || object_index != vr_board->left_index))
				vr_board_mount(object_index, &chest, "hook");
		}
		vr_board->jump_was = jump;
		return;
	}
	vr_board->ticks++;
	vehicle = vr_board_vehicle(vr_board->vehicle_index);
	if (!vehicle)
		vr_board_let_go("it is no more", TRUE);
	else if (vehicle->object.up.k < VR_BOARD_OVER)
		vr_board_let_go("it turned over", FALSE);
	else if (jump && !vr_board->jump_was)
		vr_board_let_go("a leap", TRUE);
	else if (vr_board_hooked_elsewhere())
		vr_board_let_go("a hook holds elsewhere", FALSE);
	vr_board->jump_was = jump;
	if (vr_board->vehicle_index == NONE)
		return;
	/* (no rider's carry of the engine's: this is the ride's) */
	biped_riding_clear(biped);
	if (vr_board_asks())
		vr_board_waits(vehicle);
	else
		vr_board_fights(vehicle);
}

/* (the host) every client is told of the ride at hand */
static void vr_board_tells_on(
	void)
{
	network_vr_board_tell(vr_board->unit_index, _network_vr_board_on, vr_board->vehicle_index, vr_board->side > 0.0f,
		vr_board->count);
	vr_board->told_index = vr_board->vehicle_index;
}

void vr_board_tick(
	void)
{
	short index;

	vr_board = vr_board_own;
	vr_board_reverted();
	vr_board_tick_own();
	for (index = 1; index < NUMBEROF(vr_boards); index++)
	{
		vr_board = &vr_boards[index];
		if (vr_board->unit_index != NONE)
			vr_board_tick_theirs();
	}
	/* (the host) who rides what, told as it changes, and now and then to who
	joined since */
	for (index = 0; index < NUMBEROF(vr_boards) && game_connection() == _game_connection_network_server; index++)
	{
		vr_board = &vr_boards[index];
		if (vr_board->told_index == vr_board->vehicle_index &&
			(vr_board->vehicle_index == NONE || vr_board->ticks % VR_BOARD_TELLS != 0))
		{
			continue;
		}
		if (vr_board->vehicle_index != NONE)
			vr_board_tells_on();
		else
		{
			network_vr_board_tell(vr_board->unit_index, _network_vr_board_off, vr_board->told_index, 0, vr_board->count);
			vr_board->told_index = NONE;
		}
	}
	vr_board = vr_board_own;
}

int vr_board_rides(
	long unit_index,
	long vehicle_index)
{
	struct vr_board_ride const *ride = vr_board_of(unit_index);

	return ride && ride->vehicle_index != NONE && (vehicle_index == NONE || vehicle_index == ride->vehicle_index);
}

int vr_board_settles(
	long unit_index)
{
	struct vr_board_ride const *ride = vr_board_of(unit_index);

	return ride && (ride->vehicle_index != NONE || ride->settles > 0);
}

int vr_board_anyone(
	void)
{
	short index;

	for (index = 0; index < NUMBEROF(vr_boards); index++)
	{
		if (vr_boards[index].unit_index != NONE && vr_boards[index].vehicle_index != NONE)
			return TRUE;
	}
	return FALSE;
}

/* the player hangs on a rope from that vehicle, or from who is in it: it brings
them on, and does not run them over (a Banshee's wing meets them before its
flank is in reach) */
static boolean vr_board_roped(
	long biped_index,
	long vehicle_index)
{
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		long object_index = biped_index == vr_board_own->unit_index ? vr_hook_holds(hand) :
			network_vr_hook_held(biped_index, (short)hand);
		struct object_datum const *object = object_index == NONE ? NULL : object_try_and_get(object_index);

		if (object && (object_index == vehicle_index || object->object.parent_object_index == vehicle_index))
			return TRUE;
	}
	return FALSE;
}

int vr_board_apart(
	long biped_index,
	long vehicle_index)
{
	short index, which;

	if (vr_board_rides(biped_index, vehicle_index) || vr_board_roped(biped_index, vehicle_index))
		return TRUE;
	for (index = 0; index < NUMBEROF(vr_boards); index++)
	{
		for (which = 0; which < 2; which++)
		{
			if (vr_boards[index].apart[which].ticks > 0 && biped_index == vr_boards[index].apart[which].biped_index &&
				vehicle_index == vr_boards[index].apart[which].vehicle_index)
			{
				return TRUE;
			}
		}
	}
	return FALSE;
}

int vr_board_riding(
	void)
{
	return vr_board->vehicle_index != NONE;
}

int vr_board_target(
	long unit_index,
	long object_index)
{
	struct object_datum const *object = object_try_and_get(object_index);
	struct object_datum const *vehicle;

	if (unit_index == NONE || unit_index != vr_board->unit_index || !object || object->object.type != _object_type_biped ||
		object->object.parent_object_index == NONE || !vr_board_allowed())
	{
		return FALSE;
	}
	vehicle = object_try_and_get(object->object.parent_object_index);
	return vehicle && vehicle->object.type == _object_type_vehicle &&
		game_team_is_enemy(object_get(unit_index)->object.owner_team_index, object->object.owner_team_index);
}

/* what a hand meets of the vehicle that the player rides, once it is open: the
driver, before or behind its hull, if it goes that far. Else TRUE: the hull,
which takes no more blows (a swing at the driver would be spent on it) */
int vr_board_meets(
	long unit_index,
	real_point3d const *point,
	real_vector3d const *vector,
	struct collision_result *collision)
{
	struct collision_model_instance instance;
	struct collision_model_test_vector_result result;

	if (vr_board->vehicle_index == NONE || !vr_board->open || collision->type != _collision_result_object ||
		collision->object_index != vr_board->vehicle_index || !vr_board_rides(unit_index, NONE) ||
		!vr_board_target(unit_index, vr_board->driver_index) ||
		object_get(vr_board->driver_index)->object.parent_object_index != vr_board->vehicle_index)
	{
		return FALSE;
	}
	if (collision_model_instance_new(&instance, vr_board->driver_index) &&
		collision_model_test_vector(&instance, _collision_test_for_projectiles_flags & VR_BOARD_SURFACES, point, vector,
			&result) &&
		result.bsp_result.t <= 1.0f)
	{
		collision->t = result.bsp_result.t;
		point_from_line3d(point, vector, collision->t, &collision->point);
		collision->object_index = vr_board->driver_index;
		collision->material_type = (short)collision_model_get_material_type(instance.model, result.bsp_result.material_index);
		collision->region_index = result.region_index;
		collision->node_index = result.node_index;
		return FALSE;
	}
	return TRUE;
}

void vr_board_struck(
	long unit_index,
	long object_index,
	real strength)
{
	struct vr_board_ride *ride = vr_board_of(unit_index);

	if (!ride || !vr_board_rides(unit_index, NONE) || object_index == NONE)
		return;
	vr_board = ride;
	if (object_index == vr_board->driver_index)
	{
		struct object_datum const *driver = object_try_and_get(object_index);

		vr_board->driver_blows += strength;
		vr_board->struck = TRUE;
		if (driver)
			vector_from_points3d(&object_get(unit_index)->object.bounding_sphere_center,
				&driver->object.bounding_sphere_center, &vr_board->throw_way);
		vr_board->throw_speed = VR_BOARD_THROW * strength;
	}
	/* (another machine's player's canopy opens by that machine's word) */
	else if (object_index == vr_board->vehicle_index && !vr_board->open && vr_board == vr_board_own)
	{
		vr_board->canopy_blows += strength;
		platform_log("vr board: %.1f blows on its canopy", vr_board->canopy_blows);
		if (vr_board->canopy_blows >= VR_BOARD_CANOPY_BLOWS)
			vr_board_open("beaten open");
	}
	vr_board = vr_board_own;
}

static void vr_board_steered(
	struct vr_board_ride *ride)
{
	struct unit_datum *vehicle;
	real_vector3d *facing;
	real yaw, turn, steep, level;

	vehicle = unit_get(ride->vehicle_index);
	facing = &vehicle->unit.desired_facing_vector;
	steep = PIN(facing->k, -VR_BOARD_STEEP, VR_BOARD_STEEP);
	yaw = facing->i * facing->i + facing->j * facing->j > 1e-6f ? (real)atan2(facing->j, facing->i) : ride->course;
	turn = yaw - ride->course;
	while (turn > _pi)
		turn -= 2.0f * _pi;
	while (turn < -_pi)
		turn += 2.0f * _pi;
	ride->course += PIN(turn, -VR_BOARD_TURN, VR_BOARD_TURN);
	level = square_root(1.0f - steep * steep);
	facing->i = (real)cos(ride->course) * level;
	facing->j = (real)sin(ride->course) * level;
	facing->k = steep;
	scale_vector3d(&vehicle->unit.throttle, VR_BOARD_THROTTLE, &vehicle->unit.throttle);
}

void vr_board_steers(
	long vehicle_index)
{
	short index;

	/* (once, whoever rides it) */
	for (index = 0; index < NUMBEROF(vr_boards); index++)
	{
		if (vr_boards[index].unit_index != NONE && vr_boards[index].vehicle_index == vehicle_index && vehicle_index != NONE)
		{
			vr_board_steered(&vr_boards[index]);
			return;
		}
	}
}

void vr_board_biped_prepare(
	struct biped_physics *physics)
{
	struct vr_board_ride const *ride = vr_board_of(physics->biped_index);

	if (!ride || (ride->vehicle_index == NONE && !ride->leaves))
		return;
	SET_FLAG(physics->in_flags, _biped_physics_in_airborne_bit, TRUE);
	SET_FLAG(physics->in_flags, _biped_physics_in_slipping_bit, FALSE);
	physics->existing_support_surface_index = NONE;
}

unsigned long vr_board_biped_pull(
	struct biped_physics *physics,
	unsigned long flags)
{
	struct vr_board_ride *ride = vr_board_of(physics->biped_index);
	struct unit_datum const *vehicle;
	real_vector3d to;
	real_point3d hips;
	real far;
	short index;

	/* (nor does its hull stop the driver, whom it lay around) */
	for (index = 0; index < NUMBEROF(vr_boards); index++)
	{
		if (vr_boards[index].apart[1].ticks > 0 && physics->biped_index == vr_boards[index].apart[1].biped_index)
			flags &= ~(FLAG(_collision_test_objects_vehicles_bit));
	}
	if (!ride)
		return flags;
	if (ride->leaves)
	{
		ride->leaves = FALSE;
		physics->new_velocity = ride->leaves_at;
		return flags & ~(FLAG(_collision_test_objects_vehicles_bit));
	}
	/* (through the hull that they were on) */
	if (ride->apart[0].ticks > 0)
		flags &= ~(FLAG(_collision_test_objects_vehicles_bit));
	if (ride->vehicle_index == NONE || !(vehicle = vr_board_vehicle(ride->vehicle_index)) ||
		!vr_board_point_of(ride, &ride->place->hips, &hips))
	{
		return flags;
	}
	/* (the feet so far under the hips that the legs fold) */
	ride->wanted = hips;
	ride->wanted.z += physics->width - 0.6f * ride->metre;
	vector_from_points3d(&physics->position, &ride->wanted, &to);
	subtract_vectors3d(&to, &vehicle->object.translational_velocity, &to);
	far = magnitude3d(&to);
	if (far > VR_BOARD_COMES * VR_BOARD_SPEED)
		scale_vector3d(&to, VR_BOARD_COMES * VR_BOARD_SPEED / far, &to);
	add_vectors3d(&to, &vehicle->object.translational_velocity, &physics->new_velocity);
	return flags & (FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_try_to_keep_location_valid_bit));
}

void vr_board_biped_land(
	struct biped_physics *physics)
{
	struct vr_board_ride *ride = vr_board_of(physics->biped_index);
	struct unit_datum const *vehicle;

	if (!ride || ride->vehicle_index == NONE || !(vehicle = vr_board_vehicle(ride->vehicle_index)))
		return;
	physics->landing_velocity = 0.0f;
	SET_FLAG(physics->out_flags, _biped_physics_out_airborne_bit, TRUE);
	physics->new_velocity = ride->carried = vehicle->object.translational_velocity;
	if (distance3d(&physics->new_position, &ride->wanted) < VR_BOARD_SWEPT * ride->metre)
	{
		ride->swept = 0;
		ride->ticks = MAX(ride->ticks, VR_BOARD_COMING_TICKS);
		ride->reached = TRUE;
	}
	/* (another machine's: that says so) */
	else if (ride->ticks >= VR_BOARD_COMING_TICKS && ride == vr_board_own && ++ride->swept >= VR_BOARD_SWEPT_TICKS)
		vr_board_let_go("swept off by a wall", FALSE);
}

boolean vr_board_view(
	real_point3d const *base,
	real seconds,
	real_point3d *eyes,
	real *turned)
{
	boolean rides = vr_board->vehicle_index != NONE && vr_board_vehicle(vr_board->vehicle_index) && vr_board_biped() &&
		vr_board_point(&vr_board->place->eyes, eyes);
	real left;

	*turned = 0.0f;
	if (!rides)
	{
		*eyes = *base;
		if (!vr_board->seen && vr_board->glide <= 0.0f)
			return FALSE;
		if (!vr_board_biped())
		{
			vr_board->seen = FALSE;
			vr_board->glide = 0.0f;
			return FALSE;
		}
	}
	if (rides != vr_board->seen)
	{
		/* (from where the eyes were: on foot, or on the vehicle) */
		vector_from_points3d(eyes, rides ? base : &vr_board->eyes, &vr_board->from);
		vr_board->glide_whole = vr_board->glide = PIN(magnitude3d(&vr_board->from) / (vr_board->metre * VR_BOARD_GLIDE),
			VR_BOARD_GLIDE_LEAST, VR_BOARD_GLIDE_MOST);
		vr_board->give = vr_board->giving = vr_board->rise = vr_board->owed = 0.0f;
	}
	if (rides)
	{
		real_matrix4x3 const *root = object_get_node_matrix(vr_board->vehicle_index, 0);
		real yaw = (real)atan2(root->forward.j, root->forward.i);

		if (vr_board->seen && seconds > 0.0f)
		{
			real rise = (eyes->z - vr_board->height) / seconds, turn = yaw - vr_board->yaw;
			real most = VR_BOARD_LEGS_GIVE * vr_board->metre;

			while (turn > _pi)
				turn -= 2.0f * _pi;
			while (turn < -_pi)
				turn += 2.0f * _pi;
			/* (no faster than the eyes take, a hull knocked about) */
			vr_board->owed += turn;
			*turned = PIN(vr_board->owed, -VR_BOARD_VIEW_TURN * seconds, VR_BOARD_VIEW_TURN * seconds);
			vr_board->owed -= *turned;
			/* (what it gains upward of a sudden the legs give, and win back) */
			vr_board->giving -= rise - vr_board->rise;
			vr_board->giving -= (2.0f * VR_BOARD_LEGS * vr_board->giving + VR_BOARD_LEGS * VR_BOARD_LEGS * vr_board->give) *
				MIN(seconds, 0.03f);
			vr_board->give = PIN(vr_board->give + vr_board->giving * seconds, -most, most);
			vr_board->rise = rise;
		}
		vr_board->yaw = yaw;
		vr_board->height = eyes->z;
		eyes->z += vr_board->give;
	}
	vr_board->seen = rides;
	if (vr_board->glide > 0.0f)
	{
		vr_board->glide = MAX(vr_board->glide - seconds, 0.0f);
		left = vr_board->glide / vr_board->glide_whole;
		left = left * left * (3.0f - 2.0f * left);
		point_from_line3d(eyes, &vr_board->from, left, eyes);
	}
	vr_board->eyes = *eyes;
	return TRUE;
}

int vr_board_legs(
	long unit_index,
	float hips[3],
	float feet[2][3],
	float knees[2][3],
	float forward[3])
{
	struct vr_board_ride const *ride = vr_board_of(unit_index);
	real_matrix4x3 const *root;
	short foot;

	if (!ride || ride->vehicle_index == NONE || !vr_board_vehicle(ride->vehicle_index) ||
		!vr_board_point_of(ride, &ride->place->hips, (real_point3d *)hips))
	{
		return FALSE;
	}
	root = object_get_node_matrix(ride->vehicle_index, 0);
	*(real_vector3d *)forward = root->forward;
	for (foot = 0; foot < 2; foot++)
	{
		/* (the outer foot is the left one's on the left side) */
		short side = ride->side > 0.0f ? foot : 1 - foot;
		real_vector3d knee = ride->place->knees[foot];

		knee.j *= ride->side;
		vr_board_point_of(ride, &ride->place->feet[foot], (real_point3d *)feet[side]);
		matrix4x3_transform_vector(root, &knee, (real_vector3d *)knees[side]);
	}
	return TRUE;
}

/* ---------- code: other machines' players */

boolean vr_board_guest(
	short player_index,
	long unit_index,
	struct network_vr_board const *word)
{
	boolean taken = FALSE;

	vr_board = &vr_boards[player_index + 1];
	if (vr_board->unit_index != unit_index)
	{
		vr_board_clear();
		vr_board->unit_index = unit_index;
	}
	if (word->what == _network_vr_board_on)
	{
		struct biped_datum const *biped = vr_board_biped();
		real_point3d chest;

		vr_board_forget();
		/* (the host's own setting is its server's) */
		if (biped && !cinematic_in_progress() && config_boolean("vr.board_foes"))
		{
			chest = biped->object.position;
			chest.z += VR_BOARD_CHEST;
			vr_board->metre = VR_BOARD_METRE;
			vr_board->side = word->value ? 1.0f : -1.0f;
			taken = vr_board_mount(word->vehicle_index, &chest, "word of their machine");
		}
		/* (at once: it may be over by the tick. Not taken, the tick tells of the
		end of the one before) */
		if (taken)
		{
			vr_board->count = word->count;
			vr_board_tells_on();
		}
	}
	else if (vr_board->vehicle_index != NONE && vr_board->vehicle_index == word->vehicle_index &&
		vr_board->count == word->count)
	{
		struct unit_datum const *vehicle = vr_board_vehicle(vr_board->vehicle_index);
		real_vector3d over;
		real most = VR_BOARD_OFF_MOST * VR_BOARD_SPEED;

		taken = TRUE;
		switch (word->what)
		{
		case _network_vr_board_open:
			if (vehicle && !vr_board->open)
				vr_board_open("open by their hand");
			break;
		case _network_vr_board_throw:
			vr_board->thrown = vr_board->open;
			vr_board->throw_way = word->way;
			vr_board->throw_speed = magnitude3d(&word->way) / VR_BOARD_SPEED;
			break;
		case _network_vr_board_off:
			if (vehicle)
			{
				vr_board->carried = vehicle->object.translational_velocity;
				subtract_vectors3d(&word->way, &vr_board->carried, &over);
				if (magnitude_squared3d(&over) <= most * most)
					vr_board->carried = word->way;
			}
			vr_board_let_go("their machine's word", FALSE);
			break;
		default:
			taken = FALSE;
			break;
		}
	}
	vr_board = vr_board_own;
	return taken;
}

void vr_board_told(
	short player_index,
	long unit_index,
	boolean own,
	struct network_vr_board const *word)
{
	vr_board = own ? vr_board_own : &vr_boards[player_index + 1];
	if (own)
	{
		if (vr_board->unit_index == unit_index && vr_board->vehicle_index == word->vehicle_index &&
			vr_board->vehicle_index != NONE && vr_board->count == word->count)
		{
			if (word->what == _network_vr_board_on)
				vr_board->known = TRUE;
			else if (word->what == _network_vr_board_seat)
			{
				vr_board_forget();
				network_objects_set_seat(unit_index, word->vehicle_index, word->value);
			}
			else
				vr_board_let_go("the host's word", FALSE);
		}
		/* (a ride that the host still has, its end lost) */
		else if (word->what == _network_vr_board_on)
			network_vr_board_send(unit_index, _network_vr_board_off, word->vehicle_index, 0, word->count, NULL);
	}
	/* (told again) */
	else if (word->what != _network_vr_board_on || vr_board->unit_index != unit_index ||
		vr_board->vehicle_index != word->vehicle_index || vr_board->count != word->count)
	{
		vr_board_clear();
		vr_board->unit_index = unit_index;
		if (word->what == _network_vr_board_on && vr_board_vehicle(word->vehicle_index) &&
			(vr_board->place = vr_board_place_get(vr_board_vehicle(word->vehicle_index))) != NULL)
		{
			vr_board->vehicle_index = word->vehicle_index;
			vr_board->metre = VR_BOARD_METRE;
			vr_board->side = word->value ? 1.0f : -1.0f;
			vr_board->open = TRUE;
			vr_board->count = word->count;
			vr_board_sets_course(vr_board_vehicle(word->vehicle_index));
		}
	}
	vr_board = vr_board_own;
}

#endif
