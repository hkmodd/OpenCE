/*
NETWORK_VR_BLOW.C

A headset's player's closed fist and energy sword in another's game by a VR
server's rules. The netcode's report of a hit (network_damage.c) says what
struck and where, not how hard: a client's fist was the game's melee, with its
wait, and its blade dealt whole blows alone. So that machine tells its host of
the blow (reliably; what it does beside the harm, the sound, the glass, it does
itself), and the host deals it to its own copy of what was struck, and breaks
the same glass for everybody else.

What a client says is not taken on trust. The player is that machine's, alive,
on foot, and posed by a headset; the hand and the head are near what is struck,
by the pose, with nothing of the level between; a blade is the sword that they
hold; the harm is counted against what two arms can do; and how hard a fist is
follows from its speed by the host's own reckoning, no faster than an arm goes,
and at another player no more than takes a part of what they have.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/game_engine.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "network_distributed.h"
#include "network_vr.h"
#include "network_vr_blow.h"
#include "halo_vr.h"
#include "vr_fist.h"
#include "vr_flung.h"
#include "energy_sword.h"
#include "infection.h"
#include "dual_wield.h"
#include "devices/device_machines.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "objects/damage.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "physics/breakable_surfaces.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "units/vehicles.h"

#include <math.h>

void platform_log(char const *format, ...);

/* ---------- constants */

/* on the wire: a place's parts of 1/4096 of a world unit, a velocity's of
1/16384 of one a tick, a share's of 1/64 */
#define NETWORK_VR_BLOW_PLACE_SCALE 4096.0f
#define NETWORK_VR_BLOW_WAY_SCALE 16384.0f
#define NETWORK_VR_BLOW_SHARE_SCALE 64.0f
/* (world units a tick) of a metre a second; the fastest an arm strikes (vr_fist.h) */
#define NETWORK_VR_BLOW_METRE (1.0f / (3.048f * 30.0f))
#define NETWORK_VR_BLOW_FASTEST (VR_FIST_MOST * NETWORK_VR_BLOW_METRE)
/* the most a blade is told to deal: the lunge's two */
#define NETWORK_VR_BLOW_LUNGE 2.0f
/* the game's melee shoves a vehicle so hard by its weight (units.c) */
#define NETWORK_VR_BLOW_SHOVE 0.035f
/* the level that stands in a blow's way: what a hand meets, and no pane, whole
here or not */
#define NETWORK_VR_BLOW_WALLS (FLAG(_collision_test_structure_bit) | \
	FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_ignore_invisible_surfaces_bit) | \
	FLAG(_collision_test_ignore_breakable_surfaces_bit))
/* what is struck has moved on, here, for so many ticks since the guest saw it,
but no further than so (world units) */
#define NETWORK_VR_BLOW_AGE 8.0f
#define NETWORK_VR_BLOW_AHEAD 0.3f

enum
{
	_network_vr_blow_right_bit,
	_network_vr_blow_blade_bit,
	NUMBER_OF_NETWORK_VR_BLOW_BITS
};

/* (units.c's, of a collision with the level) */
enum
{
	_collision_result_breakable_surface_bit = 3
};

/* ---------- structures */

struct distributed_vr_blow
{
	byte player_index;
	byte flags;
	byte share;
	byte unused;
	long object_index;
	struct distributed_vector place;
	struct distributed_vector way;
};

typedef char network_vr_blow_entry_size_assert[sizeof(struct distributed_vr_blow) == 20 ? 1 : -1];

struct distributed_vr_blow_message
{
	struct distributed_message_header header;
	struct distributed_vr_blow entry;
};

/* ---------- globals */

/* what each player has left to deal, and when that was reckoned (NONE: all);
the messages of theirs in this second of the game, and those refused */
static struct
{
	long time;
	real blows;
	long second;
	short tries;
	short refusals;
} network_vr_blow_purses[MAXIMUM_TRACKED_PLAYERS];

/* ---------- private code */

/* (a VR server's game; the host may have no headset, nor its build any) */
static boolean network_vr_blow_rules(
	void)
{
	return network_vr_server();
}

