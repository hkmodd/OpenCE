/*
VR_FLUNG.H

The bodies that a headset's player's blows send through the air (vr_flung.c).
*/

#ifndef VR_FLUNG_H
#define VR_FLUNG_H

#include "math/real_math.h"

/* bodies in the air of a fist, at once */
#define VR_FLUNG_BODIES 8
/* a blade's whole blow sends a body by this (world units a tick, of a weight
of 1): 2.5 m/s */
#define VR_FLUNG_BLADE (2.5f / (3.048f * 30.0f))

/* a body that a unit's closed fist sends off (`velocity`, metres a second;
that damage effect), and one that a whole blow of its blade does, the way it
went */
void vr_flung_by_fist(long unit_index, long object_index, long damage_index, real_vector3d const *velocity,
	boolean foe);
void vr_flung_by_blade(long object_index, real_vector3d const *way);
/* how much of the way between them a body that a player's hook holds comes, the
player the rest (0: none of it, 1: all), by its tag's weight, and by who it is:
no player, none in a seat */
real vr_flung_share_of(real weight);
real vr_flung_share(long object_index);
/* how fast each goes then, metres a second */
real vr_flung_comes_at(real share);
/* a tick of that: drawn to the player's `chest`; TRUE: it is there */
boolean vr_flung_draws(long object_index, real_point3d const *chest, real share);
/* once a tick, before the objects': what the bodies in the air run into */
void vr_flung_tick(void);
/* a new map or game, or back at a checkpoint: none is in the air */
void vr_flung_reset(void);
/* how much of the way a body still has as it runs into another (`passed`, of
its velocity) and the blow that is (the times the game's own; 0: none), at
`speed` metres a second */
real vr_flung_bowls(real speed, real *passed);
/* the blow (as above) of a body in the air whose speed falls from `before` to
`after` in a tick, metres a second: a wall's */
real vr_flung_crashes(real before, real after);

#endif
