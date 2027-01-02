/*
VR_LUNGE.C

The energy sword's lunge (vr.sword_lunge): Halo 2's, asked for with the hand.

The trigger of the hand that holds the sword and a stroke of that arm, both
within VR_LUNGE_TOGETHER of each other, whichever is first: a finger closes a
little before or after the arm goes. Neither alone moves the player. With the
trigger meant, the arm need not strike as hard as to cut.

The trigger by itself lights the blade and puts it out: a press lights one that
is in; a tap, of a hand at rest and with no foe near, puts out one that is not.
Held, it charges the blade, which shows what it is for.

Its speed is the hook's (vr_rope.c), reached in four ticks and left so.
It ends at the foe, at what is in the way, when the hand is drawn back, or in
VR_LUNGE_LONGEST.
*/

#ifndef HALO_GLES

#include "vr_lunge.h"

#include <math.h>
#include <string.h>

/* the trigger is held from here (0 to 1) */
#define VR_LUNGE_TRIGGER 0.5f
#define VR_LUNGE_TOGETHER 0.2f
/* a stroke: this much of a blow, of an arm this fast (metres a second) */
#define VR_LUNGE_STROKE 0.4f
#define VR_LUNGE_ARM 1.4f
/* the arm has come to rest: the next stroke is another */
#define VR_LUNGE_REST 0.7f
/* the look within 30 degrees of the foe, the blade within 75 */
#define VR_LUNGE_LOOK 0.866f
#define VR_LUNGE_BLADE 0.259f
/* metres a second, and a second */
#define VR_LUNGE_SPEED 18.0f
#define VR_LUNGE_QUICKENS 135.0f
#define VR_LUNGE_TICK (1.0f / 30.0f)
#define VR_LUNGE_LONGEST 0.9f
/* it is there; and what is in the way: this part of the speed asked for so
many ticks */
#define VR_LUNGE_THERE 0.01f
#define VR_LUNGE_HELD 0.5f
#define VR_LUNGE_HELD_TICKS 2
/* the hand drawn back so far behind where its stroke began, this fast, and
straight. (Of an evening's strokes one arm in five was drawn back 20 cm within
the time a lunge takes, and one in thirty behind its start: the first is how an
arm strikes, and not a change of mind) */
#define VR_LUNGE_BACK 0.05f
#define VR_LUNGE_BACK_SPEED 1.0f
#define VR_LUNGE_BACK_STRAIGHT 0.8f
/* a tap is no longer than this (seconds), of a blade that was still for so
long and is (metres a second, its middle); and it waits so long for the stroke
that a finger may come before */
#define VR_LUNGE_TAP 0.28f
#define VR_LUNGE_STILL 0.20f
#define VR_LUNGE_STIRS 1.5f
#define VR_LUNGE_WAITS 0.12f
/* the blade charges in this long, and is over it in this (seconds) */
#define VR_LUNGE_CHARGES 0.35f
#define VR_LUNGE_CALMS 0.15f

void vr_lunge_taken(struct vr_lunge_press *press)
{
	memset(press, 0, sizeof(*press));
	press->held = press->lit = 1;
}

int vr_lunge_trigger(struct vr_lunge_press *press, int out, float trigger, float speed, int busy, float seconds)
{
	int held = trigger >= VR_LUNGE_TRIGGER, was = press->held, told = VR_LUNGE_NOTHING;

	press->held = held;
	press->still = speed < VR_LUNGE_STIRS ? press->still + seconds : 0.0f;
	press->charge += held && out ? seconds / VR_LUNGE_CHARGES : -seconds / VR_LUNGE_CALMS;
	press->charge = press->charge > 1.0f ? 1.0f : press->charge > 0.0f ? press->charge : 0.0f;
	if (held && !was)
	{
		press->lit = !out;
		press->tap = out && press->still > VR_LUNGE_STILL;
		press->pressed = press->waits = 0.0f;
		if (!out)
			told = VR_LUNGE_LIGHTS;
	}
	if (held)
		press->pressed += seconds;
	if (busy || !(press->still > 0.0f) || press->pressed > VR_LUNGE_TAP)
	{
		press->tap = 0;
		press->waits = 0.0f;
	}
	if (held || !out)
		return told;
	if (press->tap && was)
	{
		press->waits = VR_LUNGE_WAITS;
	}
	else if (press->waits > 0.0f)
	{
		press->waits -= seconds;
		if (!(press->waits > 0.0f))
		{
			press->waits = 0.0f;
			press->tap = 0;
			told = VR_LUNGE_DARKENS;
		}
	}
	return told;
}

