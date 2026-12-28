/*
VR_DROP.C

How a magazine falls. A box, by its middle: gravity, a turn of its own, and
what it meets. It is looked for along the way it goes and straight under it,
as far as the box may reach; the box touches with as much of itself as it
has that way, turned as it is, so a magazine stands higher on its end than
on its side. It bounces a little, the ground's grip slows it and rolls it;
once it no longer leaves the floor it goes over onto its flat side, faster as
it falls over, and lies there.

It is seen on this machine alone, and nothing of the game's meets it.
*/

#ifndef HALO_GLES

#include "vr_drop.h"

#include <math.h>
#include <string.h>

/* metres, seconds */
#define VR_DROP_GRAVITY 9.81f
#define VR_DROP_STEP 0.0167f
#define VR_DROP_LONGEST 0.1f
/* what is left of its speed off a surface, and along it */
#define VR_DROP_BOUNCE 0.25f
#define VR_DROP_GRIP 0.7f
/* slower than this off the floor, it does not leave it */
#define VR_DROP_STAYS 0.6f
#define VR_DROP_FLOOR 0.5f
/* going over: radians a second, and how that grows */
#define VR_DROP_OVER 2.0f
#define VR_DROP_OVER_GROWS 60.0f
#define VR_DROP_OVER_MOST 14.0f
/* still falling, it is out of the world; still bouncing, it lies */
#define VR_DROP_LOST 6.0f
/* a point that goes faster was moved by something else (a turn by a stick,
a teleporter); the fastest of late is no older than this */
#define VR_DROP_HAND_MOST 12.0f
#define VR_DROP_HAND_LATE 0.12f

