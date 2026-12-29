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

The gun is felt and seen to be tons of steel. The hand that is the gun has
its shot, the teeth of the turret's ring as it turns, and the loader: the
case out, the breech closing, the shell ready; the other half of the shot,
and the coaxial gun, whose trigger is under it; and both the tracks' links
as they go by. All are blows and not hums: a controller's motor has few
tones, and it is by their pace that a slow turret and a fast tank are told.
The turret comes after a fast arm, so where it is going has a mark of its own
until it is there. Of the shot's
kick the hull alone has any, about its driver's eyes: the horizon keeps still,
for what the eyes see move and the ears do not feel makes a player sick.
*/

#include <math.h>

#include "vr_tank.h"

#define VR_TANK_DEGREES 0.0174532925f
/* the ground is seen from this far under the level, to 15 degrees each side */
#define VR_TANK_UNDER (7.0f * VR_TANK_DEGREES)
#define VR_TANK_ASIDE (15.0f * VR_TANK_DEGREES)
/* raised at most this much, a step at a time, and set back so much of it. The
height that sees over a hull is the hull's own (the campaign's tank: the
turret's overhang, behind, passes 5 cm over a head there), but the game's
driver is caught sitting up to 10 cm higher or lower: 30 to 40 cm under it */
#define VR_TANK_MOST 0.50f
#define VR_TANK_STEP 0.01f
#define VR_TANK_BACK 0.42f
/* no part of the hull's this near is before the eyes: they are in it */
#define VR_TANK_NEAR 0.02f

/* the gun's error taken off at each look: the Scorpion's barrel moves 1.7
degrees for 1 asked upward, and 1 for 1 the other ways */
#define VR_TANK_GAIN 0.7f
#define VR_TANK_LOOKS 12

/* a gun that loads faster than this has no loader to feel (seconds); the
shot's own rumble is this long, and the case is out when it has died down; the
breech begins to close so long before the shell is ready, and is heard from
then (its sound ends in the lock), felt from later on; the sign of a shell
ready lasts so long, its second tick at that much left of it */
#define VR_TANK_LOADER 2.5f
#define VR_TANK_SHOT 1.3f
#define VR_TANK_CASE 1.1f
#define VR_TANK_BREECH 0.63f
#define VR_TANK_SLIDE 0.3f
#define VR_TANK_READY 0.35f
#define VR_TANK_TICK 0.75f
/* the other hand's of the shot */
#define VR_TANK_OTHER 0.55f
/* the arm's mark comes when the gun is this far behind it, and goes when it
is this near; its coming is felt if it was as far as that */
#define VR_TANK_PART (1.2f * VR_TANK_DEGREES)
#define VR_TANK_MEET (0.5f * VR_TANK_DEGREES)
#define VR_TANK_FAR (4.0f * VR_TANK_DEGREES)
#define VR_TANK_FADE 0.12f
/* the arm is past where the gun goes, and is not any more */
#define VR_TANK_PAST (2.0f * VR_TANK_DEGREES)
#define VR_TANK_BACK_IN (1.0f * VR_TANK_DEGREES)
/* the turret is felt from this speed on, the most at that (radians a second),
a blow each so much of its ring; the tracks from this speed to that (metres a
second), a blow each so much ground */
#define VR_TANK_TURNS (3.0f * VR_TANK_DEGREES)
#define VR_TANK_TURNS_MOST (90.0f * VR_TANK_DEGREES)
#define VR_TANK_TOOTH (6.0f * VR_TANK_DEGREES)
#define VR_TANK_TOOTH_LASTS 0.022f
#define VR_TANK_ROLLS 0.4f
#define VR_TANK_ROLLS_MOST 12.0f
#define VR_TANK_LINK 1.1f
#define VR_TANK_LINK_LASTS 0.035f
/* a shell is followed for so many ticks */
#define VR_TANK_FLIGHT 90
/* the rock: this far, a swing and a half in so long */
#define VR_TANK_ROCK (1.2f * VR_TANK_DEGREES)
#define VR_TANK_ROCK_SECONDS 0.5f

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

static int vr_tank_touch(
	struct vr_tank_touch *touches,
	int count,
	int other,
	float strength,
	float seconds,
	int low)
{
	if (count >= VR_TANK_TOUCHES)
		return count;
	touches[count].other = other;
	touches[count].strength = strength;
	touches[count].seconds = seconds;
	touches[count].low = low;
	return count + 1;
}

