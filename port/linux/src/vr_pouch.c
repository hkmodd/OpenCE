/*
VR_POUCH.C

The grenades hang on the armour's chest, and a hand that is empty takes one
there: the left hand at the left breast, the right one at the right. Its grip
closes on the grenade and holds it, the arm throws it as the hand opens, with
that hand's own swing (vr_input.c), and a hand that opens without one gives it
back. The kind is the one chosen, or the other when that is used up. Two hands
with nothing in them hold one each, and either gives its own to the other.

The place. The Chief's model has no pouch, and his belt is behind the chest
plate for the eyes that look down over it. In three hours of a player's hands
(973,807 frames, 1,658 grips closed) the magazines were taken lower and
farther out (0.47 to 0.66 m under the neck), the weapons over the shoulders
higher (0.14 m under it, and up), the weapon's own parts, its fore-end and the
hook farther ahead (0.2 m and more), and not one grip closed on the chest: it is
the one place in reach that nothing used. A controller held to a chest has its
grip 0.15 to 0.18 m before the neck, so that the place ends at 0.21: five of those
grips, in three hours, closed between there and 0.17. A real hand finds it unseen, as it
is on the body.

The hand is turned to the chest. In five evenings 33 grips closed there, and 32
were fists: they pointed ahead (0.66 to 0.99 of their way), to punch or to shoot
the hook from a bent elbow, and the one that took a grenade did not. So a hand
that points where the head faces takes none.

The quick throw. The trigger of an empty hand raised beside the face, as an arm
is to throw, has a grenade in it with no way to the chest; anywhere else that
trigger takes none.

It is measured from the neck, not the eyes: a head bent to look at the chest
carries the eyes 0.1 m ahead and down, and the chest stays.
*/

#include "vr_pouch.h"

#ifndef HALO_GLES

#include "vr_input.h"

#include <math.h>
#include <string.h>

/* the neck from the eyes (metres, along the head's own axes): below, behind */
#define VR_POUCH_NECK_BELOW 0.10f
#define VR_POUCH_NECK_BEHIND 0.09f
/* the breast from the neck (metres, the head's yaw): out to the hand's own
side, below, and ahead. A hand that points across the body, as one laid on the
chest does, holds its controller farther before it: VR_POUCH_AHEAD_LAID, when
its forward is this much across (VR_POUCH_ACROSS) and no more than
VR_POUCH_ALONG ahead */
#define VR_POUCH_OUT_NEAR 0.05f
#define VR_POUCH_OUT_FAR 0.27f
#define VR_POUCH_BELOW_NEAR 0.15f
#define VR_POUCH_BELOW_FAR 0.42f
#define VR_POUCH_BEHIND 0.06f
#define VR_POUCH_AHEAD 0.21f
#define VR_POUCH_AHEAD_LAID 0.25f
#define VR_POUCH_ACROSS 0.2f
#define VR_POUCH_ALONG 0.35f
/* a hand that points this much ahead (a cosine) is a fist */
#define VR_POUCH_FIST 0.60f
/* beside the face (metres from the eyes, the head's yaw): out to the hand's own
side, over and under, and ahead */
#define VR_POUCH_FACE_NEAR 0.08f
#define VR_POUCH_FACE_FAR 0.50f
#define VR_POUCH_FACE_UNDER 0.25f
#define VR_POUCH_FACE_OVER 0.40f
#define VR_POUCH_FACE_AHEAD 0.25f
/* a hand closes on the grenade in the other from this near (metres) */
#define VR_POUCH_PASS 0.16f
/* a hand slower than this feels the grenades it touches (metres a second) */
#define VR_POUCH_SLOW 0.6f

int vr_pouch_at(struct vr_frame const *frame, int hand)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f }, neck_from_eyes[3] =
		{ 0.0f, -VR_POUCH_NECK_BELOW, VR_POUCH_NECK_BEHIND };
	struct vr_hand const *state = &frame->hand[hand];
	float neck[3], place[3], points[3], ahead;
	int axis;

	if (!state->tracked)
		return 0;
	/* (both from the eyes, along the head's yaw: right, up, back) */
	vr_rotate(frame->head.orientation, neck_from_eyes, neck);
	for (axis = 0; axis < 3; axis++)
		neck[axis] += frame->head.position[axis];
	if (!vr_input_from_head(frame, neck, points) || !vr_input_from_head(frame, state->grip.position, place))
		return 0;
	for (axis = 0; axis < 3; axis++)
		place[axis] -= points[axis];
	/* (where the hand points, on the same axes) */
	vr_rotate(state->grip.orientation, local_forward, points);
	for (axis = 0; axis < 3; axis++)
		points[axis] += frame->head.position[axis];
	vr_input_from_head(frame, points, points);
	if (hand == VR_HAND_LEFT)
	{
		place[0] = -place[0];
		points[0] = -points[0];
	}
	ahead = points[0] < -VR_POUCH_ACROSS && -points[2] < VR_POUCH_ALONG ? VR_POUCH_AHEAD_LAID : VR_POUCH_AHEAD;
	return place[0] > VR_POUCH_OUT_NEAR && place[0] < VR_POUCH_OUT_FAR && place[1] < -VR_POUCH_BELOW_NEAR &&
		place[1] > -VR_POUCH_BELOW_FAR && place[2] < VR_POUCH_BEHIND && place[2] > -ahead;
}