int vr_lunge_asked(struct vr_lunge_hand *hand, float const place[3], float trigger, float cut, float speed,
	float seconds)
{
	hand->trigger = trigger >= VR_LUNGE_TRIGGER ? 0.0f : hand->trigger + seconds;
	hand->stroke = cut >= VR_LUNGE_STROKE && speed >= VR_LUNGE_ARM ? 0.0f : hand->stroke + seconds;
	if (speed < VR_LUNGE_REST)
	{
		hand->spent = 0;
		memcpy(hand->from, place, sizeof(hand->from));
	}
	return !hand->spent && hand->trigger <= VR_LUNGE_TOGETHER && hand->stroke <= VR_LUNGE_TOGETHER;
}

void vr_lunge_given(struct vr_lunge_hand *hand)
{
	hand->spent = 1;
	hand->stroke = hand->trigger = 2.0f * VR_LUNGE_TOGETHER;
}

float vr_lunge_choice(float look, float blade, float away)
{
	if (look < VR_LUNGE_LOOK || blade < VR_LUNGE_BLADE || away < VR_LUNGE_NEAR || away > VR_LUNGE_FAR)
		return 0.0f;
	/* (whom he looks at, then whom the blade points at, then the nearest) */
	return 1.0f + 4.0f * (look - VR_LUNGE_LOOK) / (1.0f - VR_LUNGE_LOOK) + blade + (VR_LUNGE_FAR - away) / VR_LUNGE_FAR;
}

void vr_lunge_begin(struct vr_lunge *lunge, float speed)
{
	memset(lunge, 0, sizeof(*lunge));
	lunge->on = 1;
	lunge->speed = speed > 0.0f ? speed : 0.0f;
}

float vr_lunge_tick(struct vr_lunge *lunge, float left, float went)
{
	float brakes, speed;

	if (!lunge->on)
		return 0.0f;
	/* (the first tick's speed is not gone yet) */
	lunge->held = lunge->seconds > 0.0f && went < VR_LUNGE_HELD * lunge->speed ? lunge->held + 1 : 0;
	lunge->seconds += VR_LUNGE_TICK;
	if (left <= VR_LUNGE_THERE || lunge->held >= VR_LUNGE_HELD_TICKS || lunge->seconds > VR_LUNGE_LONGEST)
	{
		lunge->on = 0;
		return 0.0f;
	}
	speed = lunge->speed + VR_LUNGE_QUICKENS * VR_LUNGE_TICK;
	/* (what it can still stop from in the way that is left, a tick at a
	time) */
	brakes = sqrtf(2.0f * VR_LUNGE_BRAKES * left + VR_LUNGE_BRAKES * VR_LUNGE_TICK * VR_LUNGE_BRAKES * VR_LUNGE_TICK * 0.25f) -
		VR_LUNGE_BRAKES * VR_LUNGE_TICK * 0.5f;
	speed = speed < VR_LUNGE_SPEED ? speed : VR_LUNGE_SPEED;
	speed = speed < brakes ? speed : brakes;
	speed = speed < left / VR_LUNGE_TICK ? speed : left / VR_LUNGE_TICK;
	lunge->speed = speed;
	return speed;
}

int vr_lunge_drawn_back(struct vr_lunge *lunge, float along, float ahead, float speed)
{
	if (!lunge->on)
		return 0;
	if (ahead > -VR_LUNGE_BACK_SPEED || -ahead < VR_LUNGE_BACK_STRAIGHT * speed || along > -VR_LUNGE_BACK)
		return 0;
	lunge->on = 0;
	return 1;
}

#endif
