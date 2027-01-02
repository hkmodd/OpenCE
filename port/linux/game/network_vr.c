/* The headsets' players' poses in a VR server's game (network.vr_rules):
each VR player's machine sends its head and hands, from its unit, to the
host once a tick, unreliably (a lost one is overtaken by the next); the
host takes a pose only of a player of the machine that sent it, of a VR
server's game, newer than the last, its head near the unit, its hands near
the head and every axis whole, and sends it on to each client machine that
can see the player. Every machine keeps each player's latest, which is none
a second after it was sent: what the player's body is to be posed by. It
is only drawn: the game's hits, shots and movement are the unit's. It
says what the other hand holds and how far its trigger is pulled, which
every machine's copy of the unit holds and fires (dual_wield.c). */
#include "cseries.h"
#include "game/game.h"
#include "game/players.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "network_distributed.h"
#include "network_vr.h"
#include "halo_vr.h"
#include "vr_reach.h"
#include "infection.h"
#include "interface/hud.h"
#include "items/items.h"
#include "objects/objects.h"
#include "physics/collisions.h"
#include "units/units.h"
#include <math.h>
#include <string.h>

void platform_log(char const *format, ...);

/* a place's parts of 1/4096 of a world unit (8 world units each way) */
#define NETWORK_VR_PLACE_SCALE 4096.0f
/* how far ahead of the host's clock a client's pose may be stamped (two
seconds' ticks: a client runs ahead by its latency) */
#define NETWORK_VR_AHEAD 60

/* a pose on the wire: its player, the other hand's weapon's slot (-1:
none), flags, the head's and hands' places and axes, a strike's place, the
other hand's trigger and the run's part (of 255), and each hand's fingers
(network_vr_hands.h) */
struct distributed_vr_pose
{
	byte player_index;
	char off_slot;
	word flags;
	struct distributed_vector head;
	struct distributed_vector head_forward;
	struct distributed_vector head_up;
	struct distributed_vector hands[2];
	struct distributed_vector hand_forwards[2];
	struct distributed_vector hand_ups[2];
	struct distributed_vector strike;
	byte off_trigger;
	byte run;
	word fingers[2];
};

typedef char network_vr_pose_entry_size_assert[sizeof(struct distributed_vr_pose) == 4 + 10 * 6 + 2 + 2 * 2 ? 1 : -1];

struct distributed_vr_pose_message
{
	struct distributed_message_header header;
	struct distributed_vr_pose entry;
};

/* each player's latest pose, the tick it was sent at (NONE: none), by
its sender's clock, which orders them, and the tick this machine took it
at, by its own, which ages it (a machine's clock may run ahead of
another's); the tick this machine last sent its own at */
static struct
{
	long time;
	long taken_time;
	struct network_vr_pose pose;
} network_vr_poses[MAXIMUM_TRACKED_PLAYERS];
static long network_vr_sent_time = NONE;
/* any player's pose was taken this game */
static boolean network_vr_any_pose = FALSE;
/* the tick each player's weapon last fell at (NONE: none this game) */
static long network_vr_drop_times[MAXIMUM_TRACKED_PLAYERS];
/* each player's weapon last taken with the hand: the tick (NONE: none) */
static long network_vr_grab_times[MAXIMUM_TRACKED_PLAYERS];
/* each player's grenades thrown with the arms, one a hand, the older first:
the tick each was taken at (NONE: none waits), its kind, the hand's velocity
(world units a tick) and its place from the eyes (world units); and the ticks
the last ones left the hands, the older first (NONE: none) */
#define NETWORK_VR_THROWS 2
struct network_vr_thrown
{
	long time;
	short type;
	real_vector3d velocity;
	real_vector3d offset;
};
static struct
{
	struct network_vr_thrown waiting[NETWORK_VR_THROWS];
	long thrown_times[NETWORK_VR_THROWS];
} network_vr_throws[MAXIMUM_TRACKED_PLAYERS];

void network_vr_reset(void)
{
	short index;

	for (index = 0; index < MAXIMUM_TRACKED_PLAYERS; index++)
	{
		network_vr_poses[index].time = NONE;
		network_vr_drop_times[index] = NONE;
		network_vr_grab_times[index] = NONE;
		network_vr_throws[index].waiting[0].time = network_vr_throws[index].waiting[1].time = NONE;
		network_vr_throws[index].thrown_times[0] = network_vr_throws[index].thrown_times[1] = NONE;
	}
	network_vr_sent_time = NONE;
	network_vr_any_pose = FALSE;
}

boolean network_vr_poses_kept(void)
{
	return network_vr_any_pose;
}

word network_vr_entry_size(void)
{
	return (word)sizeof(struct distributed_vr_pose);
}

static void network_vr_pose_pack(short player_index, struct network_vr_pose const *pose,
	struct distributed_vr_pose *entry)
{
	short hand;

	memset(entry, 0, sizeof(*entry));
	entry->player_index = (byte)player_index;
	entry->flags = pose->flags;
	entry->off_slot = (char)pose->off_slot;
	entry->off_trigger = (byte)(long)floor(PIN(pose->off_trigger, 0.0f, 1.0f) * 255.0f + 0.5f);
	entry->run = (byte)(long)floor(PIN(pose->run, 0.0f, 1.0f) * 255.0f + 0.5f);
	distributed_vector_pack(&pose->head, NETWORK_VR_PLACE_SCALE, &entry->head);
	distributed_vector_pack(&pose->head_forward, DISTRIBUTED_UNIT_SCALE, &entry->head_forward);
	distributed_vector_pack(&pose->head_up, DISTRIBUTED_UNIT_SCALE, &entry->head_up);
	for (hand = 0; hand < 2; hand++)
	{
		if (!TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + hand))
			continue;
		distributed_vector_pack(&pose->hands[hand], NETWORK_VR_PLACE_SCALE, &entry->hands[hand]);
		distributed_vector_pack(&pose->hand_forwards[hand], DISTRIBUTED_UNIT_SCALE, &entry->hand_forwards[hand]);
		distributed_vector_pack(&pose->hand_ups[hand], DISTRIBUTED_UNIT_SCALE, &entry->hand_ups[hand]);
		entry->fingers[hand] = network_vr_fingers_pack(&pose->fingers[hand]);
	}
	if (TEST_FLAG(pose->flags, _network_vr_pose_strike_bit))
		distributed_vector_pack(&pose->strike, NETWORK_VR_PLACE_SCALE, &entry->strike);
}