/* (before anything is looked at: a flood costs the host nothing) */
static boolean network_vr_blow_tried(
	short player_index)
{
	long second = game_time_get() / TICKS_PER_SECOND;

	if (network_vr_blow_purses[player_index].second != second)
	{
		network_vr_blow_purses[player_index].second = second;
		network_vr_blow_purses[player_index].tries = 0;
		network_vr_blow_purses[player_index].refusals = 0;
	}
	if (network_vr_blow_purses[player_index].tries >= NETWORK_VR_BLOW_TRIES)
		return FALSE;
	network_vr_blow_purses[player_index].tries++;
	return TRUE;
}

static boolean network_vr_blow_paid(
	short player_index,
	real blows)
{
	long now = game_time_get();
	long then = network_vr_blow_purses[player_index].time;
	real left = NETWORK_VR_BLOW_PURSE;

	/* (a clock that went back: a checkpoint's) */
	if (then != NONE && now >= then)
	{
		left = network_vr_blow_purses[player_index].blows +
			(real)(now - then) * NETWORK_VR_BLOW_EARNS / (real)TICKS_PER_SECOND;
		left = MIN(left, NETWORK_VR_BLOW_PURSE);
	}
	network_vr_blow_purses[player_index].time = now;
	network_vr_blow_purses[player_index].blows = left;
	if (!(blows <= left))
		return FALSE;
	network_vr_blow_purses[player_index].blows = left - blows;
	return TRUE;
}

/* the sword in the unit's hands (NONE: none) */
static long network_vr_blow_sword(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	long weapon_index = unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);

	if (weapon_index != NONE && energy_sword_is(weapon_index))
		return weapon_index;
	weapon_index = dual_wield_weapon(unit_index);
	return weapon_index != NONE && energy_sword_is(weapon_index) ? weapon_index : NONE;
}

/* the damage of the unit's blow, as units.c's melee has it (NONE: none): a fist
is a fist, whatever the other hand carries, but an Infection zombie's its skull */
static long network_vr_blow_damage(
	long unit_index,
	boolean blade)
{
	struct unit_datum *unit = unit_get(unit_index);
	long weapon_index = blade ? network_vr_blow_sword(unit_index) :
		unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);
	long damage_index = blade || infection_melee_multiplier(unit_index) != 1.0f ? NONE : unit_fist_melee_damage();

	if (damage_index == NONE && weapon_index != NONE)
		damage_index = weapon_definition_get(weapon_get(weapon_index)->definition_index)->weapon.melee_attack_damage.index;
	if (damage_index == NONE && !blade)
		damage_index = unit_definition_get(unit->definition_index)->unit.melee_damage.index;
	if (damage_index == NONE && !blade)
		damage_index = unit_unarmed_melee_damage(unit_index);
	return damage_index;
}

/* how much of the damage between its least and its most a fist deals: by how
fast its player goes ahead, and all and more in a jump, as the game's melee has
it (units.c), the host's own fist too */
static real network_vr_blow_scale(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct game_globals_player_information *player_information = TAG_BLOCK_GET_ELEMENT(
		&scenario_get_game_globals()->player_information, 0, struct game_globals_player_information);
	real scale = 1.0f;

	if (biped_get(unit_index)->biped.airborne_ticks > 15)
		return 1.5f;
	if (player_information->run_forward_speed > 0.0f)
	{
		scale = dot_product3d(&unit->object.translational_velocity, &unit->object.forward) * (real)TICKS_PER_SECOND /
			player_information->run_forward_speed;
	}
	return PIN(scale, 0.0f, 1.0f);
}

static boolean network_vr_blow_at_player(
	long object_index)
{
	struct unit_datum const *unit = object_index == NONE ? NULL : unit_try_and_get(object_index);

	return unit && unit->unit.player_index != NONE;
}

/* the pane at the point, seen from the head (FALSE: none) */
static boolean network_vr_blow_pane(
	long unit_index,
	real_point3d const *head,
	real_point3d const *point,
	struct collision_result *collision)
{
	real_vector3d ray;

	vector_from_points3d(head, point, &ray);
	scale_vector3d(&ray, 1.25f, &ray);
	return collision_test_vector(NETWORK_VR_BLOW_WALLS & ~FLAG(_collision_test_ignore_breakable_surfaces_bit), head,
		&ray, unit_index, collision) &&
		collision->type == _collision_result_structure &&
		TEST_FLAG(collision->flags, _collision_result_breakable_surface_bit) &&
		distance_squared3d(&collision->point, point) <= NETWORK_VR_BLOW_NEAR * NETWORK_VR_BLOW_NEAR;
}

