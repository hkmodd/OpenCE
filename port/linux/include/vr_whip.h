/*
VR_WHIP.H

A weapon whipped in its own hand (vr.reload_gesture; port/linux/src/vr_whip.c,
called by vr_input.c): the wrist's sharp stroke down, stopped short. It
reloads a weapon the other hand cannot, and works a pump with one hand.
*/

#ifndef __VR_WHIP_H
#define __VR_WHIP_H

/* a hand's last frames (a ring; 0.35 s at 90 a second): how it turned in
each about its own three axes (radians, up over 0 about the first), how far it
went (metres) and how long it took */
#define VR_WHIP_TRACE 32
struct vr_whip_frame
{
	float turn[3];
	float gone;
	float seconds;
};

/* all zero before the first frame, and after a jump of the hand's place */
struct vr_whip
{
	struct vr_whip_frame trace[VR_WHIP_TRACE];
	int count;
	/* its last pointing */
	float last[4];
	/* the stroke down that goes on: its fastest (radians a second), about the
	side to side and in all, and how long ago; 0, none */
	float fastest, fastest_all, since;
	/* no other whip for this long (seconds) */
	float wait;
};

/* a frame of a tracked hand: where it points and how far it went; `eager`,
its weapon is empty, and a weaker stroke will do. TRUE as a whip stops: the
stroke is then over, whether or not the caller takes it */
int vr_whip_update(struct vr_whip *whip, float const pointing[4], float gone, int eager, float seconds);
/* the hand is not seen, or is somewhere else: what it did before is over */
void vr_whip_lost(struct vr_whip *whip);

/* the arms of who walks or runs swing one against the other: how much the two
hands' speeds up and down do so of late (`against`, zero before the first
frame, eased; metres a second, squared), and whether it is that */
int vr_whip_arms_swing(float *against, float left_up, float right_up, float seconds);

#endif
