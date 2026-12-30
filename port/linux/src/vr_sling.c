/*
VR_SLING.C

A claw in the ground ahead: the rope used to draw the body down to it, brake,
and stand it there, which is what one wants of a ledge and the end of any
speed. A player who pushes the stick on wants to go by. So the body is drawn
along the ground, its feet just off it, then up and past the claw, as fast as
it came; and one that still flies from the last hook is made faster by the
next, never slower.
*/

#include "vr_sling.h"

#ifndef HALO_GLES

#include <math.h>
#include <string.h>

/* the claw no nearer than this along the ground, and the body comes no steeper
than so (the sine of 33 degrees): from over that it is a place to land on */
#define VR_SLING_LEAST (3.0f * VR_ROPE_METRE)
#define VR_SLING_STEEP 0.545f
/* low over the ground, it makes for its height within this */
#define VR_SLING_LOOK (8.0f * VR_ROPE_METRE)
/* the last of the way bends up into the way out, which rises by so much of it
(12 degrees), and the claw lets go so near */
#define VR_SLING_BEND (8.0f * VR_ROPE_METRE)
#define VR_SLING_RISE 0.21f
#define VR_SLING_PASSED (0.5f * VR_ROPE_METRE)
/* the launcher's pull (vr_rope.c's 47 metres a second a second); over
VR_ROPE_REEL it adds this much; and the most it changes a velocity by, to
turn it too */
#define VR_SLING_DRAW 0.017f
#define VR_SLING_GAIN (15.0f * VR_ROPE_SPEED / 30.0f)
#define VR_SLING_TURN (60.0f * VR_ROPE_SPEED / 30.0f)
/* the ground's hold on feet that land at speed: this (metres a second a
second) for so many ticks, and all of it so many later */
#define VR_SLING_GLIDE (5.0f * VR_ROPE_SPEED / 30.0f)
#define VR_SLING_GLIDE_TICKS 7
#define VR_SLING_GRIP_TICKS 7
/* a leap goes up no faster than this many of the game's jumps, a body that
rises already included */
#define VR_SLING_LEAP 1.25f

