/*
VR_PUNCH.H

What a headset's player's closed fist does to what it hits (vr_punch.c).
*/

#ifndef VR_PUNCH_H
#define VR_PUNCH_H

#include "math/real_math.h"
#include "vr_melee.h"

/* bodies in the air of a punch, at once */
#define VR_PUNCH_THROWN 8

/* a body that a punch threw */
struct vr_punch_body
{
	/* (NONE: none) */
	long unit_index;
	/* whose blow threw it, and its damage */
	long thrower_index;
	long damage_index;
	/* its velocity as last seen (world units a tick), and for how long */
	real_vector3d velocity;
	short ticks;
};

/* the hand's fist has struck what it `touch`es, at this velocity (the
world's axes, metres a second): the next tick's blow */
void vr_punch_strikes(int hand, struct vr_melee_touch const *touch, real_vector3d const *velocity);
/* how much of the way a body still has as it runs into another (`passed`, of
its velocity) and the blow that is (the times the game's own; 0: none), at
`speed` metres a second */
real vr_punch_bowls(real speed, real *passed);
/* the blow (as above) of a thrown body whose speed falls from `before` to
`after` in a tick, metres a second: a wall's */
real vr_punch_crashes(real before, real after);
/* a new map, or a game loaded */
void vr_punch_reset(void);

#endif