/* the angle between two ways, near enough for small ones */
static float vr_tank_apart(
	const float a[2],
	const float b[2])
{
	float across = vr_tank_wrap(a[0] - b[0]) * cosf(b[1]), up = a[1] - b[1];

	return sqrtf(across * across + up * up);
}

int vr_tank_cannon_update(
	struct vr_tank_cannon *cannon,
	const struct vr_tank_now *now,
	struct vr_tank_touch touches[VR_TANK_TOUCHES])
{
	int count = 0, loads = now->loaded >= 0.0f && now->loading >= VR_TANK_LOADER;
	float away = vr_tank_apart(now->going, now->points), past = vr_tank_apart(now->wanted, now->going), turned;

	if (!(now->seconds > 0.0f))
		return 0;
	if (!cannon->known)
	{
		cannon->known = 1;
		cannon->loaded = now->loaded;
		cannon->fired = 60.0f;
		cannon->ready = cannon->apart = cannon->widest = cannon->turning = cannon->teeth = cannon->links = 0.0f;
		cannon->parted = 0;
		cannon->stopped = past > VR_TANK_PAST;
		cannon->points[0] = now->points[0];
		cannon->points[1] = now->points[1];
	}
	cannon->fired += now->seconds;
	cannon->closes = 0;
	if (cannon->ready > 0.0f)
	{
		float was = cannon->ready;

		cannon->ready = was > now->seconds / VR_TANK_READY ? was - now->seconds / VR_TANK_READY : 0.0f;
		if (was > VR_TANK_TICK && cannon->ready <= VR_TANK_TICK)
			count = vr_tank_touch(touches, count, 0, 0.45f, 0.02f, 0);
	}
	if (loads)
	{
		float was = cannon->loaded * now->loading, is = now->loaded * now->loading;

		if (now->loaded < cannon->loaded - 0.02f)
		{
			/* (the shot: what was loaded is not) */
			cannon->fired = 0.0f;
			cannon->kick = now->points[0];
			cannon->ready = 0.0f;
			/* (as heavy as there is, at once; the rest is the game's own) */
			count = vr_tank_touch(touches, count, 0, 1.0f, 0.12f, 1);
			count = vr_tank_touch(touches, count, 1, 0.7f, 0.1f, 1);
		}
		else
		{
			if (was < VR_TANK_CASE && is >= VR_TANK_CASE)
				count = vr_tank_touch(touches, count, 0, 0.35f, 0.03f, 0);
			cannon->closes = was < now->loading - VR_TANK_BREECH && is >= now->loading - VR_TANK_BREECH;
			if (was < now->loading - VR_TANK_SLIDE && is >= now->loading - VR_TANK_SLIDE)
				count = vr_tank_touch(touches, count, 0, 0.15f, VR_TANK_SLIDE, 1);
			if (cannon->loaded < 1.0f && now->loaded >= 1.0f)
			{
				cannon->ready = 1.0f;
				count = vr_tank_touch(touches, count, 0, 0.7f, 0.045f, 1);
			}
		}
	}
	cannon->loaded = now->loaded;
	/* (the two marks, apart and together again) */
	if (away > cannon->widest)
		cannon->widest = away;
	if (away > VR_TANK_PART)
	{
		cannon->parted = 1;
	}
	else if (away < VR_TANK_MEET)
	{
		if (cannon->parted && cannon->widest > VR_TANK_FAR)
			count = vr_tank_touch(touches, count, 0, 0.2f, 0.015f, 0);
		cannon->parted = 0;
		cannon->widest = 0.0f;
	}
	cannon->apart += (cannon->parted ? 1.0f : -1.0f) * now->seconds / VR_TANK_FADE;
	cannon->apart = cannon->apart < 0.0f ? 0.0f : cannon->apart > 1.0f ? 1.0f : cannon->apart;
	/* (the arm goes on where the gun does not) */
	if (!cannon->stopped && past > VR_TANK_PAST)
	{
		cannon->stopped = 1;
		count = vr_tank_touch(touches, count, 0, 0.3f, 0.02f, 0);
	}
	else if (past < VR_TANK_BACK_IN)
	{
		cannon->stopped = 0;
	}
	/* (the turret's ring and the tracks: a blow each tooth and each link) */
	turned = vr_tank_apart(now->points, cannon->points);
	cannon->points[0] = now->points[0];
	cannon->points[1] = now->points[1];
	cannon->turning += (turned / now->seconds - cannon->turning) * (1.0f - expf(-now->seconds / 0.06f));
	cannon->teeth = cannon->turning > VR_TANK_TURNS ? cannon->teeth + turned : 0.0f;
	if (cannon->teeth >= VR_TANK_TOOTH)
	{
		float share = cannon->turning < VR_TANK_TURNS_MOST ? cannon->turning / VR_TANK_TURNS_MOST : 1.0f;

		cannon->teeth = fmodf(cannon->teeth, VR_TANK_TOOTH);
		count = vr_tank_touch(touches, count, 0, 0.12f + 0.13f * share, VR_TANK_TOOTH_LASTS, 1);
	}
	cannon->links = now->rolls > VR_TANK_ROLLS ? cannon->links + now->rolls * now->seconds : 0.0f;
	if (cannon->links >= VR_TANK_LINK)
	{
		float share = now->rolls < VR_TANK_ROLLS_MOST ? now->rolls / VR_TANK_ROLLS_MOST : 1.0f;

		cannon->links = fmodf(cannon->links, VR_TANK_LINK);
		count = vr_tank_touch(touches, count, 1, 0.12f + 0.10f * share, VR_TANK_LINK_LASTS, 1);
		count = vr_tank_touch(touches, count, 0, 0.07f + 0.06f * share, VR_TANK_LINK_LASTS, 1);
	}
	return count;
}

