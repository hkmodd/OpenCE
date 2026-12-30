/*
VR_HINTS.C

The hands' gestures told to a headset's player who has not found them. A
gesture is told only once the moment has asked for it for some seconds and
the player has not made it, so that one who knows it never reads of it;
once each until the game is closed, and never two together.
*/

#include "vr_hints.h"

/* how long the player is left to find each, seconds */
static float const vr_hint_patience[VR_HINT_COUNT] = { 4.0f, 5.0f, 5.0f, 4.0f, 4.0f, 4.0f, 3.0f };
/* from one to the next: the time to read it and to try */
#define VR_HINT_QUIET 8.0f

int vr_hints_update(
	struct vr_hints *hints,
	unsigned int wanted,
	float seconds)
{
	int hint, told = VR_HINT_NONE;

	if (hints->quiet > 0.0f)
		hints->quiet -= seconds;
	for (hint = 0; hint < VR_HINT_COUNT; hint++)
	{
		if (!(wanted & (1u << hint)))
		{
			hints->waited[hint] = 0.0f;
			continue;
		}
		hints->waited[hint] += seconds;
		if (told == VR_HINT_NONE && !(hints->told & (1u << hint)) && !(hints->quiet > 0.0f) &&
			hints->waited[hint] >= vr_hint_patience[hint])
		{
			told = hint;
			hints->told |= 1u << hint;
			hints->quiet = VR_HINT_QUIET;
		}
	}
	return told;
}

void vr_hints_remind(
	struct vr_hints *hints,
	int hint)
{
	hints->told &= ~(1u << hint);
	hints->waited[hint] = vr_hint_patience[hint];
}
