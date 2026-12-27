/*
VR_WHEEL.C

A vehicle's wheel, or its two sticks, in the headset's player's hands (display.vr,
vr.vehicle_steering; vr_wheel.h has the frame everything is in).

A hand takes hold with its grip, at the rim within VR_WHEEL_REACH of it (or
VR_WHEEL_WANTED seconds after the press, reaching it), where it is: the
place on the rim turns with the wheel, and the wheel turns by as much as the
hand has moved about its middle since, one to one. Two hands turn it by the
middle of what each asks: moved together, neither up nor sideways, they do
not turn it. A hand that takes hold or lets go never moves the wheel, so
that it can be fed from hand to hand. It lets go with the grip alone: however
far its controller goes, in a fight nobody looks after it.

A hand that holds is drawn on the rim: the tube through its closed palm, its
thumb along the rim, its wrist free to lean about the tube as the
controller does, within what a wrist can. One that does not hold is its
controller, but for a wheel's face: a hand resting in it lies on it instead
of through it.

Two sticks are two controls. The moving hand's is the way the vehicle goes:
ahead, back and to the sides, at once. The other's is where it faces: to the
side or twisted, it turns; back, its guns rise, ahead, they sink. A hand's
push and its wrist's tilt count alike, so that a wrist alone does all of it.
With the moving hand's alone held, its twist turns.

A stick held tilts about its foot with its hand, as far as that hand pushes
it, and twists with it: the hand drawn stays closed about its grip and goes
where the stick does. Let go, it springs upright.

The wheel drawn is the hands' while they steer it, and eased back to the
game's own once they have let go.
*/

#include "vr_wheel.h"
#include <math.h>
#include <string.h>

/* a grip pressed this near the rim (metres) takes hold of it ... */
#define VR_WHEEL_REACH 0.13f
/* ... or that reaches it this soon after (seconds) */
#define VR_WHEEL_WANTED 0.25f
/* the hand that got in by its grip, still closed, has no such time, and
holds from this far, where it finds itself in the seat */
#define VR_WHEEL_BOARD_REACH 0.25f
/* a controller neither tracked nor gripped (it is off, or its battery is
flat) keeps its hold this long (seconds) */
#define VR_WHEEL_LOST 2.0f
/* out of any reach (metres) */
#define VR_WHEEL_FAR 1.0f
/* the way onto the rim and off it, and the drawn wheel's way back to the
game's (seconds) */
#define VR_WHEEL_HOLD_SECONDS 0.12f
#define VR_WHEEL_BACK_SECONDS 0.25f
/* a hand nearer the middle than this does not turn the wheel, further than
that all of it (metres): at the middle its angle is any */
#define VR_WHEEL_MIDDLE 0.03f
#define VR_WHEEL_ARM 0.08f
/* the wrist's lean about the tube, from straight back toward the driver (a
wheel) or straight behind a stick, in radians, and its fastest */
#define VR_WHEEL_LEAN_LEAST (-0.35f)
#define VR_WHEEL_LEAN_MOST 1.3f
#define VR_WHEEL_LEAN_SPEED 10.0f
/* a hand not holding lies this far off the wheel's face (metres), to this
far past the rim, and is its controller again this far behind the face */
#define VR_WHEEL_CLEAR 0.05f
#define VR_WHEEL_EDGE 0.05f
#define VR_WHEEL_THROUGH 0.10f
#define VR_WHEEL_BEHIND 0.20f
/* felt: each this much of a turn (radians) */
#define VR_WHEEL_NOTCH 0.2618f
/* sticks (metres, radians). A grip pressed this near one takes hold of it,
and the stick stands upright where the hand is: only what the hand does from
there moves it. What is measured is the stick's top, this far up from the
hand, so that a push and a tilt of the wrist count alike and add up; all the
way, and the little that does nothing (of the turning hand's, less: it
aims). A stick's twist turns too */
#define VR_STICK_REACH 0.20f
#define VR_STICK_JOINED 0.002f
#define VR_STICK_THIN 0.02f
#define VR_STICK_THICK 0.12f
#define VR_STICK_NEAR 0.12f
#define VR_STICK_TOP 0.15f
#define VR_STICK_TRAVEL 0.09f
#define VR_STICK_STILL 0.012f
#define VR_STICK_FINE 0.006f
#define VR_STICK_TWIST 0.70f
#define VR_STICK_TWIST_STILL 0.06f
/* the stick drawn, tilted all the way (radians), and its way back upright
once let go (seconds) */
#define VR_STICK_TILT 0.38f
#define VR_STICK_SPRING 0.06f
/* a piece of the hull is a stick no further from its grip than this, where
a corner is this near (metres); it turns about the middle of the ball at its
foot, this far up from its lowest */
#define VR_STICK_LONG 0.30f
#define VR_STICK_CORNER 0.10f
#define VR_STICK_BALL 0.04f