/* FALSE: with fingers no hand has */
static boolean network_vr_pose_unpack(struct distributed_vr_pose const *entry, struct network_vr_pose *pose)
{
	boolean hands = TRUE;
	short hand;

	memset(pose, 0, sizeof(*pose));
	pose->flags = entry->flags;
	pose->off_slot = entry->off_slot;
	pose->off_trigger = (real)entry->off_trigger / 255.0f;
	pose->run = (real)entry->run / 255.0f;
	distributed_vector_unpack(&entry->head, NETWORK_VR_PLACE_SCALE, &pose->head);
	distributed_unit_vector_unpack(&entry->head_forward, &pose->head_forward);
	distributed_unit_vector_unpack(&entry->head_up, &pose->head_up);
	for (hand = 0; hand < 2; hand++)
	{
		distributed_vector_unpack(&entry->hands[hand], NETWORK_VR_PLACE_SCALE, &pose->hands[hand]);
		distributed_unit_vector_unpack(&entry->hand_forwards[hand], &pose->hand_forwards[hand]);
		distributed_unit_vector_unpack(&entry->hand_ups[hand], &pose->hand_ups[hand]);
		hands &= network_vr_fingers_unpack(entry->fingers[hand], &pose->fingers[hand]);
	}
	distributed_vector_unpack(&entry->strike, NETWORK_VR_PLACE_SCALE, &pose->strike);
	return hands;
}

static real network_vr_distance_squared(real_vector3d const *a, real_vector3d const *b)
{
	real i = a->i - b->i, j = a->j - b->j, k = a->k - b->k;

	return i * i + j * j + k * k;
}

boolean network_vr_pose_valid(struct network_vr_pose const *pose)
{
	struct network_vr_pose copy = *pose;
	short hand;

	if (pose->flags >= FLAG(NUMBER_OF_NETWORK_VR_POSE_BITS) ||
		pose->head.i * pose->head.i + pose->head.j * pose->head.j > NETWORK_VR_HEAD_REACH * NETWORK_VR_HEAD_REACH ||
		pose->head.k < -NETWORK_VR_HEAD_REACH || pose->head.k > 2.0f * NETWORK_VR_HEAD_REACH ||
		!distributed_axes_make_valid(&copy.head_forward, &copy.head_up) ||
		pose->off_slot < NONE || pose->off_slot >= MAXIMUM_WEAPONS_PER_UNIT ||
		(TEST_FLAG(pose->flags, _network_vr_pose_strike_bit) &&
			!(network_vr_distance_squared(&pose->strike, &pose->head) <=
				NETWORK_VR_STRIKE_REACH * NETWORK_VR_STRIKE_REACH)) ||
		!(pose->off_trigger >= 0.0f && pose->off_trigger <= 1.0f) || !(pose->run >= 0.0f && pose->run <= 1.0f))
	{
		return FALSE;
	}
	for (hand = 0; hand < 2; hand++)
	{
		if (TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + hand) &&
			(network_vr_distance_squared(&pose->hands[hand], &pose->head) >
					NETWORK_VR_HAND_REACH * NETWORK_VR_HAND_REACH ||
				!distributed_axes_make_valid(&copy.hand_forwards[hand], &copy.hand_ups[hand])))
		{
			return FALSE;
		}
	}
	return TRUE;
}

/* a pose taken: kept if newer than the player's last by its sender's
clock (its axes made whole), and told once a game */
static boolean network_vr_pose_take(short player_index, long time, struct network_vr_pose const *pose)
{
	short hand;

	if (player_index < 0 || player_index >= MAXIMUM_TRACKED_PLAYERS || !network_vr_pose_valid(pose) ||
		(network_vr_poses[player_index].time != NONE && time <= network_vr_poses[player_index].time))
	{
		return FALSE;
	}
	if (network_vr_poses[player_index].time == NONE)
		platform_log("network vr: player %d's headset pose", player_index);
	network_vr_poses[player_index].time = time;
	network_vr_poses[player_index].taken_time = game_time_get();
	network_vr_poses[player_index].pose = *pose;
	network_vr_any_pose = TRUE;
	distributed_axes_make_valid(&network_vr_poses[player_index].pose.head_forward,
		&network_vr_poses[player_index].pose.head_up);
	for (hand = 0; hand < 2; hand++)
	{
		if (TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + hand))
		{
			distributed_axes_make_valid(&network_vr_poses[player_index].pose.hand_forwards[hand],
				&network_vr_poses[player_index].pose.hand_ups[hand]);
		}
	}
	return TRUE;
}

boolean network_vr_server(void)
{
	struct network_game *game = network_game_get_game();

	return game && TEST_FLAG(game->cooperative_flags, _network_game_port_vr_rules_bit);
}

