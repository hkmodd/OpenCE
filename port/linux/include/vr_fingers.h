/*
VR_FINGERS.H

A hand's fingers as its controller feels them (vr_fingers.c).
*/

#ifndef VR_FINGERS_H
#define VR_FINGERS_H

#include "halo_vr.h"

/* what a controller feels of the hand that holds it: 1 or 0, -1 where it has
no such sensor (the numbers 0 to 1, or below 0) */
struct vr_fingers_felt
{
	/* the index finger on the trigger, or near it; how far it is curled
	there, from pointing along it to flat on it, and how far drawn back */
	int index_touch, index_near;
	float index_curl, index_slide;
	/* the thumb on each of its places (VR_THUMB_STICK and the rest), or near
	any */
	int thumb_touch[VR_THUMB_PLACES], thumb_near;
};

/* nothing felt */
void vr_fingers_unfelt(struct vr_fingers_felt *felt);
/* the hand's index, index_off, thumb and thumb_over, from what is felt and
its trigger, squeeze, stick and buttons */
void vr_fingers_pose(struct vr_hand *hand, struct vr_fingers_felt const *felt);

#endif
