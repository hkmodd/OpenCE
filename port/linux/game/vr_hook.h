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
	/* the arm steers the flight (vr.hook_steer) */
	boolean steers;
	/* the yaw of the player's room in the world: a turn by the stick turns the
	hands with it */
	real heading;
	real_point3d head;
	struct
	{
		boolean valid;
		/* not seen just now, only kept where it was: it pulls nothing */
		boolean kept;
		real_point3d place;
		/* along it the hand points */
		real_vector3d aim;
	} hand[2];
};

/* a new map, or a game's state loaded */
void vr_hook_reset(void);
/* the players are back at a checkpoint: nothing holds, no fall is the hook's any
more (one that the game's clock does not show: a network game's) */
void vr_hook_checkpoint(void);
/* the object that a hand's hook holds in the world, no item (NONE: none), as of
the last tick; all let go, for the player holds on by themselves (vr_board.c);
and falls do no harm for a while, as after the hook */
long vr_hook_holds(int hand);
/* ... and whether it holds in the level */
boolean vr_hook_holds_level(int hand);
void vr_hook_release(void);
void vr_hook_soften(long unit_index);
/* how fast a body lands with no harm, and on its feet (world units a tick) */
struct biped_datum;
real vr_hook_unhurt(struct biped_datum const *biped);
/* once a frame, the hands placed */
void vr_hook_frame(struct vr_hook_hands const *hands);
/* a hand's hook as it is to be seen (vr_hook_draw.c) */
struct vr_hook_shown
{
	/* the hand aims, and would reach what is there */
	boolean aims, in_reach;
	/* how much of its mark shows (0 to 1) */
	real mark_shown;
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
/* a hand's cable as anyone who sees the player draws it: where its claw is, and
the way there from the hand, the bends round the corners it met first and the
claw last. A plain structure, the same between frames till a tick changes it */
#define VR_HOOK_CABLE_POINTS 21
enum
{
	_vr_hook_cable_none,
	/* the claw flies, holds, and goes back */
	_vr_hook_cable_flies,
	_vr_hook_cable_holds,
	_vr_hook_cable_returns,
};
struct vr_hook_cable
{
	short state;
	/* (at least the claw, while there is a cable) */
	short point_count;
	real_point3d points[VR_HOOK_CABLE_POINTS];
};
/* FALSE: none is out */
boolean vr_hook_cable(short hand, struct vr_hook_cable *cable);
/* and from another place than the hand's own: the launcher's muzzle */
boolean vr_hook_cable_from(int hand, real_point3d const *from, struct vr_hook_cable *cable);
/* world units a metre as the player sees them; 0: no frame yet */
real vr_hook_metre(void);
/* the hook holds the player, or did till they touch the ground */
boolean vr_hook_flying(void);

/* vr_view.c: the weapon, this near, flies the rest of the way into the
hand; FALSE if the hand takes none */
boolean vr_hook_brings(long weapon_index, int hand);

#endif

#endif
