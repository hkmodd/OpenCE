/*
VR_HOOK_HAND.H

The hand that fires the grappling hook (vr.hook; port/linux/src/vr_hook_hand.c,
called by vr_input.c): an empty hand closed on nothing, its trigger pressed.
*/

#ifndef VR_HOOK_HAND_H
#define VR_HOOK_HAND_H

/* all zero before the first frame */
struct vr_hook_hand
{
	/* a toggled grip's: closed by a press till another */
	int toggled;
	/* how long it has been closed on nothing (seconds): long enough, its
	trigger is the hook's */
	float closed_seconds;
	int ready;
	/* the hook is out, till the hand opens or the game ends it; its trigger
	draws the rope in */
	int out, reel;
	/* how often it was fired, and the game's endings seen */
	unsigned long shots, ended;
};

/* a frame of a hand: its grip and its trigger as held, and as they were the
frame before; `free`, it holds nothing and its grip is for nothing else; the
grips are toggled; `ended` counts the hooks the game has ended by itself */
void vr_hook_hand_update(struct vr_hook_hand *hook, int grip, int grip_was, int trigger, int trigger_was, int free,
	int toggle, unsigned long ended, float seconds);

#endif
