/*
VR_TANK.C

A tank driver's place and gun in a headset (vr_view.c asks).

The game shuts the campaign's Scorpion's hatch 10 cm over its driver, whom
it only shows from behind: seen from the seat, every way is metal. Its
multiplayer Scorpion seats the driver 29 cm higher and 12 cm further back,
the head out of the hatch, and that is the place found here, from the hull
itself: as high as sees the ground ahead over the hull's front.

The gun points where the tank's aiming animation turns it, which is not
where the game aims: asked for 10 degrees up the Scorpion's barrel points
17 up. The shot leaves along the barrel. The arm being the gun, the game is
asked for what brings the barrel, not the aim, to the arm.
*/

#include <math.h>

#include "vr_tank.h"

#define VR_TANK_DEGREES 0.0174532925f
/* the ground is seen from this far under the level, to 15 degrees each side */
#define VR_TANK_UNDER (7.0f * VR_TANK_DEGREES)
#define VR_TANK_ASIDE (15.0f * VR_TANK_DEGREES)
/* raised at most this much (the turret's overhang, behind, passes 5 cm over
a head there), a step at a time, and set back so much of it */
#define VR_TANK_MOST 0.30f
#define VR_TANK_STEP 0.01f
#define VR_TANK_BACK 0.42f
/* no part of the hull's this near is before the eyes: they are in it */
#define VR_TANK_NEAR 0.02f

/* the gun's error taken off at each look: the Scorpion's barrel moves 1.7
degrees for 1 asked upward, and 1 for 1 the other ways */
#define VR_TANK_GAIN 0.7f
#define VR_TANK_LOOKS 12

static float vr_tank_wrap(
	float angle)
{
	float const half = 180.0f * VR_TANK_DEGREES;

	return angle > half ? angle - 2.0f * half : angle < -half ? angle + 2.0f * half : angle;
}

/* the hull is before eyes moved from where the game has them, that way */
static int vr_tank_meets(
	vr_screen_triangle triangle,
	const void *hull,
	const float eye[3],
	const float way[3])
{
	float corners[3][3];
	long index;

	for (index = 0; triangle(hull, index, corners); index++)
	{
		float from[3], first[3], second[3], across[3], turned[3], over, u, v;
		int axis;

		for (axis = 0; axis < 3; axis++)
		{
			from[axis] = eye[axis] - corners[0][axis];
			first[axis] = corners[1][axis] - corners[0][axis];
			second[axis] = corners[2][axis] - corners[0][axis];
		}
		across[0] = way[1] * second[2] - way[2] * second[1];
		across[1] = way[2] * second[0] - way[0] * second[2];
		across[2] = way[0] * second[1] - way[1] * second[0];
		over = first[0] * across[0] + first[1] * across[1] + first[2] * across[2];
		if (fabsf(over) < 1e-9f)
			continue;
		u = (from[0] * across[0] + from[1] * across[1] + from[2] * across[2]) / over;
		if (u < 0.0f || u > 1.0f)
			continue;
		turned[0] = from[1] * first[2] - from[2] * first[1];
		turned[1] = from[2] * first[0] - from[0] * first[2];
		turned[2] = from[0] * first[1] - from[1] * first[0];
		v = (way[0] * turned[0] + way[1] * turned[1] + way[2] * turned[2]) / over;
		if (v < 0.0f || u + v > 1.0f)
			continue;
		if ((second[0] * turned[0] + second[1] * turned[1] + second[2] * turned[2]) / over > VR_TANK_NEAR)
			return 1;
	}
	return 0;
}

float vr_tank_back(
	float raise)
{
	return raise * VR_TANK_BACK;
}

float vr_tank_raise(
	vr_screen_triangle triangle,
	const void *hull)
{
	int step, side, steps = (int)(VR_TANK_MOST / VR_TANK_STEP + 0.5f);

	for (step = 0; step <= steps; step++)
	{
		float eye[3], raise = (float)step * VR_TANK_STEP;
		int shut = 0;

		eye[0] = -vr_tank_back(raise);
		eye[1] = 0.0f;
		eye[2] = raise;
		for (side = -1; side <= 1 && !shut; side++)
		{
			float way[3];

			way[0] = cosf(VR_TANK_UNDER) * cosf(VR_TANK_ASIDE * (float)side);
			way[1] = cosf(VR_TANK_UNDER) * sinf(VR_TANK_ASIDE * (float)side);
			way[2] = -sinf(VR_TANK_UNDER);
			shut = vr_tank_meets(triangle, hull, eye, way);
		}
		if (!shut)
			return raise;
	}
	return 0.0f;
}

int vr_tank_ask(
	vr_tank_gun gun,
	const void *tank,
	const float wanted[2],
	const float limits[2],
	float asked[2])
{
	float trial[2], points[2];
	int look;

	trial[0] = asked[0] = wanted[0];
	asked[1] = wanted[1];
	trial[1] = wanted[1] < limits[0] ? limits[0] : wanted[1] > limits[1] ? limits[1] : wanted[1];
	for (look = 0; look < VR_TANK_LOOKS; look++)
	{
		if (!gun(tank, trial, points))
			return 0;
		trial[0] = vr_tank_wrap(trial[0] + vr_tank_wrap(wanted[0] - points[0]) * VR_TANK_GAIN);
		trial[1] += (wanted[1] - points[1]) * VR_TANK_GAIN;
		trial[1] = trial[1] < limits[0] ? limits[0] : trial[1] > limits[1] ? limits[1] : trial[1];
	}
	asked[0] = trial[0];
	asked[1] = trial[1];
	return 1;
}
