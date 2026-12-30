/*
VR_RUN.C

The run by the arms. What swings is one number, the free hand's height (its
way ahead counts half: an arm swings both) or, with both hands on the weapon,
the weapon's place to the side. Its turns are found with a little slack, so
that the tracking's noise is none, and each half swing long enough in space
and in time counts. Two in a row are a run; no turn for a while is its end. No
speed is asked of the hands: a tired player's small swings count as a sprinter's.

The pace gives the speed: two steps a second a little, 2.8 all of it. The
Chief's own legs take three. That is a sprinter's 39 km/h, and it looks slower
from the Chief's height; who goes on swinging gathers more, as a heavy body
does, up to a Spartan's 55 (they are said to run at 55 to 65). It comes slowly
and evenly, since what makes a seated head sick is not speed but its change,
and goes as evenly, over more than a second.
*/

#include "vr_run.h"

#ifndef HALO_GLES

#include <math.h>

/* back by this much is a turn (metres) */
#define VR_RUN_SLACK 0.03f
/* a half swing: its way at least, of one hand and of both on the weapon, and
its time (seconds: a player going all out swings one in 0.16, a hand that
shakes in 0.125) */
#define VR_RUN_WAY_ONE 0.14f
#define VR_RUN_WAY_BOTH 0.10f
#define VR_RUN_HALF_LEAST 0.14f
#define VR_RUN_HALF_MOST 0.60f
/* so many in a row begin it, and no turn for so many times their length ends
it */
#define VR_RUN_SWINGS 2
#define VR_RUN_STILL 1.6f
/* the stick, to begin and to go on: how far, and how near straight ahead
(the cosine of 45 and of 60 degrees) */
#define VR_RUN_PUSH 0.85f
#define VR_RUN_PUSH_ON 0.6f
#define VR_RUN_AHEAD 0.707f
#define VR_RUN_AHEAD_ON 0.5f
/* the pace in steps, half swings a second, from which it adds, and all; and
what it adds first */
#define VR_RUN_PACE_LEAST 2.0f
#define VR_RUN_PACE_MOST 2.8f
#define VR_RUN_SLOWEST 1.12f
/* the whole of what it adds comes in this long, and goes (seconds) */
#define VR_RUN_COMES 0.25f
#define VR_RUN_GOES 0.40f
/* the sprint begins after this much of a run, and comes and goes in this long
(seconds) */
#define VR_RUN_WARMS 0.8f
#define VR_RUN_SPRINT_COMES 2.5f
#define VR_RUN_SPRINT_GOES 1.2f

void vr_run_stop(struct vr_run *run)
{
	run->direction = run->swings = run->running = 0;
	run->farthest_seconds = run->turned_seconds = 0.0f;
}

/* the swing has turned back from its farthest place */
static void vr_run_turn(struct vr_run *run)
{
	float half = run->farthest_seconds;

	if (fabsf(run->farthest - run->turned) >= (run->way == VR_RUN_BOTH ? VR_RUN_WAY_BOTH : VR_RUN_WAY_ONE) &&
		half >= VR_RUN_HALF_LEAST && half <= VR_RUN_HALF_MOST)
	{
		/* (the first, from rest, is measured short) */
		run->half = run->swings > 1 ? 0.5f * (run->half + half) : half;
		run->swings++;
	}
	else
	{
		run->swings = 0;
	}
	run->turned = run->farthest;
	run->turned_seconds -= half;
	run->direction = -run->direction;
}

static void vr_run_swing(struct vr_run *run, float swing, float seconds)
{
	if (!run->direction)
	{
		/* (at rest it follows the hand as it drifts, till that swings away) */
		if (fabsf(swing - run->turned) <= VR_RUN_SLACK)
		{
			run->turned += (swing - run->turned) * (seconds < VR_RUN_COMES ? seconds / VR_RUN_COMES : 1.0f);
			return;
		}
		run->direction = swing > run->turned ? 1 : -1;
		run->farthest = swing;
		run->turned_seconds = run->farthest_seconds = 0.0f;
	}
	run->turned_seconds += seconds;
	if ((run->farthest - swing) * (float)run->direction > VR_RUN_SLACK)
	{
		vr_run_turn(run);
		run->farthest = swing;
		run->farthest_seconds = run->turned_seconds;
	}
	else if ((swing - run->farthest) * (float)run->direction > 0.0f)
	{
		run->farthest = swing;
		run->farthest_seconds = run->turned_seconds;
	}
	if (run->turned_seconds > VR_RUN_STILL * (run->swings >= VR_RUN_SWINGS ? run->half : VR_RUN_HALF_MOST))
	{
		vr_run_stop(run);
		run->turned = swing;
	}
}

float vr_run_update(struct vr_run *run, int way, float swing, float const stick[2], float seconds)
{
	float push = sqrtf(stick[0] * stick[0] + stick[1] * stick[1]), wanted = 1.0f, pace, step;

	if (run->scale < 1.0f)
		run->scale = 1.0f;
	if (way != run->way)
	{
		/* (a hand comes to the weapon or leaves it: the swing begins anew) */
		vr_run_stop(run);
		run->way = way;
		run->turned = swing;
	}
	run->ahead = push > (run->ahead ? VR_RUN_PUSH_ON : VR_RUN_PUSH) &&
		stick[1] > push * (run->ahead ? VR_RUN_AHEAD_ON : VR_RUN_AHEAD);
	if (way != VR_RUN_NONE)
		vr_run_swing(run, swing, seconds);
	run->running = way != VR_RUN_NONE && run->ahead && run->swings >= VR_RUN_SWINGS;
	pace = 0.0f;
	if (run->running)
	{
		pace = (1.0f / run->half - VR_RUN_PACE_LEAST) / (VR_RUN_PACE_MOST - VR_RUN_PACE_LEAST);
		pace = pace < 0.0f ? 0.0f : pace > 1.0f ? 1.0f : pace;
		wanted = VR_RUN_SLOWEST + (VR_RUN_FASTEST - VR_RUN_SLOWEST) * pace;
	}
	/* (toward as much of the sprint as the pace is worth: tired arms lose some) */
	run->going = run->running ? run->going + seconds : 0.0f;
	if (run->going < VR_RUN_WARMS)
		pace = 0.0f;
	step = seconds / (pace > run->sprint ? VR_RUN_SPRINT_COMES : VR_RUN_SPRINT_GOES);
	if (fabsf(pace - run->sprint) <= step)
		run->sprint = pace;
	else
		run->sprint += pace > run->sprint ? step : -step;
	/* (evenly at both ends) */
	wanted += (VR_RUN_SPRINT - VR_RUN_FASTEST) * run->sprint * run->sprint * (3.0f - 2.0f * run->sprint);
	step = (VR_RUN_FASTEST - 1.0f) * seconds / (wanted > run->scale ? VR_RUN_COMES : VR_RUN_GOES);
	if (fabsf(wanted - run->scale) <= step)
		run->scale = wanted;
	else
		run->scale += wanted > run->scale ? step : -step;
	return run->scale;
}

#endif