#define VR_WHEEL_PI 3.14159265f

static float vr_wheel_pin(
	float value,
	float least,
	float most)
{
	return value > least ? value < most ? value : most : least;
}

static float vr_wheel_wrap(
	float angle)
{
	return (float)atan2(sin(angle), cos(angle));
}

static float vr_wheel_smooth(
	float value)
{
	value = vr_wheel_pin(value, 0.0f, 1.0f);
	return value * value * (3.0f - 2.0f * value);
}

static float vr_wheel_dot(
	float const a[3],
	float const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float vr_wheel_apart(
	float const a[3],
	float const b[3])
{
	float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];

	return (float)sqrt(x * x + y * y + z * z);
}

/* `vector` made one long, `other` if it has no length */
static void vr_wheel_normal(
	float vector[3],
	float const other[3])
{
	float length = (float)sqrt(vr_wheel_dot(vector, vector));
	int axis;

	for (axis = 0; axis < 3; axis++)
		vector[axis] = length > 0.0001f ? vector[axis] / length : other[axis];
}

/* how far the controller is from what it can take hold of: the nearest of
the rim (anywhere within it counts as at it, but for its middle), or its own
stick */
static float vr_wheel_distance(
	struct vr_wheel_controls const *controls,
	int hand)
{
	float const *place = controls->hand[hand].place;
	float x = place[0], y = place[1], z = place[2], out;

	if (controls->sticks)
	{
		x -= controls->stick[hand].place[0];
		y -= controls->stick[hand].place[1];
		z -= controls->stick[hand].place[2];
		return (float)sqrt(x * x + y * y + z * z);
	}
	out = (float)sqrt(x * x + y * y);
	if (out < VR_WHEEL_MIDDLE)
		return VR_WHEEL_FAR;
	out = out > controls->radius ? out - controls->radius : 0.0f;
	return (float)sqrt(out * out + z * z);
}

/* `vector` turned by `angle` about `axis` (one long) */
static void vr_wheel_about(
	float const axis[3],
	float angle,
	float vector[3])
{
	float cosine = (float)cos(angle), sine = (float)sin(angle);
	float along = vr_wheel_dot(axis, vector) * (1.0f - cosine);
	float turned[3];
	int index;

	for (index = 0; index < 3; index++)
	{
		int next = (index + 1) % 3, last = (index + 2) % 3;

		turned[index] = vector[index] * cosine + axis[index] * along +
			(axis[next] * vector[last] - axis[last] * vector[next]) * sine;
	}
	for (index = 0; index < 3; index++)
		vector[index] = turned[index];
}