int vr_pouch_turned(struct vr_frame const *frame, int hand)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	float points[3];
	int axis;

	vr_rotate(frame->hand[hand].aim.orientation, local_forward, points);
	for (axis = 0; axis < 3; axis++)
		points[axis] += frame->head.position[axis];
	return vr_input_from_head(frame, points, points) && -points[2] < VR_POUCH_FIST;
}

int vr_pouch_raised(struct vr_frame const *frame, int hand)
{
	float place[3], out;

	if (!frame->hand[hand].tracked || !vr_input_from_head(frame, frame->hand[hand].grip.position, place))
		return 0;
	out = hand == VR_HAND_LEFT ? -place[0] : place[0];
	return out > VR_POUCH_FACE_NEAR && out < VR_POUCH_FACE_FAR && place[1] > -VR_POUCH_FACE_UNDER &&
		place[1] < VR_POUCH_FACE_OVER && place[2] > -VR_POUCH_FACE_AHEAD;
}

/* a hand that could close on what the other holds */
static int vr_pouch_by(struct vr_hand const *hand, struct vr_hand const *other)
{
	float apart = 0.0f;
	int axis;

	for (axis = 0; axis < 3; axis++)
		apart += (hand->grip.position[axis] - other->grip.position[axis]) * (hand->grip.position[axis] - other->grip.position[axis]);
	return hand->tracked && other->tracked && apart < VR_POUCH_PASS * VR_POUCH_PASS;
}

/* the grenades of a kind in the hands */
static int vr_pouch_held(struct vr_pouch const *pouch, int const held[VR_HAND_COUNT], int type)
{
	int hand, count = 0;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
		count += held[hand] != VR_GRENADE_NONE && pouch->hand[hand].type == type;
	return count;
}

int vr_pouch_kind(struct vr_pouch const *pouch, struct vr_pouch_now const *now, int const held[VR_HAND_COUNT])
{
	int chosen = now->chosen == 1;

	if (now->game && (held[VR_HAND_LEFT] || held[VR_HAND_RIGHT]))
		return -1;
	if (now->left[chosen] > vr_pouch_held(pouch, held, chosen))
		return chosen;
	return !now->game && now->left[!chosen] > vr_pouch_held(pouch, held, !chosen) ? !chosen : -1;
}

int vr_pouch_update(struct vr_pouch *pouch, struct vr_frame const *frame, struct vr_pouch_now const *now,
	int held[VR_HAND_COUNT], float seconds)
{
	int hand, took = 0;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_pouch_hand *own = &pouch->hand[hand];

		own->seconds += seconds;
		own->opened = 0;
		if (!now->closed[hand])
			own->spent = 0;
		if (held[hand] == VR_GRENADE_GRIP)
		{
			own->opened = now->toggle ? now->pressed[hand] : !now->closed[hand];
			if (now->pulled[hand] && !own->opened && !now->game)
			{
				own->live = !own->live;
				pouch->triggers++;
				pouch->trigger_hand = hand;
			}
		}
		/* (thrown meanwhile, or lost with the player's life) */
		if (held[hand] && (now->left[own->type] < vr_pouch_held(pouch, held, own->type) ||
			(now->game && own->type != (now->chosen == 1))))
		{
			own->spent = held[hand] == VR_GRENADE_GRIP && now->closed[hand] && !now->toggle;
			own->opened = 0;
			held[hand] = VR_GRENADE_NONE;
		}
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_pouch_hand *own = &pouch->hand[hand], *other = &pouch->hand[!hand];
		int kind, touching;

		kind = !held[hand] && !own->spent && now->free[hand] ? vr_pouch_kind(pouch, now, held) : -1;
		touching = kind >= 0 && vr_pouch_at(frame, hand) && vr_pouch_turned(frame, hand);
		/* (felt as the hand comes to them, not as an arm swings past) */
		if (touching && !own->touching && now->speed[hand] < VR_POUCH_SLOW)
		{
			own->touching = 1;
			if (!now->pressed[hand])
			{
				pouch->touches++;
				pouch->touch_hand = hand;
			}
		}
		else if (!touching)
		{
			own->touching = 0;
		}
		if (!now->pressed[hand] || held[hand] || own->spent || !now->free[hand])
			continue;
		if (touching)
		{
			own->type = kind;
		}
		else if (held[!hand] == VR_GRENADE_GRIP && !other->opened && vr_pouch_by(&frame->hand[hand], &frame->hand[!hand]))
		{
			own->type = other->type;
			other->spent = now->closed[!hand] && !now->toggle;
			held[!hand] = VR_GRENADE_NONE;
			pouch->passes++;
			pouch->pass_hand = hand;
		}
		else
		{
			continue;
		}
		own->live = touching ? 0 : other->live;
		own->passed = !touching;
		own->seconds = 0.0f;
		held[hand] = VR_GRENADE_GRIP;
		took |= 1 << hand;
	}
	return took;
}

#endif
