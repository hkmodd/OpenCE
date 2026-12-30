/*
VR_CATCH_LIVE.H

The live grenades about a headset's player: which a hand could catch, the ones
the hands hold, and how they leave them (port/linux/game/vr_catch_live.c, for
vr_view.c and vr_grenades.c).
*/

#ifndef VR_CATCH_LIVE_H
#define VR_CATCH_LIVE_H

/* a frame of the player's hands (the world's) */
struct vr_catch_view
{
	/* NONE: no hand catches, and what is held falls */
	long unit_index;
	real seconds;
	/* how long a metre of the player's is (world units) */
	real metre;
	real_point3d eyes, hand[2];
	boolean valid[2];
	/* where the room's forward points in the world (radians) */
	real heading;
};

/* once a frame, before the world is drawn */
void vr_catch_frame(struct vr_catch_view const *view);
void vr_catch_reset(void);
/* the kind of the live grenade in the hand (the game's: 0 or 1); NONE */
int vr_catch_type(int hand);

#endif