void vr_stick_turn(
	float const tilt[3],
	float const thumb[3],
	float const vector[3],
	float result[3])
{
	float angle = (float)sqrt(tilt[0] * tilt[0] + tilt[1] * tilt[1]);
	float axis[3];
	int index;

	for (index = 0; index < 3; index++)
		result[index] = vector[index];
	vr_wheel_about(thumb, tilt[2], result);
	if (angle > 0.0f)
	{
		axis[0] = -tilt[1] / angle;
		axis[1] = tilt[0] / angle;
		axis[2] = 0.0f;
		vr_wheel_about(axis, angle, result);
	}
}

/* the hand on the rim: its place, and its axes with the wrist leaning
wheel->hand[].lean; `base` and `away`, the directions that lean is between */
static void vr_wheel_rim(
	struct vr_wheel const *wheel,
	struct vr_wheel_controls const *controls,
	int hand,
	float place[3],
	float thumb[3],
	float wrist[3],
	float base[3],
	float away[3])
{
	float angle = wheel->hand[hand].at + wheel->turn;
	float cosine = (float)cos(angle), sine = (float)sin(angle);
	float side = wheel->hand[hand].side;
	int axis;

	if (controls->sticks)
	{
		/* (upright: the wrist behind it, or out to the hand's own side) */
		float const *up = controls->stick[hand].thumb;
		float foot = controls->stick[hand].foot, along;

		if (foot > 0.0f)
			vr_stick_turn(wheel->hand[hand].tilt, up, up, thumb);
		else
			memcpy(thumb, up, sizeof(controls->stick[hand].thumb));
		along = thumb[1];
		for (axis = 0; axis < 3; axis++)
		{
			place[axis] = controls->stick[hand].place[axis] + (thumb[axis] - up[axis]) * foot;
			base[axis] = thumb[axis] * along - (axis == 1 ? 1.0f : 0.0f);
		}
		vr_wheel_normal(base, base);
		for (axis = 0; axis < 3; axis++)
		{
			int next = (axis + 1) % 3, last = (axis + 2) % 3;

			away[axis] = (thumb[next] * base[last] - thumb[last] * base[next]) * (hand ? 1.0f : -1.0f);
		}
	}
	else
	{
		place[0] = cosine * controls->radius;
		place[1] = sine * controls->radius;
		place[2] = 0.0f;
		thumb[0] = -sine * side;
		thumb[1] = cosine * side;
		thumb[2] = 0.0f;
		base[0] = base[1] = 0.0f;
		base[2] = 1.0f;
		away[0] = cosine;
		away[1] = sine;
		away[2] = 0.0f;
	}
	for (axis = 0; axis < 3; axis++)
	{
		wrist[axis] = base[axis] * (float)cos(wheel->hand[hand].lean) +
			away[axis] * (float)sin(wheel->hand[hand].lean);
	}
}

/* the wrist's lean the controller asks for; `kept` where it says none (it
points along the tube) */
static float vr_wheel_lean(
	float const wrist[3],
	float const base[3],
	float const away[3],
	float kept)
{
	float along = vr_wheel_dot(wrist, base), out = vr_wheel_dot(wrist, away);

	if (along * along + out * out < 0.04f)
		return kept;
	return vr_wheel_pin((float)atan2(out, along), VR_WHEEL_LEAN_LEAST, VR_WHEEL_LEAN_MOST);
}

/* a hand resting in the wheel's face lies on it */
static float vr_wheel_face(
	struct vr_wheel_controls const *controls,
	float const place[3])
{
	float out = (float)sqrt(place[0] * place[0] + place[1] * place[1]);
	float within = vr_wheel_smooth((controls->radius + VR_WHEEL_EDGE - out) / VR_WHEEL_EDGE);
	float through = vr_wheel_smooth((place[2] + VR_WHEEL_BEHIND) / (VR_WHEEL_BEHIND - VR_WHEEL_THROUGH));

	return place[2] >= VR_WHEEL_CLEAR || controls->sticks ? place[2] :
		place[2] + (VR_WHEEL_CLEAR - place[2]) * within * through;
}