/* (the host) a player's pose to each client machine that can see the
player, but the one it came from (NONE: the host's) */
static void network_vr_relay(short player_index, long from_machine_index)
{
	long machines[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	struct distributed_vr_pose_message message;
	short count, index;

	network_vr_pose_pack(player_index, &network_vr_poses[player_index].pose, &message.entry);
	count = distributed_client_machines(machines, NUMBEROF(machines));
	for (index = 0; index < count; index++)
	{
		if (machines[index] != from_machine_index && distributed_machine_sees_player(machines[index], player_index))
		{
			distributed_send_to_machine(machines[index], &message, _distributed_message_vr_pose_down, 1,
				sizeof(message));
		}
	}
}

void network_vr_send(long player, struct network_vr_pose const *pose)
{
	struct distributed_vr_pose_message message;
	struct network_vr_pose sent = *pose;
	long time = game_time_get();
	short player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player);
	short hand;

	/* (a controller out of reach, set down: that hand left out, the rest sent) */
	for (hand = 0; hand < 2; hand++)
	{
		if (TEST_FLAG(sent.flags, _network_vr_pose_left_hand_bit + hand) &&
			network_vr_distance_squared(&sent.hands[hand], &sent.head) > NETWORK_VR_HAND_REACH * NETWORK_VR_HAND_REACH)
		{
			SET_FLAG(sent.flags, _network_vr_pose_left_hand_bit + hand, FALSE);
		}
	}
	/* (what was struck flung off since: so is its place) */
	if (!(network_vr_distance_squared(&sent.strike, &sent.head) <= NETWORK_VR_STRIKE_REACH * NETWORK_VR_STRIKE_REACH))
		SET_FLAG(sent.flags, _network_vr_pose_strike_bit, FALSE);

	if (player == NONE || player_index >= MAXIMUM_TRACKED_PLAYERS || time == network_vr_sent_time ||
		!game_in_progress() || !network_vr_server())
	{
		return;
	}
	network_vr_sent_time = time;
	if (game_connection() == _game_connection_network_server)
	{
		if (network_vr_pose_take(player_index, time, &sent))
			network_vr_relay(player_index, NONE);
	}
	else if (game_connection() == _game_connection_network_client && network_vr_pose_valid(&sent))
	{
		network_vr_pose_pack(player_index, &sent, &message.entry);
		distributed_send(&message, _distributed_message_vr_pose_up, 1, sizeof(message), _distributed_to_host);
	}
}

void network_vr_handle_up(long machine_index, long game_time, void const *entries, short count)
{
	struct distributed_vr_pose entry;
	struct network_vr_pose pose;
	short player_index;

	if (count != 1 || !network_vr_server())
		return;
	csmemcpy(&entry, entries, sizeof(entry));
	player_index = entry.player_index;
	if (player_index >= MAXIMUM_TRACKED_PLAYERS || distributed_player_from_byte(entry.player_index) == NONE ||
		!distributed_machine_has_player(machine_index, player_index))
	{
		return;
	}
	/* (a pose a tick, as a player sends them: no more relayed than that;
	and none stamped so far ahead of the host's clock that it would hold the
	player's real ones back) */
	if ((network_vr_poses[player_index].time != NONE &&
		network_vr_poses[player_index].taken_time == game_time_get()) ||
		game_time > game_time_get() + NETWORK_VR_AHEAD)
	{
		return;
	}
	if (network_vr_pose_unpack(&entry, &pose) && network_vr_pose_take(player_index, game_time, &pose))
		network_vr_relay(player_index, machine_index);
}

void network_vr_handle_down(long game_time, void const *entries, short count)
{
	struct distributed_vr_pose entry;
	struct network_vr_pose pose;
	short player_index;

	if (count != 1)
		return;
	csmemcpy(&entry, entries, sizeof(entry));
	player_index = entry.player_index;
	if (player_index >= MAXIMUM_TRACKED_PLAYERS || distributed_player_from_byte(entry.player_index) == NONE ||
		distributed_player_is_local(distributed_player_from_byte(entry.player_index)))
	{
		return;
	}
	if (network_vr_pose_unpack(&entry, &pose))
		network_vr_pose_take(player_index, game_time, &pose);
}

struct network_vr_pose const *network_vr_pose_get(long player)
{
	short player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player);
	long age;

	if (player == NONE || player_index >= MAXIMUM_TRACKED_PLAYERS || network_vr_poses[player_index].time == NONE ||
		distributed_player_is_local(player))
	{
		return NULL;
	}
	age = game_time_get() - network_vr_poses[player_index].taken_time;
	return age >= 0 && age <= NETWORK_VR_POSE_TICKS ? &network_vr_poses[player_index].pose : NULL;
}

boolean network_vr_melee_point(long unit_index, real_point3d *point, boolean *surface)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct network_vr_pose const *pose = unit ? network_vr_pose_get(unit->unit.player_index) : NULL;

	if (!pose || !TEST_FLAG(pose->flags, _network_vr_pose_strike_bit))
		return FALSE;
	point_from_line3d(&unit->object.position, &pose->strike, 1.0f, point);
	*surface = TEST_FLAG(pose->flags, _network_vr_pose_strike_surface_bit) != 0;
	return TRUE;
}

/* ---------- the weapon let fall */

/* a dropped weapon's velocity on the wire: parts of 1/16384 of a world
unit a tick */
#define NETWORK_VR_VELOCITY_SCALE 16384.0f

/* a client's request to the host: its player's weapon let fall (0: the
one in hand; else 1 and the slot of the other hand's), thrown with a
velocity (the world's axes, world units a tick) */
struct distributed_vr_drop
{
	byte player_index;
	byte slot;
	struct distributed_vector velocity;
};

typedef char network_vr_drop_entry_size_assert[sizeof(struct distributed_vr_drop) == 8 ? 1 : -1];

struct distributed_vr_drop_message
{
	struct distributed_message_header header;
	struct distributed_vr_drop entry;
};

word network_vr_drop_entry_size(void)
{
	return (word)sizeof(struct distributed_vr_drop);
}

