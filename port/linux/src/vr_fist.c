/*
VR_FIST.C

A closed fist's punch, with no game in it.

It is as hard as the hand is fast, at its fastest: measured on a player's own
(an evening of them), half of their thrusts are over 3 to 4.5 metres a second,
a tenth over 5.4 to 6.7, and the hardest is 9. So it does not land in the first
frame that is fast enough, as a slap does, but as the fist slows, or after it
has touched for a moment: by then it has shown how hard it is. The arm feels no
wait: that is three or four frames, while it still goes out.

It draws back before it strikes again, and nothing else is asked of it: two
fists strike as fast as the arms go.

(In every build: a host with no headset reckons its guests' by it.)
*/

#include "vr_fist.h"

#include <math.h>
#include <string.h>

/* the velocity is smoothed over this (seconds: two frames) */
#define VR_FIST_SMOOTH 0.02f
/* closed for this long it is a fist (seconds: a hand that closes on
something as it swings takes that) */
#define VR_FIST_CLOSED 0.05f
/* slower than this it has stopped (metres a second), and may strike again */
#define VR_FIST_REST 1.2f
/* it has gone this far since (metres: no jump of the tracking's) */
#define VR_FIST_PATH 0.10f
/* it lands when it is this much slower than at its fastest, or has touched
for this long (seconds); how fast it was is forgotten at this rate (metres a
second, a second) */
#define VR_FIST_SLOWS 0.9f
#define VR_FIST_TOUCHES 0.05f
#define VR_FIST_FORGETS 15.0f
/* no sooner than this after the last (seconds) */
#define VR_FIST_WAIT 0.12f

/* the speeds (metres a second) of the softest punch and of the hardest */
#define VR_FIST_SOFT 2.0f
#define VR_FIST_HARD 6.5f
/* the times the game's blow that they hurt */
#define VR_FIST_HURTS 0.7f
#define VR_FIST_HURTS_HARD 3.0f
/* ... and at most, another player */
#define VR_FIST_ON_PLAYER 1.5f
/* a vehicle is shoved this many times harder by the hardest */
#define VR_FIST_SHOVES 6.0f
/* the speeds they give a body of weight 1 (metres a second), and how far over
the fist's own way it goes (the tangent): the hardest sends it into the air */
#define VR_FIST_THROWS 1.5f
#define VR_FIST_THROWS_HARD 18.0f
#define VR_FIST_LIFTS 0.25f
#define VR_FIST_LIFTS_HARD 0.60f

int vr_fist_update(struct vr_fist *fist, int closed, float const moving[3], int back, int touching, float least,
	float seconds)
{
	float blend = seconds < VR_FIST_SMOOTH ? seconds / VR_FIST_SMOOTH : 1.0f, speed;
	int axis;

	if (!closed)
	{
		memset(fist, 0, sizeof(*fist));
		return 0;
	}
	fist->closed += seconds;
	fist->wait -= seconds;
	speed = sqrtf(moving[0] * moving[0] + moving[1] * moving[1] + moving[2] * moving[2]);
	if (speed > VR_FIST_MOST)
	{
		fist->fastest = fist->touched = fist->path = 0.0f;
		return 0;
	}
	fist->path += speed * seconds;
	for (axis = 0; axis < 3; axis++)
		fist->velocity[axis] += (moving[axis] - fist->velocity[axis]) * blend;
	speed = sqrtf(fist->velocity[0] * fist->velocity[0] + fist->velocity[1] * fist->velocity[1] +
		fist->velocity[2] * fist->velocity[2]);
	fist->fastest -= VR_FIST_FORGETS * seconds;
	if (speed < VR_FIST_REST)
	{
		/* (what it did before stands till it is forgotten: a fist that stops
		as it comes in reach has struck) */
		fist->struck = 0;
		fist->path = 0.0f;
	}
	if (back)
	{
		fist->fastest = fist->touched = 0.0f;
		return 0;
	}
	if (!fist->struck && speed >= fist->fastest && fist->path >= VR_FIST_PATH)
	{
		fist->fastest = speed;
		memcpy(fist->peak, fist->velocity, sizeof(fist->peak));
	}
	if (fist->struck || fist->wait > 0.0f || !touching || fist->closed < VR_FIST_CLOSED || fist->fastest < least)
	{
		fist->touched = 0.0f;
		return 0;
	}
	fist->touched += seconds;
	if (speed > VR_FIST_SLOWS * fist->fastest && fist->touched < VR_FIST_TOUCHES)
		return 0;
	fist->struck = 1;
	fist->wait = VR_FIST_WAIT;
	fist->fastest = fist->touched = 0.0f;
	return 1;
}

float vr_fist_strength(float speed)
{
	float part = (speed - VR_FIST_SOFT) / (VR_FIST_HARD - VR_FIST_SOFT);

	return part > 0.0f ? part < 1.0f ? part : 1.0f : 0.0f;
}

float vr_fist_shove(float strength)
{
	return 1.0f + (VR_FIST_SHOVES - 1.0f) * strength;
}

float vr_fist_damage(float strength)
{
	return VR_FIST_HURTS + (VR_FIST_HURTS_HARD - VR_FIST_HURTS) * strength;
}

float vr_fist_on_player(float blows)
{
	return blows < VR_FIST_ON_PLAYER ? blows : VR_FIST_ON_PLAYER;
}

void vr_fist_throw(float const punch[3], float strength, float weight, float thrown[3])
{
	float length = sqrtf(punch[0] * punch[0] + punch[1] * punch[1] + punch[2] * punch[2]), up, speed;

	thrown[0] = thrown[1] = thrown[2] = 0.0f;
	if (!(length > 0.0f) || !(weight > 0.0f))
		return;
	/* (down into the ground throws no one: along it) */
	up = punch[2] / length;
	up = (up > 0.0f ? up : 0.0f) + VR_FIST_LIFTS + (VR_FIST_LIFTS_HARD - VR_FIST_LIFTS) * strength;
	thrown[0] = punch[0] / length;
	thrown[1] = punch[1] / length;
	thrown[2] = up;
	length = sqrtf(thrown[0] * thrown[0] + thrown[1] * thrown[1] + up * up);
	/* (a heavy body more than in proportion less) */
	speed = (VR_FIST_THROWS + (VR_FIST_THROWS_HARD - VR_FIST_THROWS) * strength) * weight * weight / length;
	thrown[0] *= speed;
	thrown[1] *= speed;
	thrown[2] *= speed;
}
