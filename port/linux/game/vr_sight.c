/*
VR_SIGHT.C

A weapon with no scope's screen held to the eye (display.vr, vr.scope_auto,
vr.scope_auto_sights): the magnum, the rocket launcher.

How far the eye is off the barrel's line is measured in centimetres, not as an
angle. Played for an evening, the launcher was held on the shoulder with its
sight 11 to 33 cm from the eye and the eye 1 to 4 cm off its line. That is 5 to
15 degrees, so a limit of 5 found the eye at it for 5 seconds of the 20 he
looked along it. The magnum was brought to half a metre with the eye up to 5 cm
over the line, or to 25 cm with it 3 to 7 cm under. The head has to face
where the barrel points, loosely: a weapon near the face is looked at by the
eyes alone. And a hand is never still from frame to frame: its turning is
smoothed before it is judged.

As the eye nears the line a ring of light comes up where the lens will be, so
that the place is seen and not guessed.

The lens covers the same part of the view wherever the weapon is held: 16
degrees, 7 cm at a hand's breadth and 14 at arm's length. So the field in it
does not change as the arm does, and what is in it is as many times larger as
the zoom says. It is never nearer than VR_SIGHT_NEAREST: with the sight nearer
than two eyes can look at together, the lens stands further along the barrel.
*/

#include "vr_sight.h"
#include "vr_scope.h"
#include "vr_math.h"

#include <math.h>
#include <string.h>

/* the sight is no further from the eye than this along the barrel, nor
further behind it (metres) */
#define VR_SIGHT_FAR 0.80f
#define VR_SIGHT_BEHIND 0.05f
/* the eye this far off the line, and this much more for each metre the sight
is away, is at it; and past these no longer is */
#define VR_SIGHT_OFF_IN 0.04f
#define VR_SIGHT_WIDENS_IN 0.03f
#define VR_SIGHT_OFF_OUT 0.07f
#define VR_SIGHT_WIDENS_OUT 0.04f
/* the light comes up from this much further off (metres), to this at most */
#define VR_SIGHT_HINT 0.07f
#define VR_SIGHT_HINT_MOST 0.6f
#define VR_SIGHT_HINT_TIME 0.12f
/* the barrel and the head */
#define VR_SIGHT_FACES_IN 0.8660f  /* the cosines of 30, */
#define VR_SIGHT_FACES_OUT 0.7880f /* and 38 degrees */
/* the barrel turns no faster (radians a second), smoothed for this long */
#define VR_SIGHT_STILL 0.6f
#define VR_SIGHT_STILL_TIME 0.10f
/* the lens: its width for each metre it is away, its least and its most, the
nearest it is to the eye, and how long it takes to follow the arm */
#define VR_SIGHT_SPAN 0.28f
#define VR_SIGHT_NEAREST 0.24f
#define VR_SIGHT_FURTHEST 0.60f
#define VR_SIGHT_FOLLOWS 0.25f
/* the aim at a scope: a low pass, at rest (hertz) and the more for each
radian a second it turns, that speed smoothed at (hertz); and how long it
takes to come and to go */
#define VR_STEADY_REST 1.0f
#define VR_STEADY_TURNS 30.0f
#define VR_STEADY_TURNING 1.0f
#define VR_STEADY_EASE 0.10f