/* the player's unit lets its weapon in hand (slot NONE), or another of
its inventory's, the other hand's, fall, thrown with the velocity
(no faster than NETWORK_VR_DROP_SPEED) on top of the unit's own, as the
game drops one (not oftener than every NETWORK_VR_DROP_TICKS, not while it
rides, dead or keeping it, an Infection zombie's skull) */
static boolean network_vr_drop_weapon(short player_index, real_vector3d const *velocity, short slot)
{
	struct player_datum *player = player_index >= 0 && player_index < MAXIMUM_TRACKED_PLAYERS ?
		distributed_player((byte)player_index) : NULL;
	struct unit_datum *unit = player ? unit_try_and_get(player->unit_index) : NULL;
	long now = game_time_get();
	long weapon_index;
	real_vector3d thrown = *velocity, unit_velocity, weapon_velocity;
	real speed;

	if (!unit || unit->object.parent_object_index != NONE || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
		(network_vr_drop_times[player_index] != NONE && now >= network_vr_drop_times[player_index] &&
			now - network_vr_drop_times[player_index] < NETWORK_VR_DROP_TICKS))
	{
		return FALSE;
	}
	if (slot == NONE)
	{
		weapon_index = unit_inventory_get_weapon(player->unit_index, unit->unit.current_weapon_index);
		if (weapon_index == NONE || !infection_allow_weapon_drop(player->unit_index, weapon_index) ||
			!unit_drop_current_weapon(player->unit_index, TRUE))
		{
			return FALSE;
		}
	}
	else
	{
		if (slot < 0 || slot >= MAXIMUM_WEAPONS_PER_UNIT || slot == unit->unit.current_weapon_index)
			return FALSE;
		weapon_index = unit_inventory_get_weapon(player->unit_index, slot);
		if (weapon_index == NONE || !infection_allow_weapon_drop(player->unit_index, weapon_index) ||
			!unit_drop_inventory_slot(player->unit_index, slot))
		{
			return FALSE;
		}
	}
	network_vr_drop_times[player_index] = now;
	/* (no faster than the most; a velocity not a number, none) */
	speed = (real)sqrt(thrown.i * thrown.i + thrown.j * thrown.j + thrown.k * thrown.k);
	if (!(speed <= NETWORK_VR_DROP_SPEED))
	{
		real scale = speed > NETWORK_VR_DROP_SPEED ? NETWORK_VR_DROP_SPEED / speed : 0.0f;

		thrown.i *= scale;
		thrown.j *= scale;
		thrown.k *= scale;
	}
	/* (the game may have deleted it: one that cannot be fired, or out of
	the world) */
	if (object_try_and_get(weapon_index))
	{
		object_get_velocities(player->unit_index, &unit_velocity, NULL);
		object_get_velocities(weapon_index, &weapon_velocity, NULL);
		thrown.i += unit_velocity.i - weapon_velocity.i;
		thrown.j += unit_velocity.j - weapon_velocity.j;
		thrown.k += unit_velocity.k - weapon_velocity.k;
		item_accelerate(weapon_index, &thrown, FALSE);
	}
	return TRUE;
}

void network_vr_drop(long player, real_vector3d const *velocity, short slot)
{
	struct distributed_vr_drop_message message;
	short player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player);

	if (player == NONE || player_index >= MAXIMUM_TRACKED_PLAYERS || !game_in_progress())
		return;
	if (slot < NONE || slot >= MAXIMUM_WEAPONS_PER_UNIT)
		return;
	/* (a local game's server, which takes no one else, plays by a VR
	server's rules too: vr_rules_active) */
	if (game_connection() == _game_connection_local ||
		(game_connection() == _game_connection_network_server && (network_vr_server() || vr_rules_active())))
	{
		network_vr_drop_weapon(player_index, velocity, slot);
	}
	else if (game_connection() == _game_connection_network_client && network_vr_server())
	{
		csmemset(&message, 0, sizeof(message));
		message.entry.player_index = (byte)player_index;
		message.entry.slot = (byte)(slot + 1);
		/* (before the host has it out of their hands) */
		vr_sword_lets_go(distributed_player(player_index)->unit_index);
		distributed_vector_pack(velocity, NETWORK_VR_VELOCITY_SCALE, &message.entry.velocity);
		distributed_send(&message, _distributed_message_vr_drop, 1, sizeof(message), _distributed_to_host_reliably);
	}
}

void network_vr_handle_drop(long machine_index, void const *entries, short count, boolean stream)
{
	struct distributed_vr_drop entry;
	real_vector3d velocity;

	if (count != 1 || !stream || !network_vr_server())
		return;
	csmemcpy(&entry, entries, sizeof(entry));
	if (entry.player_index >= MAXIMUM_TRACKED_PLAYERS || entry.slot > MAXIMUM_WEAPONS_PER_UNIT ||
		distributed_player_from_byte(entry.player_index) == NONE ||
		!distributed_machine_has_player(machine_index, entry.player_index))
	{
		return;
	}
	distributed_vector_unpack(&entry.velocity, NETWORK_VR_VELOCITY_SCALE, &velocity);
	if (network_vr_drop_weapon(entry.player_index, &velocity, (short)entry.slot - 1))
	{
		platform_log("network vr: player %d let their %s fall", entry.player_index,
			entry.slot ? "other hand's weapon" : "weapon");
	}
}

/* ---------- the grenade thrown with the arm */

/* a client's word to the host, and the host's to its clients: a player's
grenade thrown with the arm, its kind, the hand's velocity and its place from
the eyes as it let go (the world's axes: world units a tick, world units) */
struct distributed_vr_throw
{
	byte player_index;
	byte type;
	struct distributed_vector velocity;
	struct distributed_vector offset;
};

typedef char network_vr_throw_entry_size_assert[sizeof(struct distributed_vr_throw) == 14 ? 1 : -1];

struct distributed_vr_throw_message
{
	struct distributed_message_header header;
	struct distributed_vr_throw entry;
};

word network_vr_throw_entry_size(void)
{
	return (word)sizeof(struct distributed_vr_throw);
}

/* the oldest throw waiting goes: thrown, or too late */
static void network_vr_throw_done(short player_index)
{
	network_vr_throws[player_index].waiting[0] = network_vr_throws[player_index].waiting[1];
	network_vr_throws[player_index].waiting[1].time = NONE;
}

/* could not leave in its time; or it is of a time after this one, which a
checkpoint has taken back */
static boolean network_vr_throw_late(struct network_vr_thrown const *thrown, long now)
{
	return thrown->time != NONE && (now < thrown->time || now - thrown->time > NETWORK_VR_THROW_WAIT);
}

