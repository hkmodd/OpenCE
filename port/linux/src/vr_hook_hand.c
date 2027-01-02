/*
VR_HOOK_HAND.C

The hook's hand. Closed on nothing it aims, its trigger fires, and held on it
draws the rope in; let go, the player hangs. Only the hand's opening lets go,
as with everything a hand holds, or the game, when there is nothing to hold
any more.

A grenade is the open hand's trigger: a hand that closes all at once, its
trigger with it, takes that as before.

The mark is for a hand that aims. Of the 251 shots of an evening nine in ten
came from a hand that pointed within 40 degrees of where the eyes looked and
went at less than 0.7 m/s; a fist held up to fight, two of them most of all,
had the mark dance before it all the same.
*/

#include "vr_hook_hand.h"

#ifndef HALO_GLES

#include <string.h>

/* a grip closed for so long before the trigger aims the hook (seconds) */
#define VR_HOOK_CLOSED 0.08f
/* the mark: shown to a hand that points so much where the eyes look (a cosine:
30 degrees) and goes slower than this (metres a second), for so long (seconds);
kept to 42 degrees and a quicker one; and how long it takes to come and to go */
#define VR_HOOK_MARK_AHEAD 0.866f
#define VR_HOOK_MARK_AHEAD_KEPT 0.743f
#define VR_HOOK_MARK_SPEED 0.9f
#define VR_HOOK_MARK_SPEED_KEPT 1.5f
#define VR_HOOK_MARK_STEADY 0.06f
#define VR_HOOK_MARK_COMES 0.10f
#define VR_HOOK_MARK_GOES 0.12f

void vr_hook_hand_update(struct vr_hook_hand *hook, int grip, int grip_was, int trigger, int trigger_was, int free,
	int toggle, unsigned long ended, float seconds)
{
	int closed = grip;

	if (toggle)
	{
		if (grip && !grip_was)
			hook->toggled = !hook->toggled && (free || hook->out);
		if (!free && !hook->out)
			hook->toggled = 0;
		closed = hook->toggled;
	}
	else
	{
		hook->toggled = 0;
	}
	if (hook->ended != ended)
	{
		hook->ended = ended;
		hook->out = 0;
	}
	if (!closed)
		hook->out = 0;
	if (!hook->out)
	{
		hook->ready = closed && free && hook->closed_seconds >= VR_HOOK_CLOSED;
		if (hook->ready && trigger && !trigger_was)
		{
			hook->out = 1;
			hook->shots++;
		}
	}
	hook->closed_seconds = closed && (free || hook->out) ? hook->closed_seconds + seconds : 0.0f;
	/* (the press that fires draws it in as it bites: held on, it pulls) */
	hook->reel = hook->out && trigger;
	hook->ready = hook->ready && !hook->out;
}

void vr_hook_hand_mark(struct vr_hook_hand *hook, float ahead, float speed, int fights, float seconds)
{
	int kept = hook->mark > 0.0f;

	if (!hook->ready)
	{
		hook->mark = hook->steady = 0.0f;
		return;
	}
	hook->steady = !fights && ahead > (kept ? VR_HOOK_MARK_AHEAD_KEPT : VR_HOOK_MARK_AHEAD) &&
		speed < (kept ? VR_HOOK_MARK_SPEED_KEPT : VR_HOOK_MARK_SPEED) ? hook->steady + seconds : 0.0f;
	hook->mark += hook->steady >= VR_HOOK_MARK_STEADY ? seconds / VR_HOOK_MARK_COMES :
		hook->steady > 0.0f ? 0.0f : -seconds / VR_HOOK_MARK_GOES;
	hook->mark = hook->mark < 0.0f ? 0.0f : hook->mark > 1.0f ? 1.0f : hook->mark;
}

#endif