static float vr_sight_dot(
	float const a[3],
	float const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float vr_sight_toward(
	float from,
	float to,
	float seconds,
	float time)
{
	return from + (to - from) * seconds / (seconds + time);
}

static void vr_sight_glow(
	struct vr_sight *sight,
	float glow,
	float seconds)
{
	float step = seconds / VR_SIGHT_HINT_TIME;

	sight->glow += glow > sight->glow + step ? step : glow < sight->glow - step ? -step : glow - sight->glow;
}

void vr_sight_from_eye(
	struct vr_scope_look const *look,
	int eye,
	float *ahead,
	float *off)
{
	float way[3], square;
	int axis;

	for (axis = 0; axis < 3; axis++)
		way[axis] = look->middle[axis] - look->eyes[eye][axis];
	*ahead = vr_sight_dot(way, look->along);
	square = vr_sight_dot(way, way) - *ahead * *ahead;
	*off = square > 0.0f ? (float)sqrt(square) : 0.0f;
}

void vr_sight_away(
	struct vr_sight *sight,
	struct vr_scope_look const *look,
	float seconds)
{
	float away = 0.0f;
	int eye;

	for (eye = 0; eye < 2; eye++)
	{
		float ahead, off, distance;

		vr_sight_from_eye(look, eye, &ahead, &off);
		distance = (float)sqrt(ahead * ahead + off * off);
		if (!eye || distance < away)
			away = distance;
	}
	sight->away = sight->valid ? vr_sight_toward(sight->away, away, seconds, VR_SIGHT_FOLLOWS) : away;
	sight->valid = 1;
}

int vr_sight_seen(
	struct vr_sight *sight,
	struct vr_scope_look const *look,
	int in,
	float seconds)
{
	float faces = vr_sight_dot(look->gaze, look->along), ahead = 0.0f, off = 1.0f, most, glow;
	int eye, seen = 0;

	sight->turning = vr_sight_toward(sight->turning, look->turning, seconds, VR_SIGHT_STILL_TIME);
	for (eye = 0; eye < 2; eye++)
	{
		float eye_ahead, eye_off;

		vr_sight_from_eye(look, eye, &eye_ahead, &eye_off);
		if (eye_off < off && eye_ahead > -VR_SIGHT_BEHIND && eye_ahead < VR_SIGHT_FAR)
		{
			ahead = eye_ahead;
			off = eye_off;
			seen = 1;
		}
	}
	if (!seen || faces < VR_SIGHT_FACES_OUT)
	{
		vr_sight_glow(sight, 0.0f, seconds);
		return 0;
	}
	most = VR_SIGHT_OFF_IN + VR_SIGHT_WIDENS_IN * (ahead > 0.0f ? ahead : 0.0f);
	glow = 1.0f - (off - most) / VR_SIGHT_HINT;
	glow = in ? 1.0f : glow < 0.0f ? 0.0f : glow > 1.0f ? VR_SIGHT_HINT_MOST : glow * VR_SIGHT_HINT_MOST;
	vr_sight_glow(sight, glow, seconds);
	if (in)
		return off <= VR_SIGHT_OFF_OUT + VR_SIGHT_WIDENS_OUT * (ahead > 0.0f ? ahead : 0.0f);
	return off <= most && faces >= VR_SIGHT_FACES_IN && sight->turning < VR_SIGHT_STILL;
}

void vr_sight_rest(
	struct vr_sight *sight,
	float seconds)
{
	vr_sight_glow(sight, 0.0f, seconds);
	sight->turning = 0.0f;
}

float vr_sight_lens(
	struct vr_sight const *sight,
	float *width,
	float *slide)
{
	float away = sight->away < VR_SIGHT_NEAREST ? VR_SIGHT_NEAREST :
		sight->away > VR_SIGHT_FURTHEST ? VR_SIGHT_FURTHEST : sight->away;

	*width = away * VR_SIGHT_SPAN;
	*slide = away > sight->away ? away - sight->away : 0.0f;
	return VR_SIGHT_SPAN * 0.5f;
}

#ifndef HALO_GLES

/* a low pass's share of the way to the new value in a frame, at `cutoff`
hertz */
static float vr_sight_share(
	float cutoff,
	float seconds)
{
	return seconds / (seconds + 1.0f / (6.2831853f * cutoff));
}

void vr_sight_steady(
	struct vr_sight_steady *steady,
	int at_it,
	float aim[4],
	float seconds)
{
	static float const ahead[3] = { 0.0f, 0.0f, -1.0f };
	float way[3], step = seconds / VR_STEADY_EASE, share, speed = 0.0f;
	int axis;

	if (!(seconds > 0.0f) || !vr_finite(aim, 4))
	{
		steady->valid = 0;
		return;
	}
	vr_rotate(aim, ahead, way);
	if (!steady->valid)
	{
		if (!at_it)
			return;
		memset(steady, 0, sizeof(*steady));
		memcpy(steady->aim, aim, sizeof(steady->aim));
		memcpy(steady->way, way, sizeof(steady->way));
		steady->valid = 1;
	}
	/* (the speed of the smoothed motion: a tremor goes to and fro) */
	for (axis = 0; axis < 3; axis++)
	{
		steady->turning[axis] += ((way[axis] - steady->way[axis]) / seconds - steady->turning[axis]) *
			vr_sight_share(VR_STEADY_TURNING, seconds);
		speed += steady->turning[axis] * steady->turning[axis];
		steady->way[axis] = way[axis];
	}
	vr_quaternion_toward(steady->aim, aim,
		vr_sight_share(VR_STEADY_REST + VR_STEADY_TURNS * (float)sqrt(speed), seconds), steady->aim);
	steady->share += at_it ? step : -step;
	if (steady->share <= 0.0f)
	{
		steady->valid = 0;
		return;
	}
	steady->share = steady->share < 1.0f ? steady->share : 1.0f;
	share = steady->share * steady->share * (3.0f - 2.0f * steady->share);
	vr_quaternion_toward(aim, steady->aim, share, aim);
}

#endif
