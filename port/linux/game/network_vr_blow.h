/*
NETWORK_VR_BLOW.H

A headset's player's fist or blade in another's co-op game by a VR server's
rules (network_vr_blow.c).
*/

#ifndef NETWORK_VR_BLOW_H
#define NETWORK_VR_BLOW_H

#include "math/real_math.h"

struct network_vr_blow
{
	/* the energy sword's, else a closed fist's */
	boolean blade;
	short hand;
	/* (NONE: a pane of glass) */
	long object_index;
	/* what is struck, from the object's origin, or the player's unit's for a
	pane (the world's axes) */
	real_vector3d place;
	/* a fist's velocity (world units a tick), or the way a blade went */
	real_vector3d way;
	/* a blade's: how many of its whole blows (a fist's is told by its speed) */
	real share;
};

/* what is struck lies no further than this out of the object, nor from the
player's posed head, nor from their hand (a fist's, a blade's): world units,
60 cm, 3 m, 1.4 m and 2.4 m, with room for a pose's age */
#define NETWORK_VR_BLOW_NEAR 0.2f
#define NETWORK_VR_BLOW_REACH 1.0f
#define NETWORK_VR_BLOW_FIST 0.46f
#define NETWORK_VR_BLOW_BLADE 0.79f
/* a player's blows, in the game's own: so many at once, and so many more a
second (six of a fist's a second at half its strength: 11, for as long as an arm
lasts); and no more are looked at in a second than these */
#define NETWORK_VR_BLOW_PURSE 8.0f
#define NETWORK_VR_BLOW_EARNS 11.0f
#define NETWORK_VR_BLOW_TRIES 40

/* a new game */
void network_vr_blow_reset(void);
/* this machine's players' blows are its host's to deal, which takes them */
boolean network_vr_blow_asks(void);
/* (such a machine) its player's blow, told to the host */
void network_vr_blow_send(long unit_index, struct network_vr_blow const *blow);
/* a wire entry's size, and the host's handler */
word network_vr_blow_entry_size(void);
void network_vr_blow_handle(long machine_index, void const *entries, short count, boolean stream);
/* network_damage.c: the host deals what follows of a client's player's, which
no machine reports */
void network_damage_vr_dealing(boolean dealing);

#endif
