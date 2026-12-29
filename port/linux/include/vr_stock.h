/*
VR_STOCK.H

A long weapon in both hands, its stock at the shoulder (vr_stock.c). No game
types, so that the tests build it alone.
*/

#ifndef VR_STOCK_H
#define VR_STOCK_H

struct vr_frame;

struct vr_stock
{
	int valid;
	unsigned long frame;
	/* the way from the handle to the fore-end, as steadied; and, of the frame
	before, as the hands had it and as it lay from the shoulder */
	float way[3], hands[3], line[3];
	/* how the hands turn it (radians a second along each axis), their tremor
	left out */
	float turning[3];
	/* how much of the shoulder is in it (0 to 1), and whether it has been said
	to be there */
	float share;
	int settled;
};

/* where the other hand counts as being for the aim: `off`, on its own place's
way from the main hand, steadied while the weapon's stock is near the
shoulder. `both`: the weapon lies from hand to hand (VR_HELD_BOTH); else, and
with a hand unseen, its own place. TRUE as it settles there or has left (the
state's `settled` says which). Once a frame */
int vr_stock_update(struct vr_stock *stock, struct vr_frame const *frame, int left_handed, int both, float off[3]);

#endif
