/*
VR_HELMET.C

The helmet comes off as a helmet does: both hands empty, one at each side of
the head, closed on it, and lifted. It is then a thing in the hands: turned,
held in one, given to the other, hung at the hip. Lowered over the head it is
on again. Let go anywhere else it goes back on by itself, so that no player is
left looking for it, and whatever ends the walk (a seat, a death, a scene, a
level) has it on at once.

The hands. A player's hands are at the head often and for other things: he
settles the headset with both (more than twenty-five times in three hours),
draws from the shoulders with both at once, taps the lamp, scratches. What
tells them apart, over 973,807 frames of a player's evening: to settle the
headset the hands do not close; the shoulders' grips closed no nearer to the
head's sides than 0.05 m behind them and lower; and the lamp's hand was alone,
the other on a weapon. Both grips within VR_HELMET_TOGETHER, both at the sides,
both hands empty, and a lift of VR_HELMET_LIFT that the head does not make:
none of his did, once.

One hand's grip there waits that long for the other's, and is then the press it
would have been (vr_input.c).
*/

#include "vr_helmet.h"

#ifndef HALO_GLES

#include "vr_input.h"

#include <math.h>
#include <string.h>

/* the head's sides, from the eyes along the head's own axes (metres): out to
the hand's side, below and above, ahead and behind */
#define VR_HELMET_OUT_NEAR 0.05f
#define VR_HELMET_OUT_FAR 0.21f
#define VR_HELMET_BELOW 0.09f
#define VR_HELMET_ABOVE 0.17f
#define VR_HELMET_AHEAD 0.07f
#define VR_HELMET_BEHIND 0.17f
/* a hand that waits there for the other has gone, this far past them */
#define VR_HELMET_GONE 0.05f
/* the second hand closes within this of the first (seconds), and both lift it
by this much from the head (metres), each at least by a part of that, within a
while */
#define VR_HELMET_TOGETHER 0.35f
#define VR_HELMET_LIFT 0.09f
#define VR_HELMET_LIFT_EACH 0.05f
#define VR_HELMET_LIFT_SECONDS 1.5f
/* it is on again with the head this deep in it (metres from its own place),
upright and the right way round (cosines), once it was this far off */
#define VR_HELMET_ON 0.12f
#define VR_HELMET_AWAY 0.26f
#define VR_HELMET_UPRIGHT 0.5f
#define VR_HELMET_FACING 0.3f
/* a hand takes hold of it this near its middle (metres), which is this far
behind the eyes and above them */
#define VR_HELMET_REACH 0.26f
#define VR_HELMET_MIDDLE_BEHIND 0.08f
#define VR_HELMET_MIDDLE_ABOVE 0.02f
/* the hip: out, below and ahead of the eyes along the head's yaw; let go
within this of it, it hangs there (metres) */
#define VR_HELMET_HIP_OUT 0.26f
#define VR_HELMET_HIP_BELOW 0.66f
#define VR_HELMET_HIP_AHEAD 0.02f
#define VR_HELMET_HIP_REACH 0.30f
/* back to the head (seconds) */
#define VR_HELMET_BACK 0.35f
/* the HUD's power: gone in, and, after a moment, back in (seconds) */
#define VR_HELMET_DOWN 0.25f
#define VR_HELMET_WAKES 0.25f
#define VR_HELMET_UP 0.6f

static float const vr_helmet_middle[3] = { 0.0f, VR_HELMET_MIDDLE_ABOVE, VR_HELMET_MIDDLE_BEHIND };