/* the throw kept for the player's unit: its place no further than a hand's
reach (a part not a number, past any throw or of no kind: none) */
static boolean network_vr_throw_take(short player_index, real_vector3d const *velocity, real_vector3d const *offset,
	short type)
{
	real speed = (real)sqrt(velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k);
	real reach = (real)sqrt(offset->i * offset->i + offset->j * offset->j + offset->k * offset->k);
	struct network_vr_thrown *thrown;

	if (player_index < 0 || player_index >= MAXIMUM_TRACKED_PLAYERS || !(speed <= 1e3f) || !(reach <= 1e3f) ||
		type < 0 || type >= NUMBER_OF_UNIT_GRENADE_TYPES)
	{
		return FALSE;
	}
	/* (behind the other hand's; that one gone if it is too old, or both hands
	have one waiting) */
	thrown = network_vr_throws[player_index].waiting;
	if (thrown[0].time != NONE && (thrown[1].time != NONE || network_vr_throw_late(&thrown[0], game_time_get())))
		network_vr_throw_done(player_index);
	if (thrown[0].time != NONE)
		thrown++;
	thrown->type = type;
	thrown->velocity = *velocity;
	thrown->offset = *offset;
	if (reach > NETWORK_VR_HAND_REACH)
		scale_vector3d(&thrown->offset, NETWORK_VR_HAND_REACH / reach, &thrown->offset);
	thrown->time = game_time_get();
	return TRUE;
}

static void network_vr_throw_pack(short player_index, real_vector3d const *velocity, real_vector3d const *offset,
	short type, struct distributed_vr_throw_message *message)
{
	csmemset(message, 0, sizeof(*message));
	message->entry.player_index = (byte)player_index;
	message->entry.type = (byte)type;
	distributed_vector_pack(velocity, NETWORK_VR_VELOCITY_SCALE, &message->entry.velocity);
	distributed_vector_pack(offset, NETWORK_VR_VELOCITY_SCALE, &message->entry.offset);
}

/* (the host) the last one kept, to its clients: the one it came from has
thrown it already */
static void network_vr_throw_relay(short player_index)
{
	struct network_vr_thrown const *thrown =
		&network_vr_throws[player_index].waiting[network_vr_throws[player_index].waiting[1].time != NONE];
	struct distributed_vr_throw_message message;

	network_vr_throw_pack(player_index, &thrown->velocity, &thrown->offset, thrown->type, &message);
	distributed_send(&message, _distributed_message_vr_thrown, 1, sizeof(message), _distributed_to_clients_reliably);
}

void network_vr_throw(long player, real_vector3d const *velocity, real_vector3d const *offset, short type)
{
	struct distributed_vr_throw_message message;
	short player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player);

	if (player == NONE || player_index >= MAXIMUM_TRACKED_PLAYERS || !game_in_progress())
		return;
	/* (a local game's server, which takes no one else, plays by a VR
	server's rules too: vr_rules_active) */
	if (game_connection() == _game_connection_local ||
		(game_connection() == _game_connection_network_server && (network_vr_server() || vr_rules_active())))
	{
		if (network_vr_throw_take(player_index, velocity, offset, type) && network_vr_server())
			network_vr_throw_relay(player_index);
	}
	else if (game_connection() == _game_connection_network_client && network_vr_server())
	{
		/* (thrown here too, at once: the host's word comes later) */
		network_vr_throw_take(player_index, velocity, offset, type);
		network_vr_throw_pack(player_index, velocity, offset, type, &message);
		distributed_send(&message, _distributed_message_vr_throw, 1, sizeof(message), _distributed_to_host_reliably);
	}
}

void network_vr_handle_throw(long machine_index, void const *entries, short count, boolean stream)
{
	struct distributed_vr_throw entry;
	real_vector3d velocity, offset;

	if (!stream || count != 1 || !network_vr_server())
		return;
	csmemcpy(&entry, entries, sizeof(entry));
	if (entry.player_index >= MAXIMUM_TRACKED_PLAYERS || distributed_player_from_byte(entry.player_index) == NONE ||
		!distributed_machine_has_player(machine_index, entry.player_index))
	{
		return;
	}
	distributed_vector_unpack(&entry.velocity, NETWORK_VR_VELOCITY_SCALE, &velocity);
	distributed_vector_unpack(&entry.offset, NETWORK_VR_VELOCITY_SCALE, &offset);
	if (network_vr_throw_take(entry.player_index, &velocity, &offset, entry.type))
		network_vr_throw_relay(entry.player_index);
}

void network_vr_handle_thrown(void const *entries, short count, boolean stream)
{
	struct distributed_vr_throw entry;
	real_vector3d velocity, offset;
	long player;

	if (!network_vr_server() || !stream || count != 1)
		return;
	csmemcpy(&entry, entries, sizeof(entry));
	if (entry.player_index >= MAXIMUM_TRACKED_PLAYERS)
		return;
	player = distributed_player_from_byte(entry.player_index);
	/* (this machine's own has left the hand already) */
	if (player == NONE || distributed_player_is_local(player))
		return;
	distributed_vector_unpack(&entry.velocity, NETWORK_VR_VELOCITY_SCALE, &velocity);
	distributed_vector_unpack(&entry.offset, NETWORK_VR_VELOCITY_SCALE, &offset);
	network_vr_throw_take(entry.player_index, &velocity, &offset, entry.type);
}

/* the unit's player's throw kept, or NONE */
static short network_vr_thrower(long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	short player_index;

	if (!unit || unit->unit.player_index == NONE)
		return NONE;
	player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);
	return player_index >= 0 && player_index < MAXIMUM_TRACKED_PLAYERS &&
		network_vr_throws[player_index].waiting[0].time != NONE ? player_index : NONE;
}

boolean network_vr_throw_waits(long unit_index)
{
	short player_index = network_vr_thrower(unit_index);
	long now = game_time_get();

	long time, last;

	if (player_index == NONE)
		return FALSE;
	/* (one that could not leave in its time does not hold the other's up) */
	while (network_vr_throw_late(&network_vr_throws[player_index].waiting[0], now))
		network_vr_throw_done(player_index);
	/* (one a hand: two may leave together, and no third for a while) */
	time = network_vr_throws[player_index].waiting[0].time;
	last = network_vr_throws[player_index].thrown_times[0];
	return time != NONE &&
		(last == NONE || now < last || now - last >= NETWORK_VR_THROW_APART);
}