/* a push of -1 to 1, the first of it nothing */
static float vr_stick_push(
	float value,
	float still,
	float most)
{
	float push = vr_wheel_pin(((float)fabs(value) - still) / (most - still), 0.0f, 1.0f);

	return value < 0.0f ? -push : push;
}

/* what the hands that hold the sticks ask for: the moving hand's stick, the
way it is pushed; the other's, a turn and the guns' height. `at`, the hands
as the vehicle carries them, from where they took hold */
static void vr_sticks_steer(
	struct vr_wheel *wheel,
	struct vr_wheel_controls const *controls,
	float at[VR_WHEEL_HANDS][3],
	int held,
	struct vr_wheel_result *result)
{
	int hand, axis, moved;

	for (hand = 0; hand < VR_WHEEL_HANDS; hand++)
	{
		struct vr_wheel_hand const *state = &controls->hand[hand];
		float *push = wheel->hand[hand].push;
		float most, twist;

		if (!wheel->hand[hand].held)
			continue;
		if (state->tracked)
		{
			float tip[2], angle = wheel->hand[hand].wrist;
			int took = result->took & (1 << hand);

			for (axis = 0; axis < 2; axis++)
			{
				tip[axis] = at[hand][axis] + state->carried_thumb[axis] * VR_STICK_TOP;
				if (took)
					push[axis] = 0.0f;
				if (took || controls->jumped)
					wheel->hand[hand].tip[axis] = tip[axis] - push[axis];
				push[axis] = tip[axis] - wheel->hand[hand].tip[axis];
			}
			/* (a wrist straight over its stick has no way about it) */
			if (took || state->carried_wrist[0] * state->carried_wrist[0] +
				state->carried_wrist[1] * state->carried_wrist[1] > 0.1f)
			{
				angle = (float)atan2(state->carried_wrist[1], state->carried_wrist[0]);
			}
			if (took)
				wheel->hand[hand].twist = 0.0f;
			else if (!controls->jumped)
				wheel->hand[hand].twist += vr_wheel_wrap(angle - wheel->hand[hand].wrist);
			wheel->hand[hand].wrist = angle;
		}
		most = (float)sqrt(push[0] * push[0] + push[1] * push[1]);
		twist = wheel->hand[hand].twist;
		if (hand == controls->mover)
		{
			/* (its still middle is a circle: ahead stays straight ahead) */
			float part = most > 0.0f ? vr_stick_push(most, VR_STICK_STILL, VR_STICK_TRAVEL) / most : 0.0f;

			result->push[0] = push[0] * part;
			result->push[1] = push[1] * part;
			if (held == VR_WHEEL_HANDS)
				twist = 0.0f;
		}
		else
		{
			result->steer += vr_stick_push(push[0], VR_STICK_FINE, VR_STICK_TRAVEL);
			result->lift = -vr_stick_push(push[1], VR_STICK_FINE, VR_STICK_TRAVEL);
		}
		result->steer = vr_wheel_pin(result->steer - vr_stick_push(twist, VR_STICK_TWIST_STILL, VR_STICK_TWIST), -1.0f, 1.0f);
		/* (felt as it leaves its middle and at the end of its way) */
		twist = (float)fabs(twist) * (VR_STICK_TRAVEL / VR_STICK_TWIST);
		most = most > twist ? most : twist;
		moved = most >= VR_STICK_TRAVEL * (wheel->hand[hand].felt == 2 ? 0.9f : 1.0f) ? 2 :
			most > VR_STICK_STILL * (wheel->hand[hand].felt ? 0.5f : 1.0f) ? 1 : 0;
		if (moved > wheel->hand[hand].felt && result->hand[hand].haptic < 0.4f)
		{
			result->hand[hand].haptic = moved == 2 ? 0.4f : 0.12f;
			result->hand[hand].haptic_seconds = moved == 2 ? 0.03f : 0.01f;
		}
		wheel->hand[hand].felt = moved;
	}
	result->steering = 1;
}