static float vr_helmet_apart(float const a[3], float const b[3])
{
	return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

/* a place or a pose of `outer`'s, in the space `outer` is in; and one of that
space's in `outer`'s */
static void vr_helmet_out_of(struct vr_pose const *outer, float const place[3], float out[3])
{
	int axis;

	vr_rotate(outer->orientation, place, out);
	for (axis = 0; axis < 3; axis++)
		out[axis] += outer->position[axis];
}

static void vr_helmet_into(struct vr_pose const *outer, float const place[3], float out[3])
{
	float inverse[4], offset[3];
	int axis;

	for (axis = 0; axis < 3; axis++)
	{
		inverse[axis] = -outer->orientation[axis];
		offset[axis] = place[axis] - outer->position[axis];
	}
	inverse[3] = outer->orientation[3];
	vr_rotate(inverse, offset, out);
}

/* `pose` as the hand has it */
static void vr_helmet_grasp(struct vr_helmet *helmet, struct vr_hand const *hand, int index, struct vr_pose const *pose)
{
	float inverse[4];
	int axis;

	for (axis = 0; axis < 3; axis++)
		inverse[axis] = -hand->grip.orientation[axis];
	inverse[3] = hand->grip.orientation[3];
	vr_quaternion_multiply(inverse, pose->orientation, helmet->from_hand[index].orientation);
	vr_helmet_into(&hand->grip, pose->position, helmet->from_hand[index].position);
	helmet->held[index] = 1;
	helmet->claim[index] = 0.0f;
}

/* where the hands that hold it have it (one not seen keeps it where it was
seen last; both, half way between what each says) */
static void vr_helmet_carried(struct vr_helmet *helmet, struct vr_frame const *frame, struct vr_pose *pose)
{
	struct vr_pose each[VR_HAND_COUNT];
	int hand, count = 0, axis;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_pose const *grip = &frame->hand[hand].grip;

		if (!helmet->held[hand])
			continue;
		vr_quaternion_multiply(grip->orientation, helmet->from_hand[hand].orientation, each[count].orientation);
		vr_helmet_out_of(grip, helmet->from_hand[hand].position, each[count].position);
		count++;
	}
	if (!count)
		return;
	*pose = each[0];
	if (count > 1)
	{
		vr_quaternion_toward(each[0].orientation, each[1].orientation, 0.5f, pose->orientation);
		for (axis = 0; axis < 3; axis++)
			pose->position[axis] = 0.5f * (each[0].position[axis] + each[1].position[axis]);
	}
}

/* the hand is at the head's side, or no further than `past` from it */
static int vr_helmet_near(struct vr_frame const *frame, int hand, float past)
{
	float place[3];

	if (!frame->hand[hand].tracked)
		return 0;
	vr_helmet_into(&frame->head, frame->hand[hand].grip.position, place);
	if (hand == VR_HAND_LEFT)
		place[0] = -place[0];
	return place[0] > VR_HELMET_OUT_NEAR - past && place[0] < VR_HELMET_OUT_FAR + past &&
		place[1] > -VR_HELMET_BELOW - past && place[1] < VR_HELMET_ABOVE + past &&
		place[2] > -VR_HELMET_AHEAD - past && place[2] < VR_HELMET_BEHIND + past;
}

int vr_helmet_at(struct vr_frame const *frame, int hand)
{
	return vr_helmet_near(frame, hand, 0.0f);
}

void vr_helmet_hip(int side, float place[3])
{
	place[0] = side == VR_HAND_LEFT ? -VR_HELMET_HIP_OUT : VR_HELMET_HIP_OUT;
	place[1] = -VR_HELMET_HIP_BELOW;
	place[2] = -VR_HELMET_HIP_AHEAD;
}

/* the hand is where the helmet hangs, or its middle is, at `side` */
static int vr_helmet_at_hip(struct vr_frame const *frame, float const position[3], int side)
{
	float place[3], hip[3];

	vr_helmet_hip(side, hip);
	return vr_input_from_head(frame, position, place) && vr_helmet_apart(place, hip) < VR_HELMET_HIP_REACH;
}

int vr_helmet_grip(struct vr_helmet const *helmet, int hand)
{
	return helmet->held[hand] || helmet->claim[hand] > 0.0f || helmet->spent[hand];
}

static void vr_helmet_state(struct vr_helmet *helmet, int state)
{
	helmet->state = state;
	helmet->seconds = 0.0f;
}

/* on the head: the hands that held it do nothing else till they open */
static void vr_helmet_on(struct vr_helmet *helmet, struct vr_helmet_now const *now)
{
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (helmet->held[hand] && now->closed[hand])
			helmet->spent[hand] = 1;
		helmet->held[hand] = 0;
		helmet->claim[hand] = 0.0f;
	}
	vr_helmet_state(helmet, VR_HELMET_WORN);
}

/* both hands closed on it: how far each has lifted it from the head */
static void vr_helmet_pull(struct vr_helmet *helmet, struct vr_frame const *frame, struct vr_helmet_now const *now)
{
	float lift[VR_HAND_COUNT], place[3];
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (now->toggle ? now->pressed[hand] : !now->closed[hand])
		{
			vr_helmet_on(helmet, now);
			return;
		}
		/* (where the hand would have the eyes, seen from the head) */
		vr_helmet_out_of(&frame->hand[hand].grip, helmet->from_hand[hand].position, place);
		vr_helmet_into(&frame->head, place, place);
		lift[hand] = place[1];
	}
	vr_helmet_carried(helmet, frame, &helmet->pose);
	if (0.5f * (lift[0] + lift[1]) > VR_HELMET_LIFT && lift[0] > VR_HELMET_LIFT_EACH && lift[1] > VR_HELMET_LIFT_EACH)
	{
		vr_helmet_state(helmet, VR_HELMET_HELD);
		helmet->away = 0;
		helmet->offs++;
	}
	else if (helmet->seconds > VR_HELMET_LIFT_SECONDS)
	{
		vr_helmet_on(helmet, now);
	}
}

