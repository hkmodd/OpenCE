/* VR_HINTS.H

The hands' gestures told to a headset's player who has not found them:
vr_hints.c. No game types, so that the tests build it alone.
*/

#ifndef __VR_HINTS_H
#define __VR_HINTS_H

enum
{
	VR_HINT_NONE = -1,
	VR_HINT_DRAW,   /* no weapon in hand, one at a shoulder */
	VR_HINT_RELOAD, /* few rounds left and more to load */
	VR_HINT_RELOAD_TWO, /* ... a weapon in each hand, none free */
	VR_HINT_WHEEL,  /* at a wheel no hand holds */
	VR_HINT_STICKS, /* at a Ghost's sticks no hand holds */
	VR_HINT_GUN,    /* at a mounted gun no hand holds */
	VR_HINT_PUMP,   /* a weapon fired whose pump no hand has worked */
	VR_HINT_COUNT
};

struct vr_hints
{
	float waited[VR_HINT_COUNT]; /* how long each has been wanted, without a break */
	unsigned int told;           /* those told, a bit each */
	float quiet;                 /* until the next may be told */
};

/* a frame's: wanted has a bit for each gesture that the moment asks for and
the player does not make; the one to tell now, or VR_HINT_NONE */
int vr_hints_update(struct vr_hints *hints, unsigned int wanted, float seconds);
/* the player needs the gesture now: told at the next frame that wants it, or
again if it was (once the message before it has been read) */
void vr_hints_remind(struct vr_hints *hints, int hint);

#endif