/* the sticks as they are drawn: each tilted as its hand pushes it, and
twisted with it, or on its way back upright */
static void vr_sticks_tilt(
	struct vr_wheel *wheel,
	float seconds,
	struct vr_wheel_result *result)
{
	int hand, axis;

	for (hand = 0; hand < VR_WHEEL_HANDS; hand++)
	{
		float *tilt = wheel->hand[hand].tilt;
		float const *push = wheel->hand[hand].push;
		float far = (float)sqrt(push[0] * push[0] + push[1] * push[1]);

		if (wheel->hand[hand].held && result->steering)
		{
			far = VR_STICK_TILT / (far > VR_STICK_TRAVEL ? far : VR_STICK_TRAVEL);
			tilt[0] = push[0] * far;
			tilt[1] = push[1] * far;
			tilt[2] = vr_wheel_pin(wheel->hand[hand].twist, -VR_STICK_TWIST, VR_STICK_TWIST);
		}
		for (axis = 0; axis < 3; axis++)
		{
			if (!wheel->hand[hand].held || !result->steering)
				tilt[axis] *= (float)exp(-seconds / VR_STICK_SPRING);
			result->hand[hand].tilt[axis] = tilt[axis];
		}
	}
}

void vr_wheel_update(
	struct vr_wheel *wheel,
	struct vr_wheel_controls const *controls,
	struct vr_wheel_result *result)
{
	float seconds = vr_wheel_pin(controls->seconds, 0.0f, 0.1f);
	float reach = controls->sticks ? VR_STICK_REACH : VR_WHEEL_REACH;
	float asked = 0.0f, turn;
	float at[VR_WHEEL_HANDS][3];
	int hand, axis, held = 0, before = 0, changed = 0;

	memset(result, 0, sizeof(*result));
	for (hand = 0; hand < VR_WHEEL_HANDS; hand++)
		before += wheel->hand[hand].held;
	if (!before)
	{
		/* (as it is drawn: taken hold of, the wheel does not jump) */
		wheel->mix = vr_wheel_pin(wheel->mix - seconds / VR_WHEEL_BACK_SECONDS, 0.0f, 1.0f);
		wheel->turn = controls->turned + (wheel->kept - controls->turned) * vr_wheel_smooth(wheel->mix);
	}
	if (!(controls->lock > 0.0f))
		wheel->turn = controls->turned;