/* in the hands */
static void vr_helmet_hold(struct vr_helmet *helmet, struct vr_frame const *frame, struct vr_helmet_now const *now)
{
	static float const local_up[3] = { 0.0f, 1.0f, 0.0f }, local_forward[3] = { 0.0f, 0.0f, -1.0f };
	float middle[3], axes[4][3];
	int hand, side, axis;

	vr_helmet_carried(helmet, frame, &helmet->pose);
	vr_helmet_out_of(&helmet->pose, vr_helmet_middle, middle);
	if (vr_helmet_apart(helmet->pose.position, frame->head.position) > VR_HELMET_AWAY)
		helmet->away = 1;
	/* (over the head again, as it is worn) */
	vr_rotate(helmet->pose.orientation, local_up, axes[0]);
	vr_rotate(frame->head.orientation, local_up, axes[1]);
	vr_rotate(helmet->pose.orientation, local_forward, axes[2]);
	vr_rotate(frame->head.orientation, local_forward, axes[3]);
	if (helmet->away && vr_helmet_apart(helmet->pose.position, frame->head.position) < VR_HELMET_ON &&
		axes[0][0] * axes[1][0] + axes[0][1] * axes[1][1] + axes[0][2] * axes[1][2] > VR_HELMET_UPRIGHT &&
		axes[2][0] * axes[3][0] + axes[2][1] * axes[3][1] + axes[2][2] * axes[3][2] > VR_HELMET_FACING)
	{
		vr_helmet_on(helmet, now);
		helmet->ons++;
		return;
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (helmet->held[hand])
		{
			helmet->held[hand] = now->toggle ? !now->pressed[hand] : now->closed[hand];
			/* (a toggled grip's press that lets it go is for nothing else) */
			helmet->spent[hand] = !helmet->held[hand] && now->closed[hand];
		}
		else if (now->pressed[hand] && now->free[hand] && frame->hand[hand].tracked && !helmet->spent[hand] &&
			vr_helmet_apart(frame->hand[hand].grip.position, middle) < VR_HELMET_REACH)
		{
			vr_helmet_grasp(helmet, &frame->hand[hand], hand, &helmet->pose);
			helmet->moves++;
		}
	}
	if (helmet->held[VR_HAND_LEFT] || helmet->held[VR_HAND_RIGHT])
		return;
	/* (let go: at a hip it stays there, elsewhere it goes home) */
	for (side = 0; side < VR_HAND_COUNT && !now->hips; side++)
	{
		if (vr_helmet_at_hip(frame, middle, side))
		{
			helmet->side = side;
			helmet->moves++;
			vr_helmet_state(helmet, VR_HELMET_HUNG);
			return;
		}
	}
	for (axis = 0; axis < 3; axis++)
		helmet->from.position[axis] = helmet->pose.position[axis];
	memcpy(helmet->from.orientation, helmet->pose.orientation, sizeof(helmet->from.orientation));
	vr_helmet_state(helmet, VR_HELMET_RETURNS);
}

/* at the hip: an empty hand takes it, when no weapon is out */
static void vr_helmet_hang(struct vr_helmet *helmet, struct vr_frame const *frame, struct vr_helmet_now const *now)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f }, across[3] = { 0.0f, 1.0f, 0.0f };
	float forward[3], place[3], yaw;
	int hand, axis;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (!now->pressed[hand] || !now->free[hand] || !now->unarmed || helmet->spent[hand] ||
			!frame->hand[hand].tracked || !vr_helmet_at_hip(frame, frame->hand[hand].grip.position, helmet->side))
		{
			continue;
		}
		/* (upright in the hand, facing as the player does, its middle there) */
		vr_rotate(frame->head.orientation, local_forward, forward);
		yaw = atan2f(-forward[0], -forward[2]);
		for (axis = 0; axis < 3; axis++)
			helmet->pose.orientation[axis] = across[axis] * sinf(yaw * 0.5f);
		helmet->pose.orientation[3] = cosf(yaw * 0.5f);
		vr_rotate(helmet->pose.orientation, vr_helmet_middle, place);
		for (axis = 0; axis < 3; axis++)
			helmet->pose.position[axis] = frame->hand[hand].grip.position[axis] - place[axis];
		vr_helmet_grasp(helmet, &frame->hand[hand], hand, &helmet->pose);
		helmet->away = 1;
		helmet->moves++;
		vr_helmet_state(helmet, VR_HELMET_HELD);
		return;
	}
}