boolean network_vr_throw_type(long unit_index, short *type)
{
	short player_index = network_vr_thrower(unit_index);
	struct unit_datum *unit = unit_try_and_get(unit_index);

	if (player_index == NONE)
		return FALSE;
	*type = network_vr_throws[player_index].waiting[0].type;
	/* (another's on a client: the host has counted it, and its count may be
	here before its word) */
	if (unit->unit.grenade_counts[*type] <= 0 && (game_connection() != _game_connection_network_client ||
		distributed_player_is_local(unit->unit.player_index)))
	{
		network_vr_throw_done(player_index);
		return FALSE;
	}
	network_vr_throws[player_index].thrown_times[0] = network_vr_throws[player_index].thrown_times[1];
	network_vr_throws[player_index].thrown_times[1] = game_time_get();
	return TRUE;
}

real network_vr_throw_scale(real speed, real game_speed)
{
	/* (the game's own for a firm throw, a softer or a harder one's in
	proportion, up to the most; let fall, no throw: as the hand moved) */
	return speed < NETWORK_VR_THROW_FALLS ? 1.0f :
		MIN(speed / NETWORK_VR_THROW_FULL, NETWORK_VR_THROW_MOST) * game_speed / speed;
}

boolean network_vr_grenade_throw(long unit_index, real_point3d *origin, real_vector3d *velocity)
{
	short player_index = network_vr_thrower(unit_index);
	long age;
	real game_speed, speed, scale;
	real_point3d eyes, hand;
	real_vector3d thrown, offset;
	struct collision_result collision;

	if (player_index == NONE)
		return FALSE;
	age = game_time_get() - network_vr_throws[player_index].waiting[0].time;
	thrown = network_vr_throws[player_index].waiting[0].velocity;
	offset = network_vr_throws[player_index].waiting[0].offset;
	network_vr_throw_done(player_index);
	game_speed = (real)sqrt(velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k);
	speed = (real)sqrt(thrown.i * thrown.i + thrown.j * thrown.j + thrown.k * thrown.k);
	if (age < 0 || age > NETWORK_VR_THROW_TICKS || !(game_speed > 0.0f) || !(speed >= 0.0f))
		return FALSE;
	scale = network_vr_throw_scale(speed, game_speed);
	scale_vector3d(&thrown, scale, velocity);
	/* (from the hand, unless a wall stands between it and the eyes) */
	unit_get_camera_position(unit_index, &eyes);
	point_from_line3d(&eyes, &offset, 1.0f, &hand);
	if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		&eyes, &offset, unit_index, &collision))
	{
		*origin = hand;
	}
	platform_log("network vr: player %d's grenade thrown by the arm (%.3f, %.3f, %.3f a tick, the game's %.3f), "
		"from %.3f, %.3f, %.3f of the eyes", player_index, velocity->i, velocity->j, velocity->k, game_speed,
		origin->x - eyes.x, origin->y - eyes.y, origin->z - eyes.z);
	return TRUE;
}

boolean network_vr_carries_four(long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);

	if (!unit || unit->unit.player_index == NONE)
		return FALSE;
	if (distributed_player_is_local(unit->unit.player_index))
		return vr_render_carries_four(unit_index);
	return network_vr_server() && network_vr_pose_get(unit->unit.player_index) != NULL &&
		TEST_FLAG(network_vr_pose_get(unit->unit.player_index)->flags, _network_vr_pose_places_bit);
}

real network_vr_player_run(long unit_index, boolean airborne)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct network_vr_pose const *pose;

	if (!unit || unit->unit.player_index == NONE)
		return 1.0f;
	if (distributed_player_is_local(unit->unit.player_index))
		return vr_player_run(unit_index, airborne);
	pose = network_vr_server() ? network_vr_pose_get(unit->unit.player_index) : NULL;
	return pose ? 1.0f + pose->run * NETWORK_VR_RUN : 1.0f;
}

boolean network_vr_reload_waits(long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);

	/* (in a seat the hands are on the vehicle) */
	if (!unit || unit->unit.player_index == NONE || unit->object.parent_object_index != NONE)
		return FALSE;
	if (distributed_player_is_local(unit->unit.player_index))
		return vr_render_reload_waits(unit_index);
	return network_vr_server() && network_vr_pose_get(unit->unit.player_index) != NULL &&
		TEST_FLAG(network_vr_pose_get(unit->unit.player_index)->flags, _network_vr_pose_reload_waits_bit);
}

boolean network_vr_sword_dark(long weapon_index)
{
	struct object_datum const *object = object_try_and_get(weapon_index);
	struct unit_datum const *unit = object ? unit_try_and_get(object->object.parent_object_index) : NULL;
	struct network_vr_pose const *pose;
	boolean left;

	if (!unit || unit->unit.player_index == NONE)
		return FALSE;
	if (distributed_player_is_local(unit->unit.player_index))
		return vr_sword_dark(weapon_index) != 0;
	pose = network_vr_server() ? network_vr_pose_get(unit->unit.player_index) : NULL;
	if (!pose)
		return FALSE;
	/* (the weapon in hand is the main hand's) */
	left = TEST_FLAG(pose->flags, _network_vr_pose_left_handed_bit) != 0;
	if (unit_inventory_get_weapon(object->object.parent_object_index, unit->unit.current_weapon_index) != weapon_index)
		left = !left;
	return TEST_FLAG(pose->flags, left ? _network_vr_pose_left_dark_bit : _network_vr_pose_right_dark_bit) != 0;
}

/* ---------- the weapon taken with the hand */

/* players.c's _network_pickup_weapon: what a client's player picked up,
for its client to show (network_distributed_player_picked_up) */
#define NETWORK_VR_PICKUP_WEAPON 0

void network_distributed_player_picked_up(long player_index, short kind, long definition_index, short count);

/* a client's request to the host: its player's hand takes a weapon from
the ground (its datum index: the same objects on every machine), within
its reach or pulled; `lay`: 0, or 1 and the slot of the weapon in that hand,
laid down in its stead */
enum
{
	_network_vr_grab_left_hand_bit,
	_network_vr_grab_pulled_bit,
	NUMBER_OF_NETWORK_VR_GRAB_BITS
};