/* why the host does not deal it (NULL: it does); from where, and to where */
static char const *network_vr_blow_refused(
	long unit_index,
	struct network_vr_blow const *blow,
	real_point3d *head,
	real_point3d *point)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	boolean pane = blow->object_index == NONE;
	struct object_datum *object = !pane && distributed_object_index_valid(blow->object_index) ?
		object_try_and_get_and_verify_type(blow->object_index,
		_object_mask_biped | _object_mask_vehicle | _object_mask_machine) : NULL;
	struct object_datum const *moves;
	struct network_vr_pose const *pose = unit ? network_vr_pose_get(unit->unit.player_index) : NULL;
	real_point3d hand, origin;
	real_vector3d ray;
	struct collision_result collision;
	real reach;

	if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || unit->object.parent_object_index != NONE)
		return "not on foot";
	if (!pose)
		return "no pose";
	/* (a driver is struck in the seat, and what rides somebody on them) */
	if (!pane && (!object || blow->object_index == unit_index ||
		(object->object.parent_object_index != NONE && object->object.type != _object_type_biped)))
	{
		return "no such thing";
	}
	if (blow->blade && network_vr_blow_sword(unit_index) == NONE)
		return "no sword";
	/* (a guest's own cuts none: vr_sword.c) */
	if (blow->blade && object && object->object.type == _object_type_biped &&
		!game_team_is_enemy(unit->object.owner_team_index, object->object.owner_team_index))
	{
		return "a friend";
	}
	object_get_origin(pane ? unit_index : blow->object_index, &origin);
	point_from_line3d(&origin, &blow->place, 1.0f, point);
	reach = pane ? 0.0f : object->object.bounding_sphere_radius + NETWORK_VR_BLOW_NEAR;
	if (!pane && !(distance_squared3d(point, &object->object.bounding_sphere_center) <= reach * reach))
		return "not on it";
	/* (its place is known by its bit alone) */
	if (!TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + blow->hand))
		return "no hand";
	point_from_line3d(&unit->object.position, &pose->head, 1.0f, head);
	point_from_line3d(&unit->object.position, &pose->hands[blow->hand], 1.0f, &hand);
	reach = blow->blade ? NETWORK_VR_BLOW_BLADE : NETWORK_VR_BLOW_FIST;
	/* (one in a seat goes with the vehicle) */
	moves = object && object->object.parent_object_index != NONE ?
		object_try_and_get(object->object.parent_object_index) : object;
	if (moves)
		reach += MIN(magnitude3d(&moves->object.translational_velocity) * NETWORK_VR_BLOW_AGE, NETWORK_VR_BLOW_AHEAD);
	/* (a lunge carries its player to the foe, whatever the hand does by then) */
	if (!(distance_squared3d(point, head) <= NETWORK_VR_BLOW_REACH * NETWORK_VR_BLOW_REACH) ||
		(!(blow->blade && blow->share > 1.0f) && !(distance_squared3d(point, &hand) <= reach * reach)))
	{
		return "out of reach";
	}
	vector_from_points3d(head, point, &ray);
	/* (a door may stand in the level's own frame) */
	if ((pane || object->object.type != _object_type_machine) &&
		collision_test_vector(NETWORK_VR_BLOW_WALLS, head, &ray, unit_index, &collision))
	{
		return "through a wall";
	}
	/* (an Infection zombie's at a rider: not through the hull, network_damage.c) */
	if (!pane && infection_unit_is_zombie(unit_index) && object->object.type == _object_type_biped &&
		object->object.parent_object_index != NONE &&
		!infection_melee_rider_visible(unit_index, blow->object_index, &ray))
	{
		return "a rider behind the hull";
	}
	if (pane && !network_vr_blow_pane(unit_index, head, point, &collision))
		return "no glass";
	return NULL;
}

