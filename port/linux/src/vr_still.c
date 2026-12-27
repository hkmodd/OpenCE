/*
VR_STILL.C

The edges of the headset's view held still while the game moves it
(display.vr, vr.still_edges), against motion sickness.

What makes a player sick is mostly the world's flow past the edges of the
eyes while the body feels none. A vignette hides it, and the view with it.
Here the edges still show the world, but as from a place that stands still in
the player's room: a picture of the eye's edges is kept every VR_STILL_PERIOD,
turned against the head so that it stays where it was about the player, and
fades into the next. The world there changes and never flows. The middle,
which the player looks at and aims by, is the game's own, every frame.

The idea of edges that move by steps is Nie and others' ("Peripheral
Teleportation", IEEE VR 2025), who draw the world from two more cameras, one
where the player will be. This takes the pictures the game has drawn, so that
the world is not drawn again; its edges are a period late instead, always by
as much: the older picture is as good as gone when the newest is a period old.

What is near (the hands, the weapon, a vehicle's inside) moves with the
player, and is the game's own at the edges too (vr_openxr.c).
*/

#include "vr_still.h"

#include <math.h>

void vr_still_step(struct vr_still *still, float amount, float seconds, int cut)
{
	still->take = -1;
	if (cut || !(amount > 0.0f))
	{
		still->held = 0;
		still->fade = 1.0f;
		return;
	}
	if (seconds > 0.0f)
		still->age += seconds;
	if (!still->held || still->age >= VR_STILL_PERIOD)
	{
		/* (after a frame longer than a period, from now) */
		still->age = still->held && still->age < 2.0f * VR_STILL_PERIOD ? still->age - VR_STILL_PERIOD : 0.0f;
		still->newest = still->held ? !still->newest : 0;
		still->take = still->newest;
		still->held = still->held ? 2 : 1;
	}
	still->fade = still->held == 2 ? still->age / VR_STILL_PERIOD : 1.0f;
}

void vr_still_field(float amount, float turn, float middle[3], float cosines[2])
{
	float edge, side;

	amount = amount > 0.0f ? amount < 1.0f ? amount : 1.0f : 0.0f;
	turn = turn > -1.0f ? turn < 1.0f ? turn : 1.0f : -1.0f;
	edge = VR_STILL_OPEN + (VR_STILL_CLOSED - VR_STILL_OPEN) * amount;
	side = turn * amount * VR_STILL_AHEAD;
	middle[0] = -(float)sin(side);
	middle[1] = 0.0f;
	middle[2] = -(float)cos(side);
	cosines[0] = (float)cos(edge);
	cosines[1] = (float)cos(edge + VR_STILL_SOFT);
}