	/* who holds */
	for (hand = 0; hand < VR_WHEEL_HANDS; hand++)
	{
		struct vr_wheel_hand const *state = &controls->hand[hand];
		int press = state->pressed && !wheel->hand[hand].pressed;
		float distance = state->tracked ? vr_wheel_distance(controls, hand) : VR_WHEEL_FAR;

		wheel->hand[hand].pressed = state->pressed;
		for (axis = 0; axis < 3; axis++)
		{
			/* (the view turned, and the hands with it: each goes on from
			where it was) */
			if (controls->jumped && wheel->hand[hand].held && state->tracked)
				wheel->hand[hand].offset[axis] = wheel->hand[hand].last[axis] - state->carried[axis];
			at[hand][axis] = state->carried[axis] + wheel->hand[hand].offset[axis];
		}
		if (wheel->hand[hand].held)
		{
			wheel->hand[hand].lost = state->tracked || state->pressed ? 0.0f : wheel->hand[hand].lost + seconds;
			if ((controls->toggle ? press : !state->pressed && state->tracked) || wheel->hand[hand].lost > VR_WHEEL_LOST)
			{
				wheel->hand[hand].held = 0;
				wheel->hand[hand].wanted = 0.0f;
				changed = 1;
			}
			continue;
		}
		wheel->hand[hand].wanted = press || (state->boarded && state->pressed) ? VR_WHEEL_WANTED :
			state->pressed || controls->toggle ? wheel->hand[hand].wanted - seconds : 0.0f;
		if (wheel->hand[hand].wanted > 0.0f && distance < (state->boarded ? VR_WHEEL_BOARD_REACH : reach))
		{
			float angle = (float)atan2(state->place[1], state->place[0]);
			float place[3], thumb[3], wrist[3], base[3], away[3];

			wheel->hand[hand].held = 1;
			wheel->hand[hand].wanted = 0.0f;
			wheel->hand[hand].lost = 0.0f;
			for (axis = 0; axis < 3; axis++)
			{
				at[hand][axis] = state->place[axis];
				wheel->hand[hand].offset[axis] = state->place[axis] - state->carried[axis];
			}
			wheel->hand[hand].angle = angle;
			wheel->hand[hand].at = angle - wheel->turn;
			wheel->hand[hand].side = state->thumb[1] * (float)cos(angle) - state->thumb[0] * (float)sin(angle) < 0.0f ?
				-1.0f : 1.0f;
			vr_wheel_rim(wheel, controls, hand, place, thumb, wrist, base, away);
			wheel->hand[hand].lean = vr_wheel_lean(state->carried_wrist, base, away, 0.0f);
			changed = 1;
			result->took |= 1 << hand;
			result->hand[hand].haptic = 0.5f;
			result->hand[hand].haptic_seconds = 0.03f;
		}
		else if ((distance < reach) != wheel->hand[hand].near && fabs(distance - reach) > 0.01f)
		{
			/* (within reach: a touch says the grip would take it) */
			wheel->hand[hand].near = distance < reach;
			if (wheel->hand[hand].near)
			{
				result->hand[hand].haptic = 0.12f;
				result->hand[hand].haptic_seconds = 0.01f;
			}
		}
	}

	/* the wheel turned by the hands that hold it */
	for (hand = 0; hand < VR_WHEEL_HANDS; hand++)
	{
		struct vr_wheel_hand const *state = &controls->hand[hand];

		if (!wheel->hand[hand].held)
			continue;
		held++;
		result->held |= 1 << hand;
		/* (a hand joined or left: each goes on from the wheel as it is) */
		if (changed)
			wheel->hand[hand].turn = wheel->turn;
		if (state->tracked)
		{
			float out = (float)sqrt(at[hand][0] * at[hand][0] + at[hand][1] * at[hand][1]);
			float angle = (float)atan2(at[hand][1], at[hand][0]);

			memcpy(wheel->hand[hand].last, at[hand], sizeof(at[hand]));
			wheel->hand[hand].turn += vr_wheel_wrap(angle - wheel->hand[hand].angle) *
				vr_wheel_pin((out - VR_WHEEL_MIDDLE) / (VR_WHEEL_ARM - VR_WHEEL_MIDDLE), 0.0f, 1.0f);
			wheel->hand[hand].angle = angle;
		}
		asked += wheel->hand[hand].turn;
	}
	if (held && controls->lock > 0.0f && controls->sticks)
	{
		vr_sticks_steer(wheel, controls, at, held, result);
	}
	else if (held && controls->lock > 0.0f)
	{
		wheel->turn = vr_wheel_pin(asked / (float)held, -controls->lock, controls->lock);
		wheel->kept = wheel->turn;
		wheel->mix = 1.0f;
		turn = (float)fabs(wheel->turn);
		turn = vr_wheel_pin((turn - controls->still) / (controls->lock - controls->still), 0.0f, 1.0f);
		result->steering = 1;
		result->steer = wheel->turn > 0.0f ? -turn : turn;
		if (!before)
		{
			wheel->notch = wheel->turn;
			wheel->locked = turn >= 1.0f;
		}
		/* (felt as it turns, and at its lock) */
		if ((turn >= 1.0f && !wheel->locked) || fabs(wheel->turn - wheel->notch) >= VR_WHEEL_NOTCH)
		{
			int locks = turn >= 1.0f && !wheel->locked;

			wheel->notch = wheel->turn;
			for (hand = 0; hand < VR_WHEEL_HANDS; hand++)
			{
				if (wheel->hand[hand].held && result->hand[hand].haptic < (locks ? 0.4f : 0.1f))
				{
					result->hand[hand].haptic = locks ? 0.4f : 0.1f;
					result->hand[hand].haptic_seconds = locks ? 0.03f : 0.01f;
				}
			}
		}
		wheel->locked = turn >= (wheel->locked ? 0.95f : 1.0f);
	}
	result->turned = wheel->turn;
	if (controls->sticks)
		vr_sticks_tilt(wheel, seconds, result);

