/*
VR_CROUCH.C

The crouch of a player who bends their knees. The unit has two heights, the
player any: past VR_CROUCH_DEPTH the unit crouches, as by the button. The eyes
are the head's own all the while. They were the lower of the head's and of the
game's crouching camera's, 82 cm under its standing one: half way up again, at
the player's own pace, they stayed down, and rose once the unit had been told
to stand (the head 25 cm short of it) and had stood, a third of a second
later.

The unit is told to stand as the head is on its way: where it will be in
VR_CROUCH_LEAD, what the unit takes to stand (two ticks to hear of it, six to
do it), is above the crouch. A head that shifts in a crouch is slower, or will
not be that high.
*/

#include "vr_crouch.h"

#ifndef HALO_GLES

#include <math.h>
#include <string.h>

/* the head this far below standing crouches, and back above this rises
(metres) */
#define VR_CROUCH_DEPTH 0.30f
#define VR_CROUCH_RISE 0.25f
/* getting up: at least so fast (metres a second), and seen so far ahead
(seconds); a head that rises no faster than this may crouch */
#define VR_CROUCH_UP 0.6f
#define VR_CROUCH_LEAD 0.25f
#define VR_CROUCH_STILL 0.2f
/* the head's speed is smoothed over this (seconds), and no head is as fast as
this (metres a second): the tracking jumped */
#define VR_CROUCH_SMOOTH 0.04f
#define VR_CROUCH_TRACKING 4.0f
/* the unit's crouch begins this long after the head's at most (seconds) */
#define VR_CROUCH_EXPECTED 0.3f

int vr_crouch_head(struct vr_crouch *crouch, float under, float seconds)
{
	float speed = crouch->followed && seconds > 0.0f ? (crouch->under - under) / seconds : 0.0f;

	if (fabsf(speed) > VR_CROUCH_TRACKING)
		speed = crouch->rising = 0.0f;
	crouch->rising += (speed - crouch->rising) * (seconds < VR_CROUCH_SMOOTH ? seconds / VR_CROUCH_SMOOTH : 1.0f);
	crouch->under = under;
	crouch->followed = 1;
	if (crouch->crouched)
	{
		crouch->crouched = under > VR_CROUCH_RISE && !(crouch->rising > VR_CROUCH_UP &&
			under - crouch->rising * VR_CROUCH_LEAD < VR_CROUCH_RISE);
	}
	else
	{
		crouch->crouched = under > VR_CROUCH_DEPTH && crouch->rising < VR_CROUCH_STILL;
	}
	return crouch->crouched;
}

float vr_crouch_share(struct vr_crouch_eyes *eyes, float crouch, int head, int button, float rate, float seconds)
{
	float wanted, step = rate * seconds;

	eyes->expected = head ? VR_CROUCH_EXPECTED : eyes->expected - seconds;
	/* (a unit under a ceiling stays crouched after the head has risen: still
	the head's) */
	if (button || (!head && crouch <= 0.0f && eyes->expected <= 0.0f))
		eyes->by_head = 0;
	else if (head)
		eyes->by_head = 1;
	wanted = eyes->by_head ? 0.0f : 1.0f;
	/* (the button let go in the head's crouch, or pressed in it: eased, as the
	unit's own is) */
	if (crouch <= 0.0f || fabsf(wanted - eyes->share) <= step)
		eyes->share = wanted;
	else
		eyes->share += wanted > eyes->share ? step : -step;
	return eyes->share;
}

#endif
