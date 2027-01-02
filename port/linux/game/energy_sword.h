/*
ENERGY_SWORD.H

The Elites' energy sword as a weapon a headset's player may have (energy_sword.c).
*/

#ifndef __ENERGY_SWORD_H
#define __ENERGY_SWORD_H

#include "math/real_math.h"

/* its blade comes out of the handle in this long, and goes in (seconds) */
#define ENERGY_SWORD_OUT 0.22f
#define ENERGY_SWORD_IN 0.35f

/* the weapon is a map's energy sword as Halo made it: nothing it shoots, no
first-person model, a blow, and it blows up when let go. One a map made its own
weapon of (it has a model for its player) is not */
boolean energy_sword_is(long weapon_index);
/* (weapons.c) one let go stays, for a headset to take: by the VR rules, with
vr.energy_sword */
boolean energy_sword_stays(long weapon_index);
/* (units.c) how a player's unit, which has no way of its own to hold what is
labelled so, holds it (NULL: it does not) */
char const *energy_sword_label(long unit_index, char const *weapon_label);
/* (players.c) not for the unit's player: they have no hands to hold it by */
boolean energy_sword_refused(long unit_index, long weapon_index);
/* how much of its blade is out this frame, 0 (the handle alone) to 1: any
weapon's is 1 */
real energy_sword_blade(long weapon_index);
/* (object_lights.c) how bright its light is for it: more as it comes out */
real energy_sword_light(long weapon_index);
/* (render_interpolation.c) the sword as drawn, its blade as far out as it is */
real_matrix4x3 *energy_sword_node_matrices(long object_index, real_matrix4x3 *nodes, long frame);

#endif