	/* the hands as they are drawn */
	for (hand = 0; hand < VR_WHEEL_HANDS; hand++)
	{
		struct vr_wheel_hand const *state = &controls->hand[hand];
		float place[3], thumb[3], wrist[3], base[3], away[3];
		float hold, along;

		wheel->hand[hand].hold = vr_wheel_pin(wheel->hand[hand].hold +
			(wheel->hand[hand].held ? seconds : -seconds) / VR_WHEEL_HOLD_SECONDS, 0.0f, 1.0f);
		hold = vr_wheel_smooth(wheel->hand[hand].hold);
		result->hand[hand].hold = hold;
		for (axis = 0; axis < 3; axis++)
		{
			result->hand[hand].place[axis] = state->place[axis];
			result->hand[hand].thumb[axis] = state->thumb[axis];
			result->hand[hand].wrist[axis] = state->wrist[axis];
		}
		result->hand[hand].place[2] = vr_wheel_face(controls, state->place);
		if (hold <= 0.0f)
			continue;
		vr_wheel_rim(wheel, controls, hand, place, thumb, wrist, base, away);
		if (state->tracked)
		{
			float step = vr_wheel_lean(state->carried_wrist, base, away, wheel->hand[hand].lean) - wheel->hand[hand].lean;

			wheel->hand[hand].lean += vr_wheel_pin(step, -VR_WHEEL_LEAN_SPEED * seconds, VR_WHEEL_LEAN_SPEED * seconds);
			vr_wheel_rim(wheel, controls, hand, place, thumb, wrist, base, away);
		}
		else
		{
			hold = 1.0f;
		}
		for (axis = 0; axis < 3; axis++)
		{
			result->hand[hand].place[axis] += (place[axis] - result->hand[hand].place[axis]) * hold;
			result->hand[hand].thumb[axis] += (thumb[axis] - result->hand[hand].thumb[axis]) * hold;
			result->hand[hand].wrist[axis] += (wrist[axis] - result->hand[hand].wrist[axis]) * hold;
		}
		vr_wheel_normal(result->hand[hand].thumb, thumb);
		along = vr_wheel_dot(result->hand[hand].wrist, result->hand[hand].thumb);
		for (axis = 0; axis < 3; axis++)
			result->hand[hand].wrist[axis] -= result->hand[hand].thumb[axis] * along;
		vr_wheel_normal(result->hand[hand].wrist, wrist);
	}
}

