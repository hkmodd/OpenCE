/* VR_TURRET.C

A mounted gun in its gunner's hands, as the real one is held: each hand
closes about its own handle with the grip, and the gun turns about its mount
as its handles are moved, one to one.

The Warthog's are two upright handles at the ends of bars that reach back
from the gun, behind its mount: held as a motorcycle's are. The right hand
drawn back and the left pushed ahead turn the gun to the right; so do both
swung to the left, and the controllers turned to the right. Handles raised,
or the controllers pointed up, sink the barrels.

A player's arms go no further than some forty degrees, so past a few the view
goes round after the gun, the faster the further, with no end to it and no
step: hands held turned keep turning, hands brought back stop. Within those
few the view is still and the gun alone aims. Let go, the gun stays as it is
before the player.
*/

#include "vr_turret.h"

#include <math.h>
#include <string.h>

/* how near its handle a hand takes hold (metres), and how long after its
press it still does (seconds) */
#define VR_TURRET_REACH 0.20f
#define VR_TURRET_WANTED 0.25f
/* a controller neither tracked nor gripped keeps its hold this long */
#define VR_TURRET_LOST 2.0f
/* how much a controller's own turn counts for beside its place about the
mount's axis (metres squared: a hand 14 cm from the axis counts as much);
how far ahead of a hand the point is whose height tips the gun, so that a
controller pointed up counts as one raised; and the gun's pivot from its
handles, less than the gun's own: a person's arms move them less */
#define VR_TURRET_WRIST 0.02f
#define VR_TURRET_TIP 0.30f
#define VR_TURRET_LEVER 0.50f
/* how far the hands turn and tip the gun before the player */
#define VR_TURRET_YAW 1.05f
#define VR_TURRET_PITCH 1.05f
/* the gun's turn within which the view is still, how much further it turns
the fastest, how quickly it gets there (seconds), and how fast the middle
of a gun taken aside comes back before the player (a second) */
#define VR_TURRET_STILL 0.12f
#define VR_TURRET_FULL 0.50f
#define VR_TURRET_EASE 0.10f
#define VR_TURRET_CENTRE 0.35f

static float vr_turret_pin(float value, float least, float most)
{
	return value < least ? least : value > most ? most : value;
}

void vr_turret_update(struct vr_turret *turret, struct vr_turret_controls const *controls, struct vr_turret_result *result)
{
	float seconds = vr_turret_pin(controls->seconds, 0.0f, 0.1f);
	float across = 0.0f, along = 0.0f, height = 0.0f, asked, past;
	int hand, before = 0, changed = controls->jumped, count = 0;

	memset(result, 0, sizeof(*result));
	for (hand = 0; hand < VR_TURRET_HANDS; hand++)
	{
		struct vr_turret_hand const *state = &controls->hand[hand];
		int press = state->pressed && !turret->hand[hand].pressed;
		int near = state->tracked && state->distance < VR_TURRET_REACH + (turret->hand[hand].near ? 0.01f : 0.0f);

		turret->hand[hand].pressed = state->pressed;
		if (turret->hand[hand].held)
		{
			before = 1;
			turret->hand[hand].lost = state->tracked || state->pressed ? 0.0f : turret->hand[hand].lost + seconds;
			if ((controls->toggle ? press : !state->pressed && state->tracked) || turret->hand[hand].lost > VR_TURRET_LOST)
			{
				turret->hand[hand].held = 0;
				turret->hand[hand].wanted = 0.0f;
				result->let_go |= 1 << hand;
				changed = 1;
			}
		}
		else
		{
			turret->hand[hand].wanted = press ? VR_TURRET_WANTED :
				state->pressed || controls->toggle ? turret->hand[hand].wanted - seconds : 0.0f;
			if (near && turret->hand[hand].wanted > 0.0f)
			{
				turret->hand[hand].held = 1;
				turret->hand[hand].wanted = turret->hand[hand].lost = 0.0f;
				result->took |= 1 << hand;
				result->haptic[hand] = 0.5f;
				result->haptic_seconds[hand] = 0.03f;
				changed = 1;
			}
			else if (near && !turret->hand[hand].near)
			{
				/* (within reach: a touch says the grip would take it) */
				result->haptic[hand] = 0.12f;
				result->haptic_seconds[hand] = 0.01f;
			}
		}
		turret->hand[hand].near = near;
		result->held |= turret->hand[hand].held << hand;
	}

	/* (a gun taken aside turns nothing where it is taken) */
	if (result->held && !before)
		turret->middle = turret->yaw;
	turret->middle -= vr_turret_pin(turret->middle, -VR_TURRET_CENTRE * seconds, VR_TURRET_CENTRE * seconds);

	/* the gun turned by the hands that hold it: about the mount's axis, the
	turn that best takes the handles to them, and their fingers' ways; the
	pitch from their height */
	for (hand = 0; hand < VR_TURRET_HANDS; hand++)
	{
		struct vr_turret_hand const *state = &controls->hand[hand];
		float const *handle = state->handle;
		float *from = turret->hand[hand].from, *ahead = turret->hand[hand].ahead;
		float raised = state->place[2] + state->ahead[2] * VR_TURRET_TIP, place[2];

		if (!turret->hand[hand].held || !state->tracked)
			continue;
		if (changed)
		{
			/* (a hand joined or left: each goes on from the gun as it is) */
			float cosine = (float)cos(turret->yaw), sine = (float)sin(turret->yaw);

			from[0] = state->place[0] - (handle[0] * cosine - handle[1] * sine);
			from[1] = state->place[1] - (handle[0] * sine + handle[1] * cosine);
			from[2] = raised + turret->pitch * VR_TURRET_LEVER;
			ahead[0] = state->ahead[0] * cosine + state->ahead[1] * sine;
			ahead[1] = state->ahead[1] * cosine - state->ahead[0] * sine;
		}
		place[0] = state->place[0] - from[0];
		place[1] = state->place[1] - from[1];
		along += handle[0] * place[0] + handle[1] * place[1] +
			(ahead[0] * state->ahead[0] + ahead[1] * state->ahead[1]) * VR_TURRET_WRIST;
		across += handle[0] * place[1] - handle[1] * place[0] +
			(ahead[0] * state->ahead[1] - ahead[1] * state->ahead[0]) * VR_TURRET_WRIST;
		height += raised - from[2];
		count++;
	}
	if (count)
	{
		if (along * along + across * across > 1e-6f)
			turret->yaw = vr_turret_pin((float)atan2(across, along), -VR_TURRET_YAW, VR_TURRET_YAW);
		turret->pitch = vr_turret_pin(-height / ((float)count * VR_TURRET_LEVER), -VR_TURRET_PITCH, VR_TURRET_PITCH);
	}

	/* the view after it */
	asked = turret->yaw - turret->middle;
	past = vr_turret_pin(((float)fabs(asked) - VR_TURRET_STILL) / VR_TURRET_FULL, 0.0f, 1.0f);
	past *= 0.5f + 0.5f * past;
	asked = result->held ? (asked < 0.0f ? -past : past) * controls->most : 0.0f;
	turret->rate += (asked - turret->rate) * (1.0f - (float)exp(-seconds / VR_TURRET_EASE));
	if (!result->held && fabs(turret->rate) < 0.01f)
		turret->rate = 0.0f;
	result->turn = turret->rate * seconds;
}
