/*
VR_PUNCH.H

What a headset's player's closed fist does to what it hits (vr_punch.c).
*/

#ifndef VR_PUNCH_H
#define VR_PUNCH_H

#include "math/real_math.h"
#include "vr_melee.h"

/* the hand's fist has struck what it `touch`es, at this velocity (the
world's axes, metres a second): the next tick's blow */
void vr_punch_strikes(int hand, struct vr_melee_touch const *touch, real_vector3d const *velocity);
/* a new map, or a game loaded */
void vr_punch_reset(void);

#endif