struct distributed_vr_grab
{
	byte player_index;
	byte flags;
	word lay;
	long weapon_index;
};

typedef char network_vr_grab_entry_size_assert[sizeof(struct distributed_vr_grab) == 8 ? 1 : -1];

struct distributed_vr_grab_message
{
	struct distributed_message_header header;
	struct distributed_vr_grab entry;
};

word network_vr_grab_entry_size(void)
{
	return (word)sizeof(struct distributed_vr_grab);
}

real network_vr_segment_distance_squared(real_point3d const *point, real_point3d const *a, real_point3d const *b)
{
	real_vector3d along, to;
	real length_squared, t;
	real_point3d nearest;

	vector_from_points3d(a, b, &along);
	vector_from_points3d(a, point, &to);
	length_squared = dot_product3d(&along, &along);
	t = length_squared > 0.0f ? dot_product3d(&to, &along) / length_squared : 0.0f;
	t = PIN(t, 0.0f, 1.0f);
	point_from_line3d(a, &along, t, &nearest);
	return distance_squared3d(point, &nearest);
}

boolean network_vr_pull_sight(real_point3d const *eyes, long weapon_index, long unit_index)
{
	struct item_datum *weapon = (struct item_datum *)object_try_and_get_and_verify_type(weapon_index,
		_object_mask_weapon);
	real_point3d butt, muzzle, seen;
	real_vector3d to_seen;
	struct collision_result collision;

	if (!weapon)
		return FALSE;
	/* (a little above its middle, which may be in the ground's face) */
	vr_reach_weapon_ends(weapon_index, &butt, &muzzle);
	midpoint3d(&butt, &muzzle, &seen);
	seen.z += NETWORK_VR_SEEN_ABOVE;
	vector_from_points3d(eyes, &seen, &to_seen);
	if (dot_product3d(&to_seen, &to_seen) > NETWORK_VR_PULL_REACH * NETWORK_VR_PULL_REACH)
		return FALSE;
	return !collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		eyes, &to_seen, unit_index, &collision);
}

static void network_vr_grab_refused(short player_index, long weapon_index, char const *why)
{
	platform_log("network vr: player %d's hand did not take weapon %08lx: %s", player_index, weapon_index, why);
}

/* the weapon in the slot laid down where the other lies and that one added
in its stead, one act: the one in hand if it is that one, which the new one
then is. Not added after all (the game's rules): the first taken up again */
static boolean network_vr_exchange(long unit_index, long weapon_index, short lay)
{
	struct unit_datum *unit = unit_get(unit_index);
	long old_index = unit_inventory_get_weapon(unit_index, lay);
	struct object_datum const *weapon = object_get(weapon_index);
	real_point3d position = weapon->object.position;
	real_vector3d forward = weapon->object.forward, up = weapon->object.up, velocity;
	boolean in_hand = lay == unit->unit.current_weapon_index, added;
	short slot;

	if (old_index == NONE || !infection_allow_weapon_drop(unit_index, old_index) ||
		!(in_hand ? unit_drop_current_weapon(unit_index, TRUE) : unit_drop_inventory_slot(unit_index, lay)))
	{
		return FALSE;
	}
	added = unit_add_weapon_to_inventory(unit_index, weapon_index, _unit_add_weapon_normal);
	/* (the game may have deleted it: one that cannot be fired) */
	if (!added && object_try_and_get(old_index))
		unit_add_weapon_to_inventory(unit_index, old_index, _unit_add_weapon_normal);
	for (slot = 0; in_hand && slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		long held = unit_inventory_get_weapon(unit_index, slot);

		if (held != NONE && held == (added ? weapon_index : old_index))
			unit->unit.desired_weapon_index = slot;
	}
	if (added && object_try_and_get(old_index))
	{
		position.z += NETWORK_VR_LAID_ABOVE;
		object_set_position(old_index, &position, &forward, &up);
		object_get_velocities(old_index, &velocity, NULL);
		velocity.i = -velocity.i;
		velocity.j = -velocity.j;
		velocity.k = -velocity.k;
		item_accelerate(old_index, &velocity, FALSE);
	}
	return added;
}

