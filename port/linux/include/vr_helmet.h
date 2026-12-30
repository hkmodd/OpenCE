/*
VR_HELMET.H

The helmet a headset's player takes off with both hands
(port/linux/src/vr_helmet.c, called by vr_input.c).
*/

#ifndef VR_HELMET_H
#define VR_HELMET_H

#include "halo_vr.h"

#ifndef HALO_GLES

/* where it is */
enum
{
	/* on the head */
	VR_HELMET_WORN = 0,
	/* on the head, both hands closed on it */
	VR_HELMET_PULLED,
	/* in one hand or both */
	VR_HELMET_HELD,
	/* on the hip */
	VR_HELMET_HUNG,
	/* let go of: on its way back to the head */
	VR_HELMET_RETURNS
};

/* all zero before the first frame */
struct vr_helmet
{
	int state;
	/* the seconds it has been so */
	float seconds;
	/* the hands that hold it, and the helmet's pose as each has it (from the
	hand's grip) */
	int held[VR_HAND_COUNT];
	struct vr_pose from_hand[VR_HAND_COUNT];
	/* a hand closed at the head that waits for the other: the seconds it has
	(0: none), and the head's place in the hand's as it closed */
	float claim[VR_HAND_COUNT];
	/* a closed hand that has let it go: its grip is for nothing else till it
	opens */
	int spent[VR_HAND_COUNT];
	/* where it is while it is not worn (LOCAL): the place of the eyes in it
	and the way it faces, as the head's pose with it on; and where it was as
	it was let go */
	struct vr_pose pose, from;
	/* it has been far enough from the head to be put on again */
	int away;
	/* the hip it hangs at (VR_HAND_LEFT or VR_HAND_RIGHT) */
	int side;
	/* the HUD's power, 0 to 1 */
	float power;
	int powered;
	/* how often it came off, went on, and was taken or hung */
	unsigned long offs, ons, moves;
};

/* a frame, as vr_input.c knows it */
struct vr_helmet_now
{
	/* the player may have it off at all: alive, on foot, in play (vr.helmet) */
	int can;
	/* no hand holds a weapon, and no weapon hangs at the hips */
	int unarmed, hips;
	/* the hand holds nothing and is at nothing else; its grip is closed, and
	has just closed */
	int free[VR_HAND_COUNT], closed[VR_HAND_COUNT], pressed[VR_HAND_COUNT];
	/* the hand is where a weapon that it could draw is kept */
	int keeps[VR_HAND_COUNT];
	/* the grips are toggled */
	int toggle;
};

/* once a frame, before the grips do anything else. A bit a hand whose grip
closed at the head and was not joined by the other: a press as any other, now */
int vr_helmet_update(struct vr_helmet *helmet, struct vr_frame const *frame, struct vr_helmet_now const *now,
	float seconds);
/* the hand's grip is the helmet's: it holds it, or waits for the other hand,
or has not opened since */
int vr_helmet_grip(struct vr_helmet const *helmet, int hand);
/* the hand is at the head's side, where the helmet is taken hold of */
int vr_helmet_at(struct vr_frame const *frame, int hand);
/* where it hangs at a hip, from the eyes along the head's yaw (right, up,
back; metres) */
void vr_helmet_hip(int side, float place[3]);

#endif

#endif
