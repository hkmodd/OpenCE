/*
VR_HOOK_HAND.C

The hook's hand. Closed on nothing it aims, its trigger fires, and held on it
draws the rope in; let go, the player hangs. Only the hand's opening lets go,
as with everything a hand holds, or the game, when there is nothing to hold
any more.

A grenade is the open hand's trigger: a hand that closes all at once, its
trigger with it, takes that as before.
*/

#include "vr_hook_hand.h"

#ifndef HALO_GLES

#include <string.h>

/* a grip closed for so long before the trigger aims the hook (seconds) */
#define VR_HOOK_CLOSED 0.08f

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

#endif