/* the player's hand takes the weapon on the ground: on foot, alive,
carrying four with a slot free or one laid down for it (`lay`: the slot of
the weapon that hand holds), not oftener than every
NETWORK_VR_GRAB_TICKS; another machine's player by its pose, the hand
empty (the main one bare, the other holding nothing) or holding `lay`, and within
NETWORK_VR_GRAB_REACH of the weapon along its length, or, pulled, the
weapon in sight of the posed eyes within NETWORK_VR_PULL_REACH
(network_vr_pull_sight; a player of this machine's has no pose here: its
hand and eyes are its own). Added as the game adds one, readied by nothing
(_unit_add_weapon_normal): the player's machine puts it in the hand
(vr_view.c, vr_places.c) */
static boolean network_vr_grab_weapon(short player_index, long weapon_index, short hand, boolean pulled,
	short lay)
{
	struct player_datum *player = player_index >= 0 && player_index < MAXIMUM_TRACKED_PLAYERS ?
		distributed_player((byte)player_index) : NULL;
	struct unit_datum *unit = player ? unit_try_and_get(player->unit_index) : NULL;
	struct item_datum *item;
	struct network_vr_pose const *pose;
	long now = game_time_get();

	if (!unit || hand < 0 || hand > 1 || unit->object.parent_object_index != NONE ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || !network_vr_carries_four(player->unit_index) ||
		(lay == NONE && unit_get_weapon_count(player->unit_index) >= MAXIMUM_WEAPONS_PER_UNIT) ||
		(network_vr_grab_times[player_index] != NONE && now >= network_vr_grab_times[player_index] &&
			now - network_vr_grab_times[player_index] < NETWORK_VR_GRAB_TICKS))
	{
		network_vr_grab_refused(player_index, weapon_index,
			!unit ? "no unit" : unit->object.parent_object_index != NONE ? "riding" :
			TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ? "dead" :
			!network_vr_carries_four(player->unit_index) ? "carrying two" :
			lay == NONE && unit_get_weapon_count(player->unit_index) >= MAXIMUM_WEAPONS_PER_UNIT ? "carrying four" :
			"too soon");
		return FALSE;
	}
	item = distributed_object_index_valid(weapon_index) ?
		(struct item_datum *)object_try_and_get_and_verify_type(weapon_index, _object_mask_weapon) : NULL;
	if (!item || item->object.parent_object_index != NONE ||
		!TEST_FLAG(item->object.flags, _object_connected_to_map_bit) ||
		TEST_FLAG(item->item.flags, _item_attached_to_unit_bit) || !unit_can_use_weapon(player->unit_index, weapon_index))
	{
		network_vr_grab_refused(player_index, weapon_index, "the weapon (none, held, or not the unit's to use)");
		return FALSE;
	}
	if (!distributed_player_is_local(unit->unit.player_index))
	{
		real_point3d grip, butt, muzzle, eyes;
		short main_hand;

		pose = network_vr_pose_get(unit->unit.player_index);
		if (!pose || !TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + hand))
		{
			network_vr_grab_refused(player_index, weapon_index, "no pose of the hand");
			return FALSE;
		}
		main_hand = TEST_FLAG(pose->flags, _network_vr_pose_left_handed_bit) ? 0 : 1;
		if (hand != main_hand ? pose->off_slot != lay :
			TEST_FLAG(pose->flags, _network_vr_pose_bare_bit) ? lay != NONE :
			lay == NONE || (lay != unit->unit.current_weapon_index && lay != unit->unit.desired_weapon_index))
		{
			network_vr_grab_refused(player_index, weapon_index,
				lay == NONE ? "the hand holds one" : "the hand does not hold the one to lay down");
			return FALSE;
		}
		if (pulled)
		{
			point_from_line3d(&unit->object.position, &pose->head, 1.0f, &eyes);
			if (!network_vr_pull_sight(&eyes, weapon_index, player->unit_index))
			{
				network_vr_grab_refused(player_index, weapon_index, "pulled from out of sight or reach");
				return FALSE;
			}
		}
		else
		{
			point_from_line3d(&unit->object.position, &pose->hands[hand], 1.0f, &grip);
			vr_reach_weapon_ends(weapon_index, &butt, &muzzle);
			if (network_vr_segment_distance_squared(&grip, &butt, &muzzle) >
				NETWORK_VR_GRAB_REACH * NETWORK_VR_GRAB_REACH)
			{
				network_vr_grab_refused(player_index, weapon_index, "out of the hand's reach");
				return FALSE;
			}
		}
	}
	if (!(lay != NONE ? network_vr_exchange(player->unit_index, weapon_index, lay) :
		unit_add_weapon_to_inventory(player->unit_index, weapon_index, _unit_add_weapon_normal)))
	{
		network_vr_grab_refused(player_index, weapon_index, "not added (the game's rules)");
		return FALSE;
	}
	network_vr_grab_times[player_index] = now;
	hud_picked_up_weapon(player->local_player_index, item->definition_index);
	if (player->local_player_index == NONE)
		network_distributed_player_picked_up(player_index, NETWORK_VR_PICKUP_WEAPON, item->definition_index, 0);
	return TRUE;
}

void network_vr_grab(long player, long weapon_index, short hand, boolean pulled, short lay)
{
	struct distributed_vr_grab_message message;
	short player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player);

	if (player == NONE || player_index >= MAXIMUM_TRACKED_PLAYERS || !game_in_progress() || hand < 0 || hand > 1 ||
		lay < NONE || lay >= MAXIMUM_WEAPONS_PER_UNIT)
	{
		return;
	}
	/* (a local game's server, which takes no one else, plays by a VR
	server's rules too: vr_rules_active) */
	if (game_connection() == _game_connection_local ||
		(game_connection() == _game_connection_network_server && (network_vr_server() || vr_rules_active())))
	{
		network_vr_grab_weapon(player_index, weapon_index, hand, pulled, lay);
	}
	else if (game_connection() == _game_connection_network_client && network_vr_server())
	{
		csmemset(&message, 0, sizeof(message));
		message.entry.player_index = (byte)player_index;
		message.entry.flags = (byte)((hand == 0 ? FLAG(_network_vr_grab_left_hand_bit) : 0) |
			(pulled ? FLAG(_network_vr_grab_pulled_bit) : 0));
		message.entry.lay = (word)(lay + 1);
		message.entry.weapon_index = weapon_index;
		distributed_send(&message, _distributed_message_vr_grab, 1, sizeof(message), _distributed_to_host_reliably);
	}
}

void network_vr_handle_grab(long machine_index, void const *entries, short count, boolean stream)
{
	struct distributed_vr_grab entry;
	short hand;
	boolean pulled;

	if (count != 1 || !stream || !network_vr_server())
		return;
	csmemcpy(&entry, entries, sizeof(entry));
	if (entry.player_index >= MAXIMUM_TRACKED_PLAYERS || entry.flags >= FLAG(NUMBER_OF_NETWORK_VR_GRAB_BITS) ||
		entry.lay > MAXIMUM_WEAPONS_PER_UNIT ||
		distributed_player_from_byte(entry.player_index) == NONE ||
		!distributed_machine_has_player(machine_index, entry.player_index))
	{
		return;
	}
	hand = TEST_FLAG(entry.flags, _network_vr_grab_left_hand_bit) ? 0 : 1;
	pulled = TEST_FLAG(entry.flags, _network_vr_grab_pulled_bit);
	if (network_vr_grab_weapon(entry.player_index, entry.weapon_index, hand, pulled, (short)(entry.lay - 1)))
	{
		platform_log("network vr: player %d %s weapon %08lx with the %s hand%s", entry.player_index,
			pulled ? "pulled" : "took", entry.weapon_index, hand ? "right" : "left",
			entry.lay ? ", its own laid down there" : "");
	}
}
