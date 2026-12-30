/*
VR_SHOT.H

Where a shot of a weapon in a headset's hand starts (vr_shot.c).
*/

#ifndef VR_SHOT_H
#define VR_SHOT_H

/* how far short of what is in its way a shot starts (world units) */
#define VR_SHOT_SHORT 0.01f

/* whether something is between `from` and `from` + `step`; how much of `step`
is before it (`part`, 0 to 1) */
typedef int (*vr_shot_meets_function)(void const *world, float const from[3], float const step[3], float *part);

/* `origin` for the weapon whose barrel ends at `muzzle` and points `forward`
(1 long), held at `hand`, before the `eyes`: all in world units */
void vr_shot_start(vr_shot_meets_function meets, void const *world, float const eyes[3], float const hand[3],
	float const muzzle[3], float const forward[3], float origin[3]);

#endif