/* on the head: two empty hands that close at its sides together */
static int vr_helmet_worn(struct vr_helmet *helmet, struct vr_frame const *frame, struct vr_helmet_now const *now,
	float seconds)
{
	int hand, alone = 0;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (helmet->claim[hand] > 0.0f)
		{
			helmet->claim[hand] -= seconds;
			/* (it opened again, went away or waited in vain) */
			if (helmet->claim[hand] <= 0.0f || (!now->closed[hand] && !now->toggle) || !now->unarmed ||
				!vr_helmet_near(frame, hand, VR_HELMET_GONE))
			{
				helmet->claim[hand] = 0.0f;
				alone |= 1 << hand;
			}
		}
		/* (a shoulder that keeps a weapon is as near: it is that one's, unless
		the other hand is at the head too) */
		else if (now->pressed[hand] && now->unarmed && now->free[hand] && !helmet->spent[hand] &&
			vr_helmet_at(frame, hand) && (!now->keeps[hand] || vr_helmet_at(frame, !hand)))
		{
			helmet->claim[hand] = VR_HELMET_TOGETHER;
			vr_helmet_grasp(helmet, &frame->hand[hand], hand, &frame->head);
			helmet->claim[hand] = VR_HELMET_TOGETHER;
			helmet->held[hand] = 0;
		}
	}
	if (helmet->claim[VR_HAND_LEFT] > 0.0f && helmet->claim[VR_HAND_RIGHT] > 0.0f)
	{
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			helmet->claim[hand] = 0.0f;
			helmet->held[hand] = 1;
		}
		vr_helmet_state(helmet, VR_HELMET_PULLED);
	}
	return alone;
}

int vr_helmet_update(struct vr_helmet *helmet, struct vr_frame const *frame, struct vr_helmet_now const *now,
	float seconds)
{
	int hand, alone = 0, axis, on;
	float done;

	helmet->seconds += seconds;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (!now->closed[hand])
			helmet->spent[hand] = 0;
	}
	if (!now->can)
	{
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
			alone |= (helmet->claim[hand] > 0.0f) << hand;
		if (helmet->state != VR_HELMET_WORN || alone)
			vr_helmet_on(helmet, now);
	}
	else if (helmet->state == VR_HELMET_WORN)
	{
		alone = vr_helmet_worn(helmet, frame, now, seconds);
	}
	else if (helmet->state == VR_HELMET_PULLED)
	{
		vr_helmet_pull(helmet, frame, now);
	}
	else if (helmet->state == VR_HELMET_HELD)
	{
		vr_helmet_hold(helmet, frame, now);
	}
	else if (helmet->state == VR_HELMET_HUNG)
	{
		vr_helmet_hang(helmet, frame, now);
	}
	else
	{
		done = helmet->seconds / VR_HELMET_BACK;
		if (done >= 1.0f)
		{
			vr_helmet_on(helmet, now);
			helmet->ons++;
		}
		else
		{
			done = done * done * (3.0f - 2.0f * done);
			for (axis = 0; axis < 3; axis++)
			{
				helmet->pose.position[axis] = helmet->from.position[axis] +
					(frame->head.position[axis] - helmet->from.position[axis]) * done;
			}
			vr_quaternion_toward(helmet->from.orientation, frame->head.orientation, done, helmet->pose.orientation);
		}
	}
	/* (the HUD is the helmet's: gone as it leaves the head, back a moment
	after it is on) */
	on = helmet->state == VR_HELMET_WORN || helmet->state == VR_HELMET_PULLED;
	if (!helmet->powered)
	{
		helmet->powered = 1;
		helmet->power = 1.0f;
	}
	if (!on)
		helmet->power -= seconds / VR_HELMET_DOWN;
	else if (helmet->state == VR_HELMET_PULLED || helmet->seconds > VR_HELMET_WAKES || !now->can)
		helmet->power += seconds / VR_HELMET_UP;
	helmet->power = helmet->power < 0.0f ? 0.0f : helmet->power > 1.0f ? 1.0f : helmet->power;
	return alone;
}

#endif
