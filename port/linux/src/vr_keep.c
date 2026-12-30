/*
VR_KEEP.C

A hand the headset does not see (display.vr).

A controller at the shoulder, the hip or behind the other arm is out of the
sensors' sight. The runtime guesses at its place for a tenth of a second or
two and then has none, though the hand is still there. In an evening's play of
three hours on a Rift the right controller alone was lost so 28 times, for 0.6 s
in the middle case and under 2 s in all but two, and it came back 11 cm from
where it went. Without a place for the weapon's hand no hand and no weapon was
drawn, and a grip that opened meanwhile was at no place.

So for VR_KEEP_SECONDS it is kept where it was beside the head, and goes with
the head as it moves: a player who walks or leans takes their hands along. It
does not go round with the head, which looks about over still shoulders. Its
turn is the controller's own while the runtime still gives one, which needs no
sight of it. After that it is not tracked, as one laid on a table.

What is kept is no motion: a stroke, a punch or a throw is not measured on it,
nor over the leap to where it is seen again (vr_hand.kept).
*/

#ifndef HALO_GLES

#include "vr_keep.h"
#include "vr_math.h"

#include <string.h>

#define VR_KEEP_SECONDS 2.0f

static void vr_keep_back(float const turn[4], float back[4])
{
	back[0] = -turn[0];
	back[1] = -turn[1];
	back[2] = -turn[2];
	back[3] = turn[3];
}

void vr_hands_keep(struct vr_keep *keep, struct vr_frame *frame, float seconds)
{
	int hand, axis;

	/* (LOCAL moved, or the headset off: where they were says nothing) */
	if (!frame->focused || keep->recentres != frame->recentres)
		memset(keep, 0, sizeof(*keep));
	keep->recentres = frame->recentres;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hand *state = &frame->hand[hand];
		float back[4], from[3];

		state->kept = 0;
		if (state->tracked)
		{
			vr_keep_back(state->grip.orientation, back);
			for (axis = 0; axis < 3; axis++)
			{
				keep->hand[hand].from_head[axis] = state->grip.position[axis] - frame->head.position[axis];
				from[axis] = state->aim.position[axis] - state->grip.position[axis];
			}
			vr_rotate(back, from, keep->hand[hand].aim_from);
			vr_quaternion_multiply(back, state->aim.orientation, keep->hand[hand].aim_turned);
			keep->hand[hand].known = 1;
			keep->hand[hand].unseen = 0.0f;
			continue;
		}
		keep->hand[hand].unseen += seconds;
		if (!keep->hand[hand].known || keep->hand[hand].unseen > VR_KEEP_SECONDS)
		{
			keep->hand[hand].known = 0;
			continue;
		}
		vr_rotate(state->grip.orientation, keep->hand[hand].aim_from, from);
		for (axis = 0; axis < 3; axis++)
		{
			state->grip.position[axis] = frame->head.position[axis] + keep->hand[hand].from_head[axis];
			state->aim.position[axis] = state->grip.position[axis] + from[axis];
		}
		vr_quaternion_multiply(state->grip.orientation, keep->hand[hand].aim_turned, state->aim.orientation);
		state->tracked = state->guessed = state->kept = 1;
	}
}

#endif /* HALO_GLES */
