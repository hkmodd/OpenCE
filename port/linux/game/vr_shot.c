/*
VR_SHOT.C

Where a shot of a weapon in a headset's hand starts: on its barrel's own line,
always, so that it goes through the middle of the crosshair and where the
barrel points, however near what it hits is. At the muzzle; or, with that in a
wall or in a foe, at the last of the barrel that is out of it and that the eyes
see, so that a hand reaches no further than the shot it fires and what the
barrel is in is what is hit.

(It was where the line from the eyes to the muzzle met the wall. That is off
the barrel's line, toward the eyes: a rifle at the hip with 30 cm of it in a
wall hit 10 cm over where it pointed.)
*/

#include "vr_shot.h"

#include <math.h>

/* the barrel's last part the eyes see, looked for in halves: 1.5 m of it to
half a centimetre */
#define VR_SHOT_HALVES 8

static void vr_shot_along(
	float const from[3],
	float const forward[3],
	float distance,
	float point[3])
{
	int axis;

	for (axis = 0; axis < 3; axis++)
		point[axis] = from[axis] + forward[axis] * distance;
}

/* how far from `from` toward `to` nothing is in the way, short of what is;
negative: all of it */
static float vr_shot_clear(
	vr_shot_meets_function meets,
	void const *world,
	float const from[3],
	float const to[3],
	float way[3])
{
	float step[3], length, part = 1.0f;
	int axis;

	for (axis = 0; axis < 3; axis++)
		step[axis] = to[axis] - from[axis];
	length = (float)sqrt(step[0] * step[0] + step[1] * step[1] + step[2] * step[2]);
	if (!(length > 1e-5f) || !meets(world, from, step, &part))
		return -1.0f;
	for (axis = 0; axis < 3; axis++)
		way[axis] = step[axis] / length;
	length = length * part - VR_SHOT_SHORT;
	return length > 0.0f ? length : 0.0f;
}

void vr_shot_start(
	vr_shot_meets_function meets,
	void const *world,
	float const eyes[3],
	float const hand[3],
	float const muzzle[3],
	float const forward[3],
	float origin[3])
{
	float breech[3], way[3], length = 0.0f, clear, seen;
	int axis, half;

	/* (the barrel from beside the hand on) */
	for (axis = 0; axis < 3; axis++)
		length += (muzzle[axis] - hand[axis]) * forward[axis];
	length = length > 0.0f ? length : 0.0f;
	vr_shot_along(muzzle, forward, -length, breech);
	/* (the hand itself is in or behind something: no part of the barrel is
	the eyes' to shoot from) */
	clear = vr_shot_clear(meets, world, eyes, breech, way);
	if (clear >= 0.0f)
	{
		vr_shot_along(eyes, way, clear, origin);
		return;
	}
	clear = vr_shot_clear(meets, world, breech, muzzle, way);
	if (clear >= 0.0f)
		length = clear;
	vr_shot_along(breech, forward, length, origin);
	if (vr_shot_clear(meets, world, eyes, origin, way) < 0.0f)
		return;
	for (seen = 0.0f, half = 0; half < VR_SHOT_HALVES; half++)
	{
		float middle = (seen + length) * 0.5f;

		vr_shot_along(breech, forward, middle, origin);
		if (vr_shot_clear(meets, world, eyes, origin, way) < 0.0f)
			seen = middle;
		else
			length = middle;
	}
	vr_shot_along(breech, forward, seen, origin);
}
