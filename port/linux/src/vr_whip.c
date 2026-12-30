/*
VR_WHIP.C

The whip, as a player's hand does it. Measured over three hours of one
player's play, in which he whipped some fifty times: the wrist turns down at
650 to 2800 degrees a second, for 55 to 170 ms, often slanted (as much again
about the other axes), with the arm at up to 5.8 m/s; and it stops dead, from
its fastest to a third of that in 11 to 55 ms, and springs back. Nothing else
he did has that stop: a hand that aims down slows gently, a throw and a blow
carry on past the wrist, and a runner's arm turns slower. So the stop is what
is looked for, at once as it comes; how far the hand rose first, or how low it
ends, says nothing.
*/

#include "vr_whip.h"

#ifndef HALO_GLES

#include <math.h>
#include <string.h>

#include "vr_math.h"

/* the speeds are over this long (seconds): one frame's jump is no whip */
#define VR_WHIP_OVER 0.024f
/* at its fastest about the hand's side to side, and in all (radians a second:
600 and 900 degrees; an empty weapon's 500 and 700) */
#define VR_WHIP_SPEED 10.47f
#define VR_WHIP_SPEED_ALL 15.71f
#define VR_WHIP_EAGER 8.73f
#define VR_WHIP_EAGER_ALL 12.22f
/* it stops: from this part of its fastest down to this in so long (seconds) */
#define VR_WHIP_FAST 0.9f
#define VR_WHIP_STOP 0.3333f
#define VR_WHIP_SNAP 0.055f
#define VR_WHIP_EAGER_SNAP 0.095f
/* the arm goes no faster than this in the last VR_WHIP_ARM_SECONDS (metres a
second): a throw, a blow */
#define VR_WHIP_ARM 6.0f
#define VR_WHIP_ARM_SECONDS 0.26f
/* before that hand's next (seconds) */
#define VR_WHIP_WAIT 0.45f
/* the arms' swing: eased over so long (seconds), from so much on */
#define VR_WHIP_SWING_SECONDS 0.25f
#define VR_WHIP_SWING 0.5f

#define FRAME(age) (&whip->trace[(whip->count - 1 - (age)) % VR_WHIP_TRACE])

/* the hand's turns and way over the last `over` seconds from `age` on:
returns the seconds they took, 0 with too few frames */
static float vr_whip_over(struct vr_whip const *whip, int age, float over, float turn[3], float *gone)
{
	int kept = whip->count < VR_WHIP_TRACE ? whip->count : VR_WHIP_TRACE, axis;
	float seconds = 0.0f;

	turn[0] = turn[1] = turn[2] = *gone = 0.0f;
	for (; age < kept && seconds < over; age++)
	{
		struct vr_whip_frame const *frame = FRAME(age);

		for (axis = 0; axis < 3; axis++)
			turn[axis] += frame->turn[axis];
		*gone += frame->gone;
		seconds += frame->seconds;
	}
	return seconds < over ? 0.0f : seconds;
}

/* the arm's fastest of late (metres a second) */
static float vr_whip_arm(struct vr_whip const *whip)
{
	int kept = whip->count < VR_WHIP_TRACE ? whip->count : VR_WHIP_TRACE, age;
	float fastest = 0.0f, back = 0.0f, turn[3], gone, seconds;

	for (age = 0; age < kept && back < VR_WHIP_ARM_SECONDS; age++)
	{
		seconds = vr_whip_over(whip, age, VR_WHIP_OVER, turn, &gone);
		if (seconds > 0.0f && gone / seconds > fastest)
			fastest = gone / seconds;
		back += FRAME(age)->seconds;
	}
	return fastest;
}

int vr_whip_update(struct vr_whip *whip, float const pointing[4], float gone, int eager, float seconds)
{
	struct vr_whip_frame *frame;
	float turn[3], over, down, all, way, most, most_all;
	int axis, whipped = 0;

	if (!(seconds > 0.0f))
		return 0;
	if (whip->wait > 0.0f)
		whip->wait -= seconds;
	if (!(whip->last[0] * whip->last[0] + whip->last[1] * whip->last[1] + whip->last[2] * whip->last[2] +
		whip->last[3] * whip->last[3] > 0.5f))
	{
		memcpy(whip->last, pointing, sizeof(whip->last));
		return 0;
	}
	/* (the count goes round with the trace, never back under its length) */
	if (whip->count == 2 * VR_WHIP_TRACE)
		whip->count = VR_WHIP_TRACE;
	frame = &whip->trace[whip->count++ % VR_WHIP_TRACE];
	{
		float inverse[4], turned[4], twice;

		inverse[0] = -whip->last[0];
		inverse[1] = -whip->last[1];
		inverse[2] = -whip->last[2];
		inverse[3] = whip->last[3];
		vr_quaternion_multiply(inverse, pointing, turned);
		/* (a frame's turn is small: twice the vector's part, the shorter way) */
		twice = turned[3] < 0.0f ? -2.0f : 2.0f;
		for (axis = 0; axis < 3; axis++)
			frame->turn[axis] = twice * turned[axis];
	}
	frame->gone = gone;
	frame->seconds = seconds;
	memcpy(whip->last, pointing, sizeof(whip->last));
	over = vr_whip_over(whip, 0, VR_WHIP_OVER, turn, &way);
	if (!(over > 0.0f))
		return 0;
	down = -turn[0] / over;
	all = sqrtf(turn[0] * turn[0] + turn[1] * turn[1] + turn[2] * turn[2]) / over;
	most = eager ? VR_WHIP_EAGER : VR_WHIP_SPEED;
	most_all = eager ? VR_WHIP_EAGER_ALL : VR_WHIP_SPEED_ALL;
	whip->since += seconds;
	if (down > whip->fastest)
		whip->fastest = down;
	if (down >= whip->fastest * VR_WHIP_FAST)
		whip->since = 0.0f;
	if (whip->fastest > 0.0f && all > whip->fastest_all)
		whip->fastest_all = all;
	if (whip->fastest > 0.0f && down <= whip->fastest * VR_WHIP_STOP)
	{
		whipped = whip->fastest >= most && whip->fastest_all >= most_all && whip->wait <= 0.0f &&
			whip->since <= (eager ? VR_WHIP_EAGER_SNAP : VR_WHIP_SNAP) && vr_whip_arm(whip) <= VR_WHIP_ARM;
		whip->fastest = whip->fastest_all = 0.0f;
	}
	else if (whip->since > VR_WHIP_EAGER_SNAP)
	{
		/* (it slows gently: from here, what it does next) */
		whip->fastest = down > 0.0f ? down : 0.0f;
		whip->fastest_all = all;
		whip->since = 0.0f;
	}
	if (whipped)
		whip->wait = VR_WHIP_WAIT;
	return whipped;
}

void vr_whip_lost(struct vr_whip *whip)
{
	float wait = whip->wait;

	memset(whip, 0, sizeof(*whip));
	whip->wait = wait;
}

int vr_whip_arms_swing(float *against, float left_up, float right_up, float seconds)
{
	float part = seconds < VR_WHIP_SWING_SECONDS ? seconds / VR_WHIP_SWING_SECONDS : 1.0f;

	*against += (-left_up * right_up - *against) * part;
	return *against > VR_WHIP_SWING;
}

#endif