/* as the game deals its melee (unit_cause_player_melee_damage), from the
player's head, so many times as hard */
static void network_vr_blow_deals(
	long unit_index,
	struct network_vr_blow const *blow,
	real_point3d const *head,
	real_point3d const *point,
	real blows)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct object_datum *object = blow->object_index == NONE ? NULL : object_get(blow->object_index);
	boolean foe = object && game_team_is_enemy(unit->object.owner_team_index, object->object.owner_team_index) &&
		!TEST_FLAG(object->object.damage_flags, _object_dead_bit);
	long damage_index = network_vr_blow_damage(unit_index, blow->blade);
	struct damage_data damage;
	struct collision_result collision;
	real_vector3d ray, sent, metres;
	real left;

	switch (object ? object->object.type : NONE)
	{
	case _object_type_machine:
		machine_try_to_open_with_damage(blow->object_index);
		return;
	case _object_type_vehicle:
		/* (a fist's by its strength, as vr_player_punch_shove has it) */
		sent = blow->way;
		normalize3d(&sent);
		scale_vector3d(&sent, object_definition_get(object->definition_index)->object.acceleration_scale *
			NETWORK_VR_BLOW_SHOVE * (blow->blade ? 1.0f :
			vr_fist_shove(vr_fist_strength(magnitude3d(&blow->way) / NETWORK_VR_BLOW_METRE))), &sent);
		vehicle_accelerate(blow->object_index, &sent);
		return;
	}
	if (damage_index == NONE)
		return;
	damage_data_new(&damage, damage_index);
	SET_FLAG(damage.flags, _damage_area_of_effect_bit, TRUE);
	damage.location = unit->object.location;
	damage.owner_object_index = unit_index;
	damage.owner_team_index = unit->object.owner_team_index;
	damage.owner_player_index = unit->unit.player_index;
	damage.origin = *head;
	damage.epicenter = unit->object.bounding_sphere_center;
	vector_from_points3d(head, point, &ray);
	damage.direction = blow->blade ? blow->way : ray;
	normalize3d(&damage.direction);
	if (!object)
	{
		if (network_vr_blow_pane(unit_index, head, point, &collision))
		{
			damage.material_type = collision.material_type;
			breakable_surface_damage(collision.breakable_surface_index, &damage, collision.surface_index);
		}
		return;
	}
	if (!blow->blade)
	{
		damage.scale = network_vr_blow_scale(unit_index);
		/* (an Infection zombie's skull's, as units.c's) */
		blows *= infection_melee_multiplier(unit_index);
	}
	/* (what it is struck on: a little past the point, which is its surface) */
	scale_vector3d(&ray, 1.25f, &ray);
	if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | _collision_test_objects_all_types_flags,
		head, &ray, unit_index, &collision) && collision.type == _collision_result_object &&
		collision.object_index == blow->object_index)
	{
		damage.material_type = collision.material_type;
	}
	network_damage_vr_dealing(TRUE);
	for (left = blows; left > 0.0f && object_try_and_get(blow->object_index); left -= blow->blade ? 1.0f : left)
	{
		damage.multiplier = blow->blade ? MIN(left, 1.0f) : left;
		object_cause_damage(&damage, blow->object_index, NONE, NONE, NONE, NULL);
	}
	network_damage_vr_dealing(FALSE);
	/* (the driver of what they ride: vr_board.c) */
	vr_board_struck(unit_index, blow->object_index, blows);
	if (!object_try_and_get(blow->object_index))
		return;
	if (!blow->blade)
	{
		scale_vector3d(&blow->way, 1.0f / NETWORK_VR_BLOW_METRE, &metres);
		vr_flung_by_fist(unit_index, blow->object_index, damage_index, &metres, foe);
	}
	else if (blows >= 1.0f)
	{
		vr_flung_by_blade(blow->object_index, &damage.direction);
	}
}

/* ---------- code */

void network_vr_blow_reset(
	void)
{
	short index;

	for (index = 0; index < MAXIMUM_TRACKED_PLAYERS; index++)
	{
		network_vr_blow_purses[index].time = NONE;
		network_vr_blow_purses[index].blows = 0.0f;
		network_vr_blow_purses[index].second = NONE;
	}
}

boolean network_vr_blow_asks(
	void)
{
	return game_connection() == _game_connection_network_client && network_vr_blow_rules();
}

word network_vr_blow_entry_size(
	void)
{
	return (word)sizeof(struct distributed_vr_blow);
}