int vr_stick_grip(
	float const lines[][2][2],
	int count,
	float middle[2])
{
	unsigned char outline[VR_STICK_LINES];
	float nearest = VR_STICK_NEAR;
	int found = 0, joined = 1;
	int line, other, end, axis;

	if (count > VR_STICK_LINES)
		count = VR_STICK_LINES;
	for (line = 0; line < count; line++)
		outline[line] = (unsigned char)line;
	/* lines that meet are one outline's, which has its first line's number */
	while (joined)
	{
		joined = 0;
		for (line = 0; line < count; line++)
		{
			for (other = 0; other < line; other++)
			{
				for (end = 0; end < 4 && outline[line] != outline[other]; end++)
				{
					float const *a = lines[line][end & 1], *b = lines[other][end >> 1];

					if (fabsf(a[0] - b[0]) < VR_STICK_JOINED && fabsf(a[1] - b[1]) < VR_STICK_JOINED)
					{
						outline[line] = outline[other] = outline[line] < outline[other] ? outline[line] : outline[other];
						joined = 1;
					}
				}
			}
		}
	}
	for (other = 0; other < count; other++)
	{
		float least[2], most[2], away;

		if (outline[other] != other)
			continue;
		for (axis = 0; axis < 2; axis++)
		{
			least[axis] = most[axis] = lines[other][0][axis];
			for (line = other; line < count; line++)
			{
				for (end = 0; end < 2 && outline[line] == other; end++)
				{
					if (lines[line][end][axis] < least[axis])
						least[axis] = lines[line][end][axis];
					if (lines[line][end][axis] > most[axis])
						most[axis] = lines[line][end][axis];
				}
			}
		}
		if (most[0] - least[0] < VR_STICK_THIN || most[0] - least[0] > VR_STICK_THICK ||
			most[1] - least[1] < VR_STICK_THIN || most[1] - least[1] > VR_STICK_THICK)
		{
			continue;
		}
		away = sqrtf((least[0] + most[0]) * (least[0] + most[0]) + (least[1] + most[1]) * (least[1] + most[1])) * 0.5f;
		if (away < nearest)
		{
			nearest = away;
			middle[0] = (least[0] + most[0]) * 0.5f;
			middle[1] = (least[1] + most[1]) * 0.5f;
			found = 1;
		}
	}
	return found;
}

int vr_stick_piece(
	void const *places,
	int stride,
	int place_count,
	unsigned short const triangles[][3],
	int triangle_count,
	float unit,
	float const grip[3],
	float const up[3],
	unsigned char *piece,
	float *foot)
{
#define VR_STICK_PLACE(index) ((float const *)((char const *)places + (index) * stride))
	unsigned short found[VR_STICK_PIECE];
	float nearest = VR_STICK_CORNER * unit, lowest = 0.0f;
	int count = 0, done, index, triangle, corner;

	memset(piece, 0, (size_t)place_count);
	for (index = 0; index < place_count; index++)
	{
		float away = vr_wheel_apart(VR_STICK_PLACE(index), grip);

		if (away < nearest)
		{
			nearest = away;
			found[0] = (unsigned short)index;
			count = 1;
		}
	}
	if (!count)
		return 0;
	piece[found[0]] = 1;
	/* each corner found brings those at the same place (a seam's: the same
	corner with another normal) and those of its triangles */
	for (done = 0; done < count; done++)
	{
		float const *place = VR_STICK_PLACE(found[done]);
		float down[3];

		if (vr_wheel_apart(place, grip) > VR_STICK_LONG * unit)
			return 0;
		for (index = 0; index < 3; index++)
			down[index] = (place[index] - grip[index]) / unit;
		if (vr_wheel_dot(down, up) < lowest)
			lowest = vr_wheel_dot(down, up);
		for (index = 0; index < place_count; index++)
		{
			if (piece[index] || vr_wheel_apart(VR_STICK_PLACE(index), place) > VR_STICK_JOINED * 0.1f * unit)
				continue;
			if (count == VR_STICK_PIECE)
				return 0;
			piece[index] = 1;
			found[count++] = (unsigned short)index;
		}
		for (triangle = 0; triangle < triangle_count; triangle++)
		{
			unsigned short const *corners = triangles[triangle];

			if (corners[0] != found[done] && corners[1] != found[done] && corners[2] != found[done])
				continue;
			for (corner = 0; corner < 3; corner++)
			{
				if (piece[corners[corner]])
					continue;
				if (count == VR_STICK_PIECE)
					return 0;
				piece[corners[corner]] = 1;
				found[count++] = corners[corner];
			}
		}
	}
	*foot = -lowest - VR_STICK_BALL;
	return *foot > 0.0f ? count : 0;
#undef VR_STICK_PLACE
}
