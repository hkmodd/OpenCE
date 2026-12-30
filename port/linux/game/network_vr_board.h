/*
NETWORK_VR_BOARD.H

A headset's player on a foe's vehicle, in a VR server's game: the words of the
ride between the player's machine, the host and the others
(network_vr_board.c; the ride itself is vr_board.c's).
*/

#ifndef NETWORK_VR_BOARD_H
#define NETWORK_VR_BOARD_H

#include "math/real_math.h"

enum
{
	/* the player is on the vehicle, on its left (value 1) or right side; off it,
	at this velocity (its player's machine's word) */
	_network_vr_board_on,
	_network_vr_board_off,
	/* its canopy is open; its driver is thrown, that way and so fast */
	_network_vr_board_open,
	_network_vr_board_throw,
	/* (the host's word) the player has the vehicle, in that seat (value) */
	_network_vr_board_seat,
	NUMBER_OF_NETWORK_VR_BOARD_WORDS
};

struct network_vr_board
{
	short what;
	short value;
	/* which ride of the player's it is, a byte's worth */
	byte count;
	long vehicle_index;
	/* the world's axes (world units a tick) */
	real_vector3d way;
};

/* the words of a player that the host looks at in a second */
#define NETWORK_VR_BOARD_TRIES 20

/* a new game */
void network_vr_board_reset(void);
/* (a client) its own player's ride, told to the host; `way`: NULL for none */
void network_vr_board_send(long unit_index, short what, long vehicle_index, short value, byte count,
	real_vector3d const *way);
/* (a VR server) a player's ride, told to every client; else nothing */
void network_vr_board_tell(long unit_index, short what, long vehicle_index, short value, byte count);
/* a wire entry's size, and the handlers of the host and of a client */
word network_vr_board_entry_size(void);
void network_vr_board_handle_up(long machine_index, void const *entries, short count, boolean stream);
void network_vr_board_handle_down(void const *entries, short count, boolean stream);

#endif
