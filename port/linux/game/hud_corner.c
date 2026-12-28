/*
HUD_CORNER.C

A weapon's HUD is laid out from the screen's top left corner by its tag. A
headset's player with a weapon in each hand has two: the left hand's stays
there, the right hand's is drawn at the bottom right, where the game has
nothing. Anchored there element by element it would come out turned inside
out, so the whole group is moved: how far it reaches is found as it is drawn
and moves the next frame's.
*/

#include "cseries.h"
#include "math/real_math.h"
#include "hud_corner.h"

/* until a HUD's own reach is known: about the largest (the frame's units) */
#define HUD_CORNER_ACROSS 150.0f
#define HUD_CORNER_DOWN 64.0f

static struct
{
	boolean moving;
	long hud_index;
	/* the group's least and most, right and down from the frame's top left:
	last frame's, and this one's so far */
	real_rectangle2d reach;
	real_rectangle2d now;
	boolean any;
	/* the element last asked about is not of the group, and stays */
	boolean apart;
	/* the element last moved: where it was */
	real_point2d last;
} hud_corner = { FALSE, NONE };

void hud_corner_begin(
	long hud_index)
{
	if (hud_corner.hud_index != hud_index)
	{
		hud_corner.hud_index = hud_index;
		hud_corner.reach.x0 = hud_corner.reach.y0 = 0.0f;
		hud_corner.reach.x1 = HUD_CORNER_ACROSS;
		hud_corner.reach.y1 = HUD_CORNER_DOWN;
	}
	hud_corner.moving = TRUE;
	hud_corner.any = FALSE;
}

void hud_corner_end(
	void)
{
	if (hud_corner.any)
		hud_corner.reach = hud_corner.now;
	hud_corner.moving = FALSE;
}

void hud_corner_point(
	real left,
	real top,
	real width,
	real height,
	real_point2d *point)
{
	if (!hud_corner.moving)
		return;
	/* (the sniper rifle's scope marks are of the same corner, further down:
	every weapon's ammunition is within its first 21 lines) */
	hud_corner.apart = top >= HUD_CORNER_DOWN;
	if (hud_corner.apart)
		return;
	if (!hud_corner.any)
	{
		hud_corner.any = TRUE;
		hud_corner.now.x0 = left;
		hud_corner.now.y0 = top;
		hud_corner.now.x1 = left;
		hud_corner.now.y1 = top;
	}
	hud_corner.last.x = left;
	hud_corner.last.y = top;
	hud_corner.now.x0 = MIN(hud_corner.now.x0, left);
	hud_corner.now.y0 = MIN(hud_corner.now.y0, top);
	point->x += width - hud_corner.reach.x0 - hud_corner.reach.x1;
	point->y += height - hud_corner.reach.y0 - hud_corner.reach.y1;
}

void hud_corner_piece(
	real across,
	real down)
{
	if (!hud_corner.moving || !hud_corner.any || hud_corner.apart)
		return;
	hud_corner.now.x1 = MAX(hud_corner.now.x1, hud_corner.last.x + across);
	hud_corner.now.y1 = MAX(hud_corner.now.y1, hud_corner.last.y + down);
}
