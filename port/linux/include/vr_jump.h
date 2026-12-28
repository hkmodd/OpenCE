/*
VR_JUMP.H

The headset's player jumps, and so does the Chief (vr.jump_gesture;
port/linux/src/vr_jump.c, called by vr_input.c). Told by the head's height
alone, before the feet leave the floor: the Chief takes a tick or two to
leave it.
*/

#ifndef __VR_JUMP_H
#define __VR_JUMP_H

#define VR_JUMP_FRAMES 16

/* all zero before the first frame */
struct vr_jump
{
	/* the head's last heights over its standing one (metres) and each
	frame's length (seconds), the newest at `newest` */
	float heights[VR_JUMP_FRAMES], lengths[VR_JUMP_FRAMES];
	int newest, count;
	/* the height the player rests at, a little under standing (0: standing);
	lowered from there, how low, and for how long */
	float rest, lowest, lowered_seconds;
	/* how long the head has been calm, and the seconds since the last jump;
	how long it has been followed */
	float calm_seconds, since_seconds, followed_seconds;
	int jumped;
};

/* the height of the head as it would be held level: a nod turns it about the
neck, which lowers the eyes and is no bending of the knees */
float vr_jump_height(float const position[3], float const orientation[4]);
/* a frame of a player on foot, the head `over` its standing height
(negative: under it): whether a jump begins. Running (vr_run.h) the head
bobs: the knees' dip counts for none, and a flight must be higher */
int vr_jump_update(struct vr_jump *jump, float over, int running, float seconds);

#endif
