/*
VR_REACH.H

A weapon on the ground as a headset's player's hand reaches for it: where it
lies, end to end, and how well a hand points at it (vr_reach.c).
*/

#ifndef __VR_REACH_H
#define __VR_REACH_H

/* the weapon's two ends in the world, its butt and its muzzle, along the
middle of what of it is solid (its collision model's vertices; without one,
its origin and the far side of its bounding sphere's centre): the same on
every machine, for a hand's reach and the host's check of it */
void vr_reach_weapon_ends(long weapon_index, real_point3d *butt, real_point3d *muzzle);

/* past this a hand does not point at a weapon at all */
#define VR_REACH_NONE 1000.0f
/* how well a hand at `hand`, its pointing `aim`, the player's eyes at
`eyes`, looking along `looking`, points at the weapon that lies from `butt`
to `muzzle` (`metre`: a metre in world units): the lower, the better, or
VR_REACH_NONE. `nearest`: the part of the weapon it points at */
real vr_reach_cost(real_point3d const *eyes, real_vector3d const *looking, real_point3d const *hand,
	real_vector3d const *aim, real_point3d const *butt, real_point3d const *muzzle, real metre,
	real_point3d *nearest);

#endif
