/*
VR_PASS.C

The weapon in hand as it passes from one hand to the other in the headset. A
weapon that changes hands stays where it is in the world in that frame, and
goes with the hand that now holds it from there on, as a thing in the hand
does:

- held by its fore-end (the hand on its handle opened, the other keeps it:
  vr_input.c's fore), it turns about that hand and points as that hand turns
  it, by as much as it was turned from it when the other let go; only its
  fore-end comes the rest of the way into the palm;
- held by its handle again, by either hand, it settles in that hand as that
  hand holds a weapon, within VR_PASS_EASE.
*/

#ifndef HALO_GLES

#include <math.h>
#include <string.h>
#include "vr_math.h"
#include "vr_pass.h"

/* the weapon settles in the hand that took it in this long (seconds) */
#define VR_PASS_EASE 0.25f

static void vr_pass_conjugate(float const q[4], float out[4])
{
	out[0] = -q[0];
	out[1] = -q[1];
	out[2] = -q[2];
	out[3] = q[3];
}

int vr_pass_changes(struct vr_pass const *pass, struct vr_pass_frame const *frame)
{
	return pass->valid && pass->frame + 1 == frame->frame && pass->weapon == frame->weapon && frame->weapon &&
		(pass->hand != frame->hand || pass->fore != frame->fore);
}

void vr_pass_update(struct vr_pass *pass, struct vr_pass_frame const *frame)
{
	float const *hand = frame->places[frame->hand], *pointing = frame->pointings[frame->hand];
	float inverse[4], offset[3], carried[4], left;
	int axis;

	if (vr_pass_changes(pass, frame))
	{
		float const *was = pass->places[frame->hand];

		vr_pass_conjugate(pass->pointings[frame->hand], inverse);
		vr_quaternion_multiply(inverse, pass->aim, pass->turn);
		for (axis = 0; axis < 3; axis++)
			offset[axis] = pass->grip[axis] + frame->moved[axis] - was[axis];
		vr_rotate(inverse, offset, pass->place);
		pass->ease = VR_PASS_EASE;
	}
	else if (!pass->valid || pass->frame + 1 != frame->frame || pass->weapon != frame->weapon)
	{
		/* (first seen: in the hand, by its handle or its fore-end) */
		pass->turn[0] = pass->turn[1] = pass->turn[2] = 0.0f;
		pass->turn[3] = 1.0f;
		pass->ease = 0.0f;
	}
	left = pass->ease / VR_PASS_EASE;
	left = left * left * (3.0f - 2.0f * left);
	vr_quaternion_multiply(pointing, pass->turn, carried);
	if (frame->fore)
	{
		float end[3];

		vr_rotate(carried, frame->fore_end, end);
		vr_rotate(pointing, pass->place, offset);
		memcpy(pass->aim, carried, sizeof(pass->aim));
		for (axis = 0; axis < 3; axis++)
			pass->grip[axis] = hand[axis] - end[axis] + (left > 0.0f ? (offset[axis] + end[axis]) * left : 0.0f);
	}
	else
	{
		memcpy(pass->aim, frame->aim, sizeof(pass->aim));
		memcpy(pass->grip, hand, sizeof(pass->grip));
		if (left > 0.0f)
		{
			vr_quaternion_toward(frame->aim, carried, left, pass->aim);
			vr_rotate(pointing, pass->place, offset);
			for (axis = 0; axis < 3; axis++)
				pass->grip[axis] += offset[axis] * left;
		}
	}
	pass->ease = pass->ease > frame->seconds ? pass->ease - (frame->seconds > 0.0f ? frame->seconds : 0.0f) : 0.0f;
	pass->valid = 1;
	pass->frame = frame->frame;
	pass->weapon = frame->weapon;
	pass->hand = frame->hand;
	pass->fore = frame->fore;
	memcpy(pass->places, frame->places, sizeof(pass->places));
	memcpy(pass->pointings, frame->pointings, sizeof(pass->pointings));
}

#endif