static float vr_drop_dot(float const a[3], float const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void vr_drop_cross(float const a[3], float const b[3], float out[3])
{
	out[0] = a[1] * b[2] - a[2] * b[1];
	out[1] = a[2] * b[0] - a[0] * b[2];
	out[2] = a[0] * b[1] - a[1] * b[0];
}

static float vr_drop_length(float const a[3])
{
	return (float)sqrt(vr_drop_dot(a, a));
}

/* how far the box reaches from its middle along `way`, a unit */
static float vr_drop_reach(struct vr_drop const *drop, float const way[3])
{
	float reach = 0.0f;
	int axis;

	for (axis = 0; axis < 3; axis++)
		reach += (float)fabs(vr_drop_dot(drop->axes[axis], way)) * drop->shape.half[axis];
	return reach;
}

/* its axes turned by `angle` about `about`, a unit */
static void vr_drop_turn(struct vr_drop *drop, float const about[3], float angle)
{
	float c = (float)cos(angle), s = (float)sin(angle), across[3], along;
	int axis, k;

	for (axis = 0; axis < 3; axis++)
	{
		vr_drop_cross(about, drop->axes[axis], across);
		along = vr_drop_dot(about, drop->axes[axis]) * (1.0f - c);
		for (k = 0; k < 3; k++)
			drop->axes[axis][k] = drop->axes[axis][k] * c + across[k] * s + about[k] * along;
	}
}

/* against a surface through `point`: out of it, and off it. How hard */
static float vr_drop_touch(struct vr_drop *drop, float const point[3], float const normal[3], float metre)
{
	float from[3], reach = vr_drop_reach(drop, normal), apart, into, roll[3];
	int k;

	for (k = 0; k < 3; k++)
		from[k] = drop->middle[k] - point[k];
	apart = vr_drop_dot(from, normal);
	if (apart >= reach)
		return 0.0f;
	for (k = 0; k < 3; k++)
		drop->middle[k] += normal[k] * (reach - apart);
	into = -vr_drop_dot(drop->velocity, normal);
	if (into <= 0.0f)
		return 0.0f;
	for (k = 0; k < 3; k++)
		drop->velocity[k] = (drop->velocity[k] + normal[k] * into) * VR_DROP_GRIP;
	vr_drop_cross(normal, drop->velocity, roll);
	for (k = 0; k < 3; k++)
	{
		drop->spin[k] = 0.5f * (drop->spin[k] + roll[k] / reach);
		if (into > VR_DROP_STAYS * metre)
			drop->velocity[k] += normal[k] * into * VR_DROP_BOUNCE;
	}
	if (into <= VR_DROP_STAYS * metre && normal[2] > VR_DROP_FLOOR)
	{
		drop->turning = 1;
		drop->turned = 0.0f;
		memcpy(drop->ground, point, sizeof(drop->ground));
		memcpy(drop->normal, normal, sizeof(drop->normal));
	}
	return into / metre;
}

/* over onto its flat side, on the floor it touched */
static void vr_drop_over(struct vr_drop *drop, float seconds)
{
	int flat = 0, axis, k;
	float up[3], about[3], from[3], cosine, sine, angle, most, side, rise;

	for (axis = 1; axis < 3; axis++)
	{
		if (drop->shape.half[axis] < drop->shape.half[flat])
			flat = axis;
	}
	cosine = vr_drop_dot(drop->axes[flat], drop->normal);
	side = cosine < 0.0f ? -1.0f : 1.0f;
	for (k = 0; k < 3; k++)
		up[k] = drop->axes[flat][k] * side;
	vr_drop_cross(up, drop->normal, about);
	sine = vr_drop_length(about);
	angle = (float)atan2(sine, cosine * side);
	drop->turned += seconds;
	most = VR_DROP_OVER + VR_DROP_OVER_GROWS * drop->turned;
	most = (most < VR_DROP_OVER_MOST ? most : VR_DROP_OVER_MOST) * seconds;
	if (sine > 1e-4f)
	{
		for (k = 0; k < 3; k++)
			about[k] /= sine;
		vr_drop_turn(drop, about, angle < most ? angle : most);
	}
	if (angle <= most)
		drop->resting = 1;
	for (k = 0; k < 3; k++)
		from[k] = drop->middle[k] - drop->ground[k];
	rise = vr_drop_reach(drop, drop->normal) - vr_drop_dot(from, drop->normal);
	for (k = 0; k < 3; k++)
		drop->middle[k] += drop->normal[k] * rise;
}

void vr_drop_let(struct vr_drop *drop, struct vr_drop_shape const *shape, float const origin[3],
	float const axes[3][3], float const velocity[3], float const spin[3])
{
	int k;

	memset(drop, 0, sizeof(*drop));
	drop->live = 1;
	drop->shape = *shape;
	memcpy(drop->axes, axes, sizeof(drop->axes));
	memcpy(drop->velocity, velocity, sizeof(drop->velocity));
	memcpy(drop->spin, spin, sizeof(drop->spin));
	for (k = 0; k < 3; k++)
	{
		drop->middle[k] = origin[k] + axes[0][k] * shape->middle[0] + axes[1][k] * shape->middle[1] +
			axes[2][k] * shape->middle[2];
	}
}

float vr_drop_move(struct vr_drop *drop, float seconds, float metre, vr_drop_hit_proc hit, void *data)
{
	float struck = 0.0f, longest = vr_drop_length(drop->shape.half);

	if (!drop->live || !(seconds > 0.0f))
		return 0.0f;
	drop->seconds += seconds;
	if (seconds > VR_DROP_LONGEST)
		seconds = VR_DROP_LONGEST;
	while (seconds > 0.0f && !drop->resting)
	{
		float step = seconds < VR_DROP_STEP ? seconds : VR_DROP_STEP, way, from[3], along[2][3], point[3], normal[3];
		int ray, k;

		seconds -= step;
		if (drop->turning)
		{
			vr_drop_over(drop, step);
			continue;
		}
		drop->velocity[2] -= VR_DROP_GRAVITY * metre * step;
		way = vr_drop_length(drop->velocity);
		for (k = 0; k < 3; k++)
		{
			from[k] = drop->middle[k];
			along[0][k] = drop->velocity[k] * step + (way > 0.0f ? drop->velocity[k] / way * longest : 0.0f);
			along[1][k] = k == 2 ? -(way * step + longest) : 0.0f;
			drop->middle[k] += drop->velocity[k] * step;
		}
		way = vr_drop_length(drop->spin);
		if (way > 0.0f)
		{
			float about[3];

			for (k = 0; k < 3; k++)
				about[k] = drop->spin[k] / way;
			vr_drop_turn(drop, about, way * step);
		}
		for (ray = 0; ray < 2 && !drop->turning; ray++)
		{
			if (hit(data, from, along[ray], point, normal))
			{
				float hard = vr_drop_touch(drop, point, normal, metre);

				struck = hard > struck ? hard : struck;
			}
		}
	}
	if (drop->seconds > VR_DROP_LOST && !drop->resting)
		drop->live = 0;
	return struck;
}

void vr_drop_origin(struct vr_drop const *drop, float origin[3])
{
	int k;

	for (k = 0; k < 3; k++)
	{
		origin[k] = drop->middle[k] - drop->axes[0][k] * drop->shape.middle[0] -
			drop->axes[1][k] * drop->shape.middle[1] - drop->axes[2][k] * drop->shape.middle[2];
	}
}

void vr_drop_hand_moves(struct vr_drop_hand *hand, float const point[3], float seconds, float metre)
{
	float velocity[3], speed;
	int k;

	if (!point || !(seconds > 0.0f))
	{
		hand->valid = hand->valid && point;
		return;
	}
	for (k = 0; k < 3; k++)
		velocity[k] = hand->valid ? (point[k] - hand->last[k]) / seconds : 0.0f;
	memcpy(hand->last, point, sizeof(hand->last));
	speed = vr_drop_length(velocity);
	if (!hand->valid || speed > VR_DROP_HAND_MOST * metre)
	{
		if (!hand->valid)
		{
			memset(hand->velocity, 0, sizeof(hand->velocity));
			memset(hand->fastest, 0, sizeof(hand->fastest));
			hand->age = 0.0f;
		}
		hand->valid = 1;
		return;
	}
	/* (the tracking trembles: the mean with the one before) */
	for (k = 0; k < 3; k++)
		hand->velocity[k] = 0.5f * (hand->velocity[k] + velocity[k]);
	hand->age += seconds;
	if (hand->age > VR_DROP_HAND_LATE || vr_drop_length(hand->velocity) >= vr_drop_length(hand->fastest))
	{
		memcpy(hand->fastest, hand->velocity, sizeof(hand->fastest));
		hand->age = 0.0f;
	}
}

#endif
