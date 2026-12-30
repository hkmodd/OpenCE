/*
NETWORK_VR_BOARD.C

The words of a ride on a foe's vehicle (vr_board.c) in a VR server's game. A
client's player's hands are its machine's: that says when the player is on, when
the canopy is open, the driver thrown and the player off again. The host has the
vehicle and who drives it: it takes the word of a player who is that machine's,
alive, on foot, posed by a headset and near its own copy of the vehicle, throws
the driver off and seats the player; and it tells every client who rides what,
so that each has the rider on its own copy. A ride that it does not take it
answers as one that has ended. Each ride of a player has its count, so that no
word of the last one ends the next.

All over the stream, in order. A build with no headset in it has no rides: such
a host answers that each has ended, and such a client leaves a rider where the
host has them.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/players.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "network_distributed.h"
#include "network_vr.h"
#include "network_vr_board.h"
#include "vr_board.h"
#include "halo_vr.h"
#include "objects/objects.h"
#include "units/units.h"

void platform_log(char const *format, ...);

/* ---------- constants */

/* on the wire: a velocity's parts of 1/16384 of a world unit a tick */
#define NETWORK_VR_BOARD_WAY_SCALE 16384.0f

/* ---------- structures */

struct distributed_vr_board
{
	byte player_index;
	byte what;
	byte value;
	byte count;
	long vehicle_index;
	struct distributed_vector way;
	short unused;
};

typedef char network_vr_board_entry_size_assert[sizeof(struct distributed_vr_board) == 16 ? 1 : -1];

struct distributed_vr_board_message
{
	struct distributed_message_header header;
	struct distributed_vr_board entry;
};

/* ---------- globals */

/* each player's words in this second of the game */
static struct
{
	long second;
	short tries;
} network_vr_board_words[MAXIMUM_TRACKED_PLAYERS];

/* ---------- private code */

static boolean network_vr_board_message(
	long unit_index,
	short what,
	long vehicle_index,
	short value,
	byte count,
	real_vector3d const *way,
	struct distributed_vr_board_message *message)
{
	struct unit_datum const *unit = unit_try_and_get(unit_index);

	if (!network_vr_server() || !unit || unit->unit.player_index == NONE)
		return FALSE;
	csmemset(message, 0, sizeof(*message));
	message->entry.player_index = (byte)DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);
	message->entry.what = (byte)what;
	message->entry.value = (byte)value;
	message->entry.count = count;
	message->entry.vehicle_index = vehicle_index;
	if (way)
		distributed_vector_pack(way, NETWORK_VR_BOARD_WAY_SCALE, &message->entry.way);
	return TRUE;
}

/* an entry's word, if it is one, and its player */
static struct player_datum *network_vr_board_read(
	void const *entries,
	short *player_index,
	struct network_vr_board *word)
{
	struct distributed_vr_board entry;

	csmemcpy(&entry, entries, sizeof(entry));
	if (entry.player_index >= MAXIMUM_TRACKED_PLAYERS || entry.what >= NUMBER_OF_NETWORK_VR_BOARD_WORDS ||
		!distributed_object_index_valid(entry.vehicle_index) || distributed_player_from_byte(entry.player_index) == NONE)
	{
		return NULL;
	}
	*player_index = entry.player_index;
	word->what = entry.what;
	word->value = entry.value;
	word->count = entry.count;
	word->vehicle_index = entry.vehicle_index;
	distributed_vector_unpack(&entry.way, NETWORK_VR_BOARD_WAY_SCALE, &word->way);
	return distributed_player(entry.player_index);
}

/* the host has the player on it, or off, by their machine's word */
static boolean network_vr_board_taken(
	struct player_datum const *player,
	short player_index,
	struct network_vr_board const *word)
{
	struct unit_datum const *unit = unit_try_and_get(player->unit_index);

	/* (off, whatever else: a player whose machine has them on nothing is held on
	nothing) */
	if (word->what == _network_vr_board_off)
		return unit && vr_board_guest(player_index, player->unit_index, word);
	return word->what != _network_vr_board_seat && unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit) &&
		unit->object.parent_object_index == NONE && network_vr_pose_get(unit->unit.player_index) &&
		vr_board_guest(player_index, player->unit_index, word);
}

/* ---------- code */

void network_vr_board_reset(
	void)
{
	short index;

	for (index = 0; index < MAXIMUM_TRACKED_PLAYERS; index++)
		network_vr_board_words[index].second = NONE;
}

word network_vr_board_entry_size(
	void)
{
	return (word)sizeof(struct distributed_vr_board);
}

void network_vr_board_send(
	long unit_index,
	short what,
	long vehicle_index,
	short value,
	byte count,
	real_vector3d const *way)
{
	struct distributed_vr_board_message message;

	if (game_connection() == _game_connection_network_client &&
		network_vr_board_message(unit_index, what, vehicle_index, value, count, way, &message))
	{
		distributed_send(&message, _distributed_message_vr_board_up, 1, sizeof(message), _distributed_to_host_reliably);
	}
}

void network_vr_board_tell(
	long unit_index,
	short what,
	long vehicle_index,
	short value,
	byte count)
{
	struct distributed_vr_board_message message;

	if (game_connection() == _game_connection_network_server &&
		network_vr_board_message(unit_index, what, vehicle_index, value, count, NULL, &message))
	{
		distributed_send(&message, _distributed_message_vr_board_down, 1, sizeof(message), _distributed_to_clients_reliably);
	}
}

void network_vr_board_handle_up(
	long machine_index,
	void const *entries,
	short count,
	boolean stream)
{
	struct network_vr_board word;
	struct player_datum *player;
	short player_index;
	long second = game_time_get() / TICKS_PER_SECOND;

	if (count != 1 || !stream || !network_vr_server() || !(player = network_vr_board_read(entries, &player_index, &word)) ||
		!distributed_machine_has_player(machine_index, player_index))
	{
		return;
	}
	if (network_vr_board_words[player_index].second != second)
	{
		network_vr_board_words[player_index].second = second;
		network_vr_board_words[player_index].tries = 0;
	}
	if (network_vr_board_words[player_index].tries >= NETWORK_VR_BOARD_TRIES && word.what != _network_vr_board_off)
		return;
	if (word.what != _network_vr_board_off)
		network_vr_board_words[player_index].tries++;
	if (network_vr_board_taken(player, player_index, &word))
	{
		platform_log("network vr: player %d, ride %d on %08lx: word %d", player_index, (int)word.count, word.vehicle_index,
			(int)word.what);
	}
	else if (word.what == _network_vr_board_on)
	{
		struct distributed_vr_board_message message;

		platform_log("network vr: player %d's ride on %08lx refused", player_index, word.vehicle_index);
		if (network_vr_board_message(player->unit_index, _network_vr_board_off, word.vehicle_index, 0, word.count, NULL, &message))
		{
			distributed_send_to_machine_reliably(machine_index, &message, _distributed_message_vr_board_down, 1,
				sizeof(message));
		}
	}
}

void network_vr_board_handle_down(
	void const *entries,
	short count,
	boolean stream)
{
	struct network_vr_board word;
	struct player_datum *player;
	short player_index;

	if (count != 1 || !stream || !network_vr_server() || !(player = network_vr_board_read(entries, &player_index, &word)) ||
		!unit_try_and_get(player->unit_index))
	{
		return;
	}
	vr_board_told(player_index, player->unit_index, player->local_player_index != NONE, &word);
}
