/*
VR_SCOPE.C

A weapon held to the eye (display.vr, vr.scope_auto). The sniper rifle's
scope has a screen at its back, 28 cm from the eye in the game's own idle
pose; a weapon at rest in the hands has it at 45 cm and more, and a raised one
points 12 degrees and more off the eye. Close and in line at once is an eye
at the scope: either eye, since a player closes neither. With the screen 6 to
18 cm from the eye, 20 degrees are 2 to 6 cm: he moved that much as he fired and
turned, and the scope closed and came back within a second, nine times in an
hour. So near, it is the centimetres that tell. A weapon with no screen has a
sight instead (vr_sight.c).

The picture on the scope's own screen (vr_scope_gl.c) opens as the eye comes
to it, from the glass of the plate to a pane half as high again and more: seen
from the 15 cm that a player holds it at (measured: half of the time between
14 and 18), 47 degrees by 25 for the plate's 41 by 15. The opening is a window
that widens: what is in its middle stays as large.

The scope's night vision has a lamp on that plate, "IR". A player presses it
with a finger of a hand that is free, either one: a stretched finger by
touching it, one that rests on the controller's trigger by pulling that, which
is the press such a finger feels (played, all of five presses were made with
the trigger). And the hand that holds the weapon to the eye by its fore-end
has it under its own trigger, as a rifle's pressure switch is, for who would
not let go of it.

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
/* ... or, that near, the eye no further off the axis than these (metres) */
#define VR_SCOPE_OFF_IN 0.032f
#define VR_SCOPE_OFF_OUT 0.070f
#define VR_SCOPE_WAIT_IN 0.10f
#define VR_SCOPE_WAIT_OUT 0.15f
/* a sight */
#define VR_SIGHT_WAIT_IN 0.12f
#define VR_SIGHT_WAIT_OUT 0.20f
/* a hit puts the scope out for this long */
#define VR_SCOPE_DARK 0.5f
/* the housing's back about the screen, from the camera (right, up, back), and
how far from it a finger is away from it; and a hand at it, and no more */
static float const vr_scope_housing[2][3] = { { 0.062f, -0.100f, -0.323f }, { 0.209f, -0.028f, -0.228f } };
#define VR_TAP_CLEAR 0.04f
#define VR_TAP_NEAR 0.05f
#define VR_TAP_FAR 0.08f
#define VR_TAP_AWAY 0.15f
#define VR_TAP_WAIT 0.4f
#define VR_TAP_SLOWEST 0.05f
#define VR_TAP_FASTEST 1.7f /* (a punch from here on) */
#define VR_TAP_STEPS 8
/* the game (or the host of a network game) has zoomed for sure after this
long: its flashlight's button is the night vision's then alone */
#define VR_NIGHT_ZOOMED 0.2f
#define VR_NIGHT_WAIT 0.6f

/* the picture on the plate's glass, a little inside its outline, and open */
static float const vr_scope_sizes[2][2] = { { 11.45f, 4.10f }, { 13.6f, 6.8f } };
static float const vr_scope_rounds[2] = { 1.75f, 0.7f };

