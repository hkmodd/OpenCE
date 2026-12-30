#ifndef __VR_KEEP_H
#define __VR_KEEP_H
/*
VR_KEEP.H: a hand the headset loses from sight for a moment stays where it
was beside the head (port/linux/src/vr_keep.c).
*/
#include "halo_vr.h"

struct vr_keep
{
	struct
	{
		/* it was seen, and for how long it has not been */
		int known;
		float unseen;
		/* the grip's place from the head's, and in the grip's own axes the
		aim's place from it and turn */
		float from_head[3], aim_from[3], aim_turned[4];
	} hand[VR_HAND_COUNT];
	unsigned long recentres;
};

/* `seconds` since the last frame: the frame's hands not tracked are put
where they are kept, tracked, guessed and `kept` */
void vr_hands_keep(struct vr_keep *keep, struct vr_frame *frame, float seconds);
#endif
