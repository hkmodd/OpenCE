/*
VR_HOOK.H

The grappling hook of a headset's player (vr.hook; vr_hook.c).
*/

#ifndef VR_HOOK_H
#define VR_HOOK_H

#ifndef HALO_GLES

#include "math/real_math.h"

/* the player's hands this frame, in the world */
struct vr_hook_hands
{
	long unit_index;
	/* the game's units a metre; the frame's length (seconds) */
	real metre, seconds;
	real_point3d head;
	struct
	{
		boolean valid;
		real_point3d place;
		/* along it the hand points */
		real_vector3d aim;
	} hand[2];
};

/* a new map, or a game's state loaded */
void vr_hook_reset(void);
/* once a frame, the hands placed */
void vr_hook_frame(struct vr_hook_hands const *hands);
/* the hook holds the player, or did till they touch the ground */
boolean vr_hook_flying(void);

/* vr_view.c: the weapon, this near, flies the rest of the way into the
hand; FALSE if the hand takes none */
boolean vr_hook_brings(long weapon_index, int hand);

#endif

#endif