static float vr_scope_dot(
	float const a[3],
	float const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* an eye sees along it: no further from it than `far_`, no more off the
barrel's line than this cosine or `most` metres, nor off the head's than that
(the screen, or where the barrel points) */
static int vr_scope_seen(
	struct vr_scope_look const *look,
	float far_,
	float line,
	float most,
	float gaze)
{
	int eye, axis, faces = vr_scope_dot(look->along, look->gaze) >= gaze;

	for (eye = 0; eye < 2; eye++)
	{
		float way[3], away, ahead, off;

		vr_sight_from_eye(look, eye, &ahead, &off);
		for (axis = 0; axis < 3; axis++)
			way[axis] = look->middle[axis] - look->eyes[eye][axis];
		away = (float)sqrt(vr_scope_dot(way, way));
		if (ahead > 0.0f && away <= far_ && (ahead >= line * away || off <= most) &&
			(faces || vr_scope_dot(way, look->gaze) >= gaze * away))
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

	if (!look->screen)
		vr_sight_away(&scope->sight, look, seconds);
	if (barred)
	{
		scope->in = 0;
		scope->waited = 0.0f;
		vr_sight_rest(&scope->sight, seconds);
		return 0;
	}
	if (look->screen)
	{
		seen = vr_scope_seen(look, scope->in ? VR_SCOPE_FAR : VR_SCOPE_NEAR,
			scope->in ? VR_SCOPE_LINE_OUT : VR_SCOPE_LINE_IN, scope->in ? VR_SCOPE_OFF_OUT : VR_SCOPE_OFF_IN,
			scope->in ? VR_SCOPE_GAZE_OUT : VR_SCOPE_GAZE_IN);
		wait = scope->in ? VR_SCOPE_WAIT_OUT : VR_SCOPE_WAIT_IN;
	}
	else
	{
		seen = vr_sight_seen(&scope->sight, look, scope->in, seconds);
		wait = scope->in ? VR_SIGHT_WAIT_OUT : VR_SIGHT_WAIT_IN;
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
	struct vr_scope_finger const *finger,
	float seconds)
{
	int was = tap->at_it, pulled = finger->trigger && !tap->trigger, pressed, told = 0;

	tap->trigger = finger->trigger;
	tap->wait = tap->wait > seconds ? tap->wait - seconds : 0.0f;
	tap->at_it = finger->able && vr_scope_touched(finger->palm, finger->tip, was ? VR_TAP_FAR : VR_TAP_NEAR);
	if (tap->at_it && !was)
		told |= VR_SCOPE_CAME;
	pressed = pulled && (was || finger->holds);
	/* (once inside it is there until it has been clear of it a while) */
	if (tap->inside)
	{
		tap->away = vr_scope_touched(finger->palm, finger->tip, VR_TAP_CLEAR) ? 0.0f : tap->away + seconds;
		if (tap->away >= VR_TAP_AWAY)
			tap->inside = 0;
	}
	else if (vr_scope_touched(finger->palm, finger->tip, 0.0f))
	{
		tap->inside = 1;
		tap->away = 0.0f;
		pressed |= finger->able && finger->points && finger->speed >= VR_TAP_SLOWEST &&
			finger->speed <= VR_TAP_FASTEST;
	}
	if (pressed && tap->wait <= 0.0f)
	{
		tap->wait = VR_TAP_WAIT;
		told |= VR_SCOPE_PRESSED;
	}
	return told;
}

int vr_scope_night_update(
	struct vr_scope_night *night,
	int pressed,
	int on,
	int zoomed,
	float seconds)
{
	if (pressed)
		night->asked = !night->asked;
	night->zoomed = zoomed ? night->zoomed + seconds : 0.0f;
	night->wait = night->wait > seconds && on != night->expected ? night->wait - seconds : 0.0f;
	if (!night->asked || night->wait > 0.0f || night->zoomed < VR_NIGHT_ZOOMED)
		return 0;
	night->asked = 0;
	night->expected = !on;
	night->wait = VR_NIGHT_WAIT;
	return 1;
}

int vr_scope_night_lamp(
	struct vr_scope_night const *night,
	int on)
{
	return (night->wait > 0.0f ? night->expected != 0 : on != 0) != (night->asked != 0);
}

void vr_scope_picture(
	float open,
	float size[2],
	float *corner)
{
	float eased = open * open * (3.0f - 2.0f * open);
	int axis;

	for (axis = 0; axis < 2; axis++)
		size[axis] = vr_scope_sizes[0][axis] + (vr_scope_sizes[1][axis] - vr_scope_sizes[0][axis]) * eased;
	*corner = vr_scope_rounds[0] + (vr_scope_rounds[1] - vr_scope_rounds[0]) * eased;
}

void vr_scope_screen_view(
	long width,
	long height,
	long most,
	float const size[2],
	float magnification,
	short window[2],
	float bounds[4])
{
	long across = most < width ? most : width;
	float aspect;

	/* (twice as wide as high, whatever the picture is: its texture is) */
	if (across > height * 2)
		across = height * 2;
	window[0] = (short)(across * 640L / width);
	window[1] = (short)(across / 2 * 480L / height);
	/* (the game multiplies the bounds across by its window's shape in those
	640 by 480, which is neither the picture's nor its pixels') */
	aspect = (float)window[0] / (float)window[1];
	bounds[1] = size[0] * 0.5f / VR_SCOPE_EYE / magnification / aspect;
	bounds[0] = -bounds[1];
	bounds[3] = size[1] * 0.5f / VR_SCOPE_EYE / magnification;
	bounds[2] = -bounds[3];
}