void vr_tank_motors(
	float loaded,
	float loading,
	int coaxial,
	float gun[2],
	float other[2])
{
	int motor, shot = loaded < 0.0f ? !coaxial : loaded < 1.0f && loaded * loading < VR_TANK_SHOT;

	for (motor = 0; motor < 2; motor++)
	{
		other[motor] = coaxial ? gun[motor] : shot ? gun[motor] * VR_TANK_OTHER : other[motor];
		if (coaxial && !shot)
			gun[motor] = 0.0f;
	}
}

int vr_tank_lands(
	const struct vr_tank_shell *shell,
	vr_tank_way way,
	const void *world,
	const float from[3],
	const float along[3],
	float place[3])
{
	float at[3], speed[3], gone = 0.0f;
	int axis, tick, straight = !(shell->fall != 0.0f) || !(shell->speed > 0.0f);

	for (axis = 0; axis < 3; axis++)
	{
		at[axis] = from[axis];
		speed[axis] = along[axis] * (straight ? shell->range : shell->speed);
	}
	for (tick = 0; tick < (straight ? 1 : VR_TANK_FLIGHT) && gone < shell->range; tick++)
	{
		float step[3], length;

		step[0] = speed[0];
		step[1] = speed[1];
		step[2] = speed[2] - (straight ? 0.0f : shell->fall * 0.5f);
		speed[2] -= straight ? 0.0f : shell->fall;
		length = sqrtf(step[0] * step[0] + step[1] * step[1] + step[2] * step[2]);
		for (axis = 0; axis < 3 && gone + length > shell->range; axis++)
			step[axis] *= (shell->range - gone) / length;
		if (way(world, at, step, place))
			return 1;
		for (axis = 0; axis < 3; axis++)
			at[axis] += step[axis];
		gone += length;
	}
	for (axis = 0; axis < 3; axis++)
		place[axis] = at[axis];
	return 0;
}

void vr_tank_swing(
	const float from[2],
	const float to[2],
	float place[3])
{
	/* (back to the gun level and ahead, and out again the other way) */
	float ahead = place[0] * cosf(from[0]) + place[1] * sinf(from[0]);
	float left = place[1] * cosf(from[0]) - place[0] * sinf(from[0]);
	float along = ahead * cosf(from[1]) + place[2] * sinf(from[1]);
	float above = place[2] * cosf(from[1]) - ahead * sinf(from[1]);

	ahead = along * cosf(to[1]) - above * sinf(to[1]);
	place[0] = ahead * cosf(to[0]) - left * sinf(to[0]);
	place[1] = ahead * sinf(to[0]) + left * cosf(to[0]);
	place[2] = along * sinf(to[1]) + above * cosf(to[1]);
}

float vr_tank_rock(
	const struct vr_tank_cannon *cannon)
{
	float at = cannon->fired / VR_TANK_ROCK_SECONDS;

	if (!cannon->known || !(at >= 0.0f) || at >= 1.0f)
		return 0.0f;
	/* (1.5: the first swing is then all of it) */
	return VR_TANK_ROCK * 1.5f * sinf(at * 540.0f * VR_TANK_DEGREES) * (1.0f - at) * (1.0f - at);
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