static float vr_sling_dot(float const a[3], float const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* `v` made a unit long; 0: it has no way */
static int vr_sling_unit(float v[3])
{
	float length = sqrtf(vr_sling_dot(v, v));
	int axis;

	if (!(length > 1e-5f))
		return 0;
	for (axis = 0; axis < 3; axis++)
		v[axis] /= length;
	return 1;
}

/* the way along the ground from `place` to the claw */
static int vr_sling_along(struct vr_sling const *sling, float const place[3], float along[3])
{
	float over = 0.0f;
	int axis;

	for (axis = 0; axis < 3; axis++)
	{
		along[axis] = sling->anchor[axis] - place[axis];
		over += along[axis] * sling->normal[axis];
	}
	for (axis = 0; axis < 3; axis++)
		along[axis] -= over * sling->normal[axis];
	return vr_sling_unit(along);
}

int vr_sling_begin(struct vr_sling *sling, float const anchor[3], float const normal[3], float const place[3])
{
	float to[3], over, away;
	int axis;

	memset(sling, 0, sizeof(*sling));
	for (axis = 0; axis < 3; axis++)
	{
		sling->anchor[axis] = anchor[axis];
		sling->normal[axis] = normal[axis];
		to[axis] = place[axis] - anchor[axis];
	}
	over = vr_sling_dot(to, normal);
	away = sqrtf(vr_sling_dot(to, to));
	/* (nor from under that ground, a slope's foot or a ledge's) */
	sling->on = over > 0.0f && over < VR_SLING_STEEP * away && vr_sling_along(sling, place, sling->along) &&
		vr_sling_left(sling, place) > VR_SLING_LEAST;
	return sling->on;
}

float vr_sling_left(struct vr_sling const *sling, float const place[3])
{
	float to[3];
	int axis;

	for (axis = 0; axis < 3; axis++)
		to[axis] = sling->anchor[axis] - place[axis];
	return vr_sling_dot(to, sling->along);
}

int vr_sling_passed(struct vr_sling const *sling, float const place[3])
{
	return vr_sling_left(sling, place) < VR_SLING_PASSED;
}

void vr_sling_exit(struct vr_sling const *sling, float way[3])
{
	memcpy(way, sling->along, sizeof(sling->along));
	way[2] += VR_SLING_RISE;
	vr_sling_unit(way);
}

float vr_sling_draw(struct vr_sling *sling, float const anchor[3], float const place[3], float most, float velocity[3])
{
	float left, over, ahead, near, wanted, change, way[3], out[3], along[3], turn[3], to[3];
	int axis;

	memcpy(sling->anchor, anchor, sizeof(sling->anchor));
	left = vr_sling_left(sling, place);
	/* (near the claw the way to it turns with every hand's breadth aside: it
	keeps the last) */
	if (left > VR_SLING_BEND && vr_sling_along(sling, place, along))
		memcpy(sling->along, along, sizeof(along));
	for (axis = 0; axis < 3; axis++)
		to[axis] = place[axis] - anchor[axis];
	over = vr_sling_dot(to, sling->normal);
	/* (from over its height, straight at it) */
	ahead = over < VR_SLING_CLEAR && left > VR_SLING_LOOK ? VR_SLING_LOOK : left;
	for (axis = 0; axis < 3; axis++)
		way[axis] = sling->along[axis] * ahead + sling->normal[axis] * (VR_SLING_CLEAR - over);
	near = vr_sling_unit(way) ? 1.0f - (left - VR_SLING_PASSED) / VR_SLING_BEND : 1.0f;
	near = near < 0.0f ? 0.0f : near > 1.0f ? 1.0f : near;
	near = near * near * (3.0f - 2.0f * near);
	vr_sling_exit(sling, out);
	for (axis = 0; axis < 3; axis++)
		way[axis] += (out[axis] - way[axis]) * near;
	vr_sling_unit(way);

	velocity[2] += VR_ROPE_GRAVITY;
	wanted = vr_sling_speed(vr_sling_dot(velocity, way), most);
	for (axis = 0; axis < 3; axis++)
		turn[axis] = way[axis] * wanted - velocity[axis];
	change = sqrtf(vr_sling_dot(turn, turn));
	for (axis = 0; axis < 3; axis++)
		velocity[axis] += change > VR_SLING_TURN ? turn[axis] * (VR_SLING_TURN / change) : turn[axis];
	return change < VR_SLING_TURN ? change / VR_SLING_TURN : 1.0f;
}

float vr_sling_speed(float speed, float most)
{
	float more = speed + VR_SLING_DRAW;

	if (most < VR_ROPE_REEL)
		most = VR_ROPE_REEL;
	if (more > VR_ROPE_REEL)
		more = speed + VR_SLING_GAIN > VR_ROPE_REEL ? speed + VR_SLING_GAIN : VR_ROPE_REEL;
	return more < most ? more : speed > most ? speed : most;
}

float vr_sling_grip(int ticks, float most)
{
	float part = (float)(ticks - VR_SLING_GLIDE_TICKS) / VR_SLING_GRIP_TICKS;

	if (most < VR_SLING_GLIDE)
		return most;
	part = part < 0.0f ? 0.0f : part > 1.0f ? 1.0f : part;
	return VR_SLING_GLIDE + (most - VR_SLING_GLIDE) * part;
}

void vr_sling_leap(float velocity[3], float jump)
{
	float up = velocity[2] + jump;

	if (up > VR_SLING_LEAP * jump)
		up = VR_SLING_LEAP * jump;
	if (up > velocity[2])
		velocity[2] = up;
}

void vr_sling_push(float velocity[3], float more)
{
	float speed = sqrtf(velocity[0] * velocity[0] + velocity[1] * velocity[1]), next = speed + more;

	if (!(speed > VR_SLING_CARRIED))
		return;
	if (next > VR_ROPE_FASTEST)
		next = speed > VR_ROPE_FASTEST ? speed : VR_ROPE_FASTEST;
	velocity[0] *= next / speed;
	velocity[1] *= next / speed;
}

#endif
