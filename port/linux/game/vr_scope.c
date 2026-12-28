/*
VR_SCOPE.C

A weapon held to the eye (display.vr, vr.scope_auto). The sniper rifle's
scope has a screen at its back, 28 cm from the eye in the game's own idle
pose; a weapon at rest in the hands has it at 45 cm and more, and a raised one
points 12 degrees and more off the eye. Close and in line at once is an eye
at the scope: either eye, since a player closes neither. A weapon with no
screen has its sight at arm's length whenever it is aimed, so it is in line
alone that tells, more closely, and held still.

The zoom is the unit's own: an unzoomed sniper rifle's shots go astray by the
tag's half degree, and a picture without the zoom would lie. A hit still puts
the scope out, as the game's does, and it comes back a moment later.
*/

#include "vr_scope.h"

#include <math.h>
#include <string.h>

/* a screen: this near the eye and this far off its axis, and off the head's;
let go past these, each kept for this long */
#define VR_SCOPE_NEAR 0.30f
#define VR_SCOPE_FAR 0.36f
#define VR_SCOPE_LINE_IN 0.9781f    /* the cosines of 12, */
#define VR_SCOPE_LINE_OUT 0.9397f   /* 20, */
#define VR_SCOPE_GAZE_IN 0.9397f    /* 20 */
#define VR_SCOPE_GAZE_OUT 0.8480f   /* and 32 degrees */
#define VR_SCOPE_WAIT_IN 0.10f
#define VR_SCOPE_WAIT_OUT 0.15f
/* a sight */
#define VR_SIGHT_FAR 0.80f
#define VR_SIGHT_LINE_IN 0.99619f   /* 5 degrees, */
#define VR_SIGHT_LINE_OUT 0.98769f  /* and 9 */
#define VR_SIGHT_STILL 0.35f
#define VR_SIGHT_WAIT_IN 0.25f
/* a hit puts the scope out for this long */
#define VR_SCOPE_DARK 0.5f
/* the housing's back about the screen, from the camera (right, up, back), and
how far from it a finger is away from it */
static float const vr_scope_housing[2][3] = { { 0.069f, -0.094f, -0.313f }, { 0.202f, -0.034f, -0.233f } };
#define VR_TAP_CLEAR 0.04f
#define VR_TAP_AWAY 0.15f
#define VR_TAP_WAIT 0.4f
#define VR_TAP_SLOWEST 0.05f
#define VR_TAP_FASTEST 1.7f /* (a punch from here on) */
#define VR_TAP_STEPS 8

static float vr_scope_dot(
	float const a[3],
	float const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* an eye sees along it: no further from it than `far_`, no more off the
barrel's line and the head's than these cosines */
static int vr_scope_seen(
	struct vr_scope_look const *look,
	float far_,
	float line,
	float gaze)
{
	int eye, axis;

	for (eye = 0; eye < 2; eye++)
	{
		float way[3], away;

		for (axis = 0; axis < 3; axis++)
			way[axis] = look->middle[axis] - look->eyes[eye][axis];
		away = (float)sqrt(vr_scope_dot(way, way));
		if (away > 0.01f && away <= far_ && vr_scope_dot(way, look->along) >= line * away &&
			vr_scope_dot(way, look->gaze) >= gaze * away)
		{
			return 1;
		}
	}
	return 0;
}

int vr_scope_look_update(
	struct vr_scope *scope,
	struct vr_scope_look const *look,
	int barred,
	float seconds)
{
	int seen;
	float wait;

	if (barred)
	{
		scope->in = 0;
		scope->waited = 0.0f;
		return 0;
	}
	if (look->screen)
	{
		seen = vr_scope_seen(look, scope->in ? VR_SCOPE_FAR : VR_SCOPE_NEAR,
			scope->in ? VR_SCOPE_LINE_OUT : VR_SCOPE_LINE_IN, scope->in ? VR_SCOPE_GAZE_OUT : VR_SCOPE_GAZE_IN);
		wait = scope->in ? VR_SCOPE_WAIT_OUT : VR_SCOPE_WAIT_IN;
	}
	else
	{
		seen = vr_scope_seen(look, VR_SIGHT_FAR, scope->in ? VR_SIGHT_LINE_OUT : VR_SIGHT_LINE_IN,
			scope->in ? VR_SCOPE_GAZE_OUT : VR_SCOPE_GAZE_IN) && (scope->in || look->turning < VR_SIGHT_STILL);
		wait = scope->in ? VR_SCOPE_WAIT_OUT : VR_SIGHT_WAIT_IN;
	}
	if (seen == scope->in)
	{
		scope->waited = 0.0f;
		return scope->in;
	}
	scope->waited += seconds;
	if (scope->waited >= wait)
	{
		scope->in = seen;
		scope->waited = 0.0f;
	}
	return scope->in;
}

short vr_scope_level(
	struct vr_scope *scope,
	short level,
	int clicked,
	short levels,
	float seconds)
{
	if (!scope->in || levels <= 0)
	{
		if (scope->ours)
		{
			scope->ours = 0;
			scope->dark = 0.0f;
			return -1;
		}
		return level;
	}
	if (scope->kept < 0 || scope->kept >= levels)
		scope->kept = 0;
	if (!scope->ours)
	{
		/* (one the button had zoomed stays as it is) */
		scope->ours = 1;
		scope->dark = 0.0f;
		if (level < 0)
			level = scope->kept;
	}
	else if (clicked)
	{
		/* (the button goes round its levels, never out of the scope) */
		scope->dark = 0.0f;
		if (level < 0)
			level = 0;
	}
	else if (level < 0)
	{
		/* (the game put it out: a hit) */
		if (scope->dark <= 0.0f)
		{
			scope->dark = VR_SCOPE_DARK;
			return -1;
		}
		scope->dark -= seconds;
		if (scope->dark > 0.0f)
			return -1;
		scope->dark = 0.0f;
		level = scope->kept;
	}
	scope->kept = level;
	return level;
}

/* any of the finger within the housing, grown by `by` */
static int vr_scope_touched(
	float const palm[3],
	float const tip[3],
	float by)
{
	int step, axis;

	for (step = 0; step <= VR_TAP_STEPS; step++)
	{
		for (axis = 0; axis < 3; axis++)
		{
			float at = tip[axis] + (palm[axis] - tip[axis]) * (float)step / (float)VR_TAP_STEPS;

			if (at < vr_scope_housing[0][axis] - by || at > vr_scope_housing[1][axis] + by)
				break;
		}
		if (axis == 3)
			return 1;
	}
	return 0;
}

int vr_scope_tap_update(
	struct vr_scope_tap *tap,
	float const palm[3],
	float const tip[3],
	float speed,
	int able,
	float seconds)
{
	int touches;

	tap->wait = tap->wait > seconds ? tap->wait - seconds : 0.0f;
	/* (once inside it is there until it has been clear of it a while) */
	if (tap->inside)
	{
		tap->away = vr_scope_touched(palm, tip, VR_TAP_CLEAR) ? 0.0f : tap->away + seconds;
		if (tap->away >= VR_TAP_AWAY)
			tap->inside = 0;
		return 0;
	}
	if (!vr_scope_touched(palm, tip, 0.0f))
		return 0;
	tap->inside = 1;
	tap->away = 0.0f;
	touches = able && tap->wait <= 0.0f && speed >= VR_TAP_SLOWEST && speed <= VR_TAP_FASTEST;
	if (touches)
		tap->wait = VR_TAP_WAIT;
	return touches;
}
