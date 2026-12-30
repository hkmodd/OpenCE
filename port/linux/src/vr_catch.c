/*
VR_CATCH.C

A grenade that lands at the player's feet, or flies at them, can be taken by an
empty hand and thrown back. It is live: its fuse runs on in the hand.

A thing in flight is by a hand for a few hundredths of a second, and nobody
closes on it as exactly: a grip that closed a little before it came catches it
too. One that has long been closed is a fist, and a fist catches nothing.
*/

#include "vr_catch.h"

#ifndef HALO_GLES

#include <string.h>

/* a grip closed this long before the grenade came still catches it (seconds) */
#define VR_CATCH_EARLY 0.25f

int vr_catch_grip(struct vr_catch const *caught, int hand)
{
	return caught->hand[hand].held || caught->hand[hand].spent;
}

int vr_catch_update(struct vr_catch *caught, int hand, struct vr_catch_now const *now, float seconds)
{
	struct vr_catch_hand *own = &caught->hand[hand];

	if (!now->closed)
		own->spent = 0;
	own->closed = now->pressed ? 0.0f : own->closed + seconds;
	if (own->held)
	{
		if (now->gone)
		{
			own->held = 0;
			own->spent = now->closed && !now->toggle;
		}
		else if (now->toggle ? now->pressed : !now->closed)
		{
			own->held = 0;
			own->spent = now->closed;
			memcpy(caught->velocity[hand], now->velocity, sizeof(caught->velocity[hand]));
			caught->throws[hand]++;
		}
		return 0;
	}
	if (own->spent || !now->free || !now->reach || !now->closed || own->closed > VR_CATCH_EARLY)
		return 0;
	own->held = 1;
	caught->catches[hand]++;
	return 1;
}

#endif
