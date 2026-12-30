/*
VR_CATCH.H

A live grenade caught by a hand, and thrown back (vr.catch): the hand's side
of it (port/linux/src/vr_catch.c, called by vr_input.c). The grenade's own is
port/linux/game/vr_catch_live.c.
*/

#ifndef VR_CATCH_H
#define VR_CATCH_H

#include "halo_vr.h"

struct vr_catch_hand
{
	/* it holds one; the grenade left a hand still closed: that grip is for
	nothing else till it opens */
	int held, spent;
	/* the grip closed so long ago (seconds) */
	float closed;
	/* the view has seen that it holds one (vr_input_catches) */
	int seen;
};

/* all zero before the first frame */
struct vr_catch
{
	struct vr_catch_hand hand[VR_HAND_COUNT];
	/* each hand's catches and throws so far, and the last throw's velocity
	(metres a second, LOCAL's axes) */
	unsigned long catches[VR_HAND_COUNT], throws[VR_HAND_COUNT];
	float velocity[VR_HAND_COUNT][3];
};

/* a frame of one hand, as vr_input.c knows it */
struct vr_catch_now
{
	/* the hand holds nothing else and is at nothing else */
	int free;
	/* the grip as it is, and as it just closed; toggled */
	int closed, pressed, toggle;
	/* a live grenade is at the hand; the one it holds is gone (it went off) */
	int reach, gone;
	/* its velocity of late (metres a second, LOCAL's axes) */
	float const *velocity;
};

/* once a frame, before the grip does anything else; TRUE: just caught */
int vr_catch_update(struct vr_catch *caught, int hand, struct vr_catch_now const *now, float seconds);
/* the grip is the catch's */
int vr_catch_grip(struct vr_catch const *caught, int hand);

#endif