void network_vr_blow_send(
	long unit_index,
	struct network_vr_blow const *blow)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct distributed_vr_blow_message message;
	real_vector3d way = blow->way;
	real speed = magnitude3d(&way);

	if (!network_vr_blow_asks() || !unit || unit->unit.player_index == NONE)
		return;
	if (speed > NETWORK_VR_BLOW_FASTEST && !blow->blade)
		scale_vector3d(&way, NETWORK_VR_BLOW_FASTEST / speed, &way);
	csmemset(&message, 0, sizeof(message));
	message.entry.player_index = (byte)DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);
	SET_FLAG(message.entry.flags, _network_vr_blow_right_bit, blow->hand == VR_HAND_RIGHT);
	SET_FLAG(message.entry.flags, _network_vr_blow_blade_bit, blow->blade);
	message.entry.share = (byte)(long)floor(PIN(blow->share, 0.0f, NETWORK_VR_BLOW_LUNGE) * NETWORK_VR_BLOW_SHARE_SCALE + 0.5f);
	message.entry.object_index = blow->object_index;
	distributed_vector_pack(&blow->place, NETWORK_VR_BLOW_PLACE_SCALE, &message.entry.place);
	distributed_vector_pack(&way, NETWORK_VR_BLOW_WAY_SCALE, &message.entry.way);
	distributed_send(&message, _distributed_message_vr_blow, 1, sizeof(message), _distributed_to_host_reliably);
}

void network_vr_blow_handle(
	long machine_index,
	void const *entries,
	short count,
	boolean stream)
{
	struct distributed_vr_blow entry;
	struct network_vr_blow blow;
	struct player_datum *player;
	real_point3d head, point;
	char const *refused;
	real blows, speed;

	if (count != 1 || !stream || !network_vr_blow_rules())
		return;
	csmemcpy(&entry, entries, sizeof(entry));
	if (entry.player_index >= MAXIMUM_TRACKED_PLAYERS || entry.flags >= FLAG(NUMBER_OF_NETWORK_VR_BLOW_BITS) ||
		distributed_player_from_byte(entry.player_index) == NONE ||
		!distributed_machine_has_player(machine_index, entry.player_index))
	{
		return;
	}
	player = distributed_player(entry.player_index);
	if (!player || !network_vr_blow_tried(entry.player_index))
		return;
	blow.blade = TEST_FLAG(entry.flags, _network_vr_blow_blade_bit) != 0;
	blow.hand = TEST_FLAG(entry.flags, _network_vr_blow_right_bit) ? VR_HAND_RIGHT : VR_HAND_LEFT;
	blow.object_index = entry.object_index;
	distributed_vector_unpack(&entry.place, NETWORK_VR_BLOW_PLACE_SCALE, &blow.place);
	distributed_vector_unpack(&entry.way, NETWORK_VR_BLOW_WAY_SCALE, &blow.way);
	blow.share = MIN((real)entry.share / NETWORK_VR_BLOW_SHARE_SCALE, NETWORK_VR_BLOW_LUNGE);
	speed = magnitude3d(&blow.way);
	if (!blow.blade && speed > NETWORK_VR_BLOW_FASTEST)
		scale_vector3d(&blow.way, NETWORK_VR_BLOW_FASTEST / speed, &blow.way);
	blows = blow.blade ? blow.share : vr_fist_damage(vr_fist_strength(speed / NETWORK_VR_BLOW_METRE));
	refused = !(speed > 0.0f) || !(blows > 0.0f) ? "no blow" :
		network_vr_blow_refused(player->unit_index, &blow, &head, &point);
	if (!refused && !blow.blade && network_vr_blow_at_player(blow.object_index))
		blows = vr_fist_on_player(blows);
	if (!refused && !network_vr_blow_paid(entry.player_index, blows))
		refused = "too many";
	/* (one line a second of those refused) */
	if (refused && network_vr_blow_purses[entry.player_index].refusals++)
		return;
	platform_log("network vr: player %d's %s, %.2f blows on %08lx%s%s", entry.player_index, blow.blade ? "sword" : "fist",
		(double)blows, blow.object_index, refused ? ": refused, " : "", refused ? refused : "");
	if (!refused)
		network_vr_blow_deals(player->unit_index, &blow, &head, &point, blows);
}
