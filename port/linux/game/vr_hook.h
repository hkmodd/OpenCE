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
/* a hand's hook as it is to be seen (vr_hook_draw.c) */
struct vr_hook_shown
{
	/* the hand aims, and would reach what is there */
	boolean aims, in_reach;
	real_point3d mark;
	real_vector3d mark_normal;
	/* the claw is out of the launcher, so far on its way (0 to 1) to where it
	bites or bit, and holds there */
	boolean out, holds;
	real way;
	real_point3d point;
	real_vector3d normal;
	/* the cable that is out, how much of it hangs loose (world units), and
	how much it carries (0 to 1) */
	real length, slack, load;
	real_point3d hand;
	unsigned long shots;
};
void vr_hook_shown_get(int hand, struct vr_hook_shown *shown);
/* world units a metre as the player sees them; 0: no frame yet */
real vr_hook_metre(void);
/* the hook holds the player, or did till they touch the ground */
boolean vr_hook_flying(void);

/* vr_view.c: the weapon, this near, flies the rest of the way into the
hand; FALSE if the hand takes none */
boolean vr_hook_brings(long weapon_index, int hand);

#endif

#endif
