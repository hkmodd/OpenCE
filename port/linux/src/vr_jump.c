/*
VR_JUMP.C

A real jump, told from its push. The head's speed upward and its height say
how high it would go if the legs pushed no more: over + speed^2 / 2g, the
ballistic top. Standing up, from a crouch or a chair, ends at the standing
height, slowed by the legs; a jump's top is over it.

	flight: the top is well over standing. A jump, from anywhere;
	dip:    the knees given quickly and pushed as quickly, up to about
	        standing: the small jump, of who has a ceiling, a cable or tired
	        legs. The feet need not leave the floor.

After a jump the landing gives the knees too: the dip counts again once the
head has been calm, the flight after a second.
*/

#include "vr_jump.h"

#ifndef HALO_GLES

#include "vr_math.h"

#include <math.h>
#include <string.h>

/* twice the Earth's gravity (metres a second a second) */
#define VR_JUMP_GRAVITY2 19.6f
/* the head's speed is taken over this long (seconds): the tracking's noise
is a millimetre, and a push lasts a quarter of a second */
#define VR_JUMP_WINDOW 0.04f
/* slower than this upward (metres a second) is no jump */
#define VR_JUMP_SPEED 0.8f
/* the top over the standing height (metres) of a flight, and of a dip */
#define VR_JUMP_FLIGHT 0.12f
#define VR_JUMP_FLIGHT_RUNNING 0.14f
#define VR_JUMP_DIP (-0.02f)
/* the dip: so deep at least and at most (metres), from where the player rests
(as near it as VR_JUMP_STANDING) and back in this long (seconds); a player
rests so far under their standing height at most: lower is a crouch */
#define VR_JUMP_DIP_LEAST 0.08f
#define VR_JUMP_DIP_MOST 0.30f
#define VR_JUMP_DIP_SECONDS 0.7f
#define VR_JUMP_STANDING 0.03f
#define VR_JUMP_SLOUCH 0.10f
/* no head is as fast (metres a second): the tracking jumped */
#define VR_JUMP_TRACKING 4.0f
/* a head slower than this, for so long, is calm */
#define VR_JUMP_CALM 0.25f
#define VR_JUMP_CALM_SECONDS 0.35f
/* the next flight at the soonest, and the first jump after the head is first
followed (a recentre, a seat left, the headset put on) */
#define VR_JUMP_AGAIN 1.0f
#define VR_JUMP_FOLLOWED 0.5f
/* the neck's joint from the eyes (metres): under them, and behind */
#define VR_JUMP_NECK_UNDER 0.10f
#define VR_JUMP_NECK_BEHIND 0.08f

float vr_jump_height(float const position[3], float const orientation[4])
{
	static float const neck[3] = { 0.0f, -VR_JUMP_NECK_UNDER, VR_JUMP_NECK_BEHIND };
	float turned[3];

	vr_rotate(orientation, neck, turned);
	return position[1] + turned[1] + VR_JUMP_NECK_UNDER;
}

int vr_jump_update(struct vr_jump *jump, float over, int running, float seconds)
{
	float speed, top, length = 0.0f;
	int index, frames, flight, dip;

	if (!(seconds > 0.0f))
		return 0;
	if (jump->count && fabsf(over - jump->heights[jump->newest]) > VR_JUMP_TRACKING * seconds)
		memset(jump, 0, sizeof(*jump));
	jump->newest = (jump->newest + 1) % VR_JUMP_FRAMES;
	jump->heights[jump->newest] = over;
	jump->lengths[jump->newest] = seconds;
	if (jump->count < VR_JUMP_FRAMES)
		jump->count++;
	jump->followed_seconds += seconds;
	jump->since_seconds += seconds;

	index = jump->newest;
	for (frames = 1; frames < jump->count && length < VR_JUMP_WINDOW; frames++)
	{
		length += jump->lengths[index];
		index = (index + VR_JUMP_FRAMES - 1) % VR_JUMP_FRAMES;
	}
	if (!(length > 0.0f))
		return 0;
	speed = (over - jump->heights[index]) / length;
	jump->calm_seconds = fabsf(speed) < VR_JUMP_CALM ? jump->calm_seconds + seconds : 0.0f;
	if (jump->calm_seconds > VR_JUMP_CALM_SECONDS)
	{
		jump->jumped = 0;
		jump->rest = over < 0.0f && over > -VR_JUMP_SLOUCH ? over : 0.0f;
	}

	jump->lowered_seconds += seconds;
	if (over < jump->lowest)
		jump->lowest = over;
	top = speed > VR_JUMP_SPEED ? over + speed * speed / VR_JUMP_GRAVITY2 : -1.0f;
	flight = top > (running ? VR_JUMP_FLIGHT_RUNNING : VR_JUMP_FLIGHT) && (!jump->jumped || jump->since_seconds > VR_JUMP_AGAIN);
	dip = !running && top > jump->rest + VR_JUMP_DIP && !jump->jumped && jump->lowered_seconds < VR_JUMP_DIP_SECONDS &&
		jump->lowest < jump->rest - VR_JUMP_DIP_LEAST && jump->lowest > jump->rest - VR_JUMP_DIP_MOST;
	/* (on the way up through it a small jump is still being pushed) */
	if (over > jump->rest - VR_JUMP_STANDING && speed < VR_JUMP_CALM)
	{
		jump->lowest = over;
		jump->lowered_seconds = 0.0f;
	}
	if (jump->followed_seconds < VR_JUMP_FOLLOWED || !(flight || dip))
		return 0;
	jump->jumped = 1;
	jump->since_seconds = jump->calm_seconds = 0.0f;
	return 1;
}

#endif
