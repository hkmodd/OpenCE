/*
VR_STOCK.C

A long weapon held in both hands and brought to the shoulder settles against
it (display.vr, vr.stock). It lies from hand to hand (vr_held_aim), so what
either hand trembles turns it, over the 26 cm that a player's are apart: a
quarter of a degree, a foe's head at 60 m. A real one has a third point, its
stock, twice as far from the fore-end as the handle is.

No controller is at the shoulder: it is estimated, under the head and beside
it, on the side of the hand on the handle, across from where the weapon
points (not from where the head looks: a glance aside would turn the
weapon). An estimate is some centimetres wrong and must not aim. So it is not
where the weapon points that comes from it, only how that changes from one
frame to the next: half by the hands, half by the line from the shoulder to
the fore-end, which the tremor of the hand on the handle is not in. What the
two disagree by goes back to the hands, slowly while the weapon is still and
at once as it turns: by the square of its speed, so that a turn meant is not
late. The speed is that of the smoothed motion: a tremor goes to and fro, and
is none.

Never more than VR_STOCK_MOST off the hands, and with none of it away from
the shoulder: there the weapon is the hands', as without this.
*/

#ifndef HALO_GLES

#include "vr_stock.h"
#include "halo_vr.h"

#include <math.h>
#include <string.h>

/* the neck from the eyes (metres: behind and below them, as the head turns);
the shoulder from it, to its side and down; and the stock's end behind the
hand on the handle. The player measured has his hand there: 5 to 12 cm to the
side of the neck, 11 to 23 under it and 15 ahead of it as he aims */
#define VR_STOCK_NECK_BACK 0.08f
#define VR_STOCK_NECK_DOWN 0.10f
#define VR_STOCK_SIDE 0.13f
#define VR_STOCK_DOWN 0.10f
#define VR_STOCK_BEHIND 0.16f
/* the stock's end this near the shoulder is at it, and this far has left it:
between, some of it; and it comes and goes no faster than this (seconds) */
#define VR_STOCK_NEAR 0.16f
#define VR_STOCK_FAR 0.28f
#define VR_STOCK_EASE 0.15f
/* back to the hands: at rest (hertz), and the more by the square of its speed
(radians a second), the speed smoothed at (hertz) */
#define VR_STOCK_REST 1.0f
#define VR_STOCK_TURNS 120.0f
#define VR_STOCK_SPEED 3.0f
/* the shoulder's part in how the way changes */
#define VR_STOCK_LINE 0.5f
/* no further off the hands (radians: 2 degrees) */
#define VR_STOCK_MOST 0.0349f
/* hands nearer to each other tell no way */
#define VR_STOCK_APART 0.08f

static float vr_stock_unit(float vector[3])
{
	float length = sqrtf(vector[0] * vector[0] + vector[1] * vector[1] + vector[2] * vector[2]);
	int axis;

	for (axis = 0; length > 1e-6f && axis < 3; axis++)
		vector[axis] /= length;
	return length;
}

/* a low pass's share of the way to the new value */
static float vr_stock_share(float cutoff, float seconds)
{
	return seconds / (seconds + 1.0f / (6.2831853f * cutoff));
}

/* the shoulder, across from the weapon's way */
static void vr_stock_shoulder(struct vr_frame const *frame, int left_handed, float const way[3], float shoulder[3])
{
	static float const neck[3] = { 0.0f, -VR_STOCK_NECK_DOWN, VR_STOCK_NECK_BACK };
	float level = sqrtf(way[0] * way[0] + way[2] * way[2]);
	float side = left_handed ? -VR_STOCK_SIDE : VR_STOCK_SIDE;
	int axis;

	vr_rotate(frame->head.orientation, neck, shoulder);
	for (axis = 0; axis < 3; axis++)
		shoulder[axis] += frame->head.position[axis];
	shoulder[1] -= VR_STOCK_DOWN;
	if (level > 0.1f)
	{
		shoulder[0] -= way[2] / level * side;
		shoulder[2] += way[0] / level * side;
	}
}

int vr_stock_update(struct vr_stock *stock, struct vr_frame const *frame, int left_handed, int both, float off[3])
{
	struct vr_hand const *main_hand = &frame->hand[left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT];
	struct vr_hand const *off_hand = &frame->hand[left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT];
	float seconds = frame->display_period > 0.0f ? frame->display_period : 1.0f / 90.0f;
	float hands[3], line[3], shoulder[3], apart, away = 0.0f, near_, back, speed = 0.0f, error = 0.0f;
	int axis, settled;

	memcpy(off, off_hand->grip.position, sizeof(float) * 3);
	for (axis = 0; axis < 3; axis++)
		hands[axis] = off_hand->grip.position[axis] - main_hand->grip.position[axis];
	apart = vr_stock_unit(hands);
	if (!both || !main_hand->tracked || !off_hand->tracked || !(apart > VR_STOCK_APART) || !vr_finite(hands, 3) ||
		!vr_finite(frame->head.position, 3) || !vr_finite(frame->head.orientation, 4))
	{
		settled = stock->settled;
		memset(stock, 0, sizeof(*stock));
		return settled;
	}
	if (!stock->valid || stock->frame + 1 != frame->index)
	{
		settled = stock->settled;
		memset(stock, 0, sizeof(*stock));
		stock->settled = settled;
		memcpy(stock->way, hands, sizeof(hands));
		memcpy(stock->hands, hands, sizeof(hands));
	}
	vr_stock_shoulder(frame, left_handed, stock->way, shoulder);
	for (axis = 0; axis < 3; axis++)
	{
		float behind = main_hand->grip.position[axis] - hands[axis] * VR_STOCK_BEHIND - shoulder[axis];

		away += behind * behind;
		line[axis] = off_hand->grip.position[axis] - shoulder[axis];
	}
	vr_stock_unit(line);
	if (!stock->valid)
		memcpy(stock->line, line, sizeof(line));
	near_ = (VR_STOCK_FAR - sqrtf(away)) / (VR_STOCK_FAR - VR_STOCK_NEAR);
	near_ = near_ < 0.0f ? 0.0f : near_ > 1.0f ? 1.0f : near_;
	near_ = near_ * near_ * (3.0f - 2.0f * near_) - stock->share;
	stock->share += near_ > seconds / VR_STOCK_EASE ? seconds / VR_STOCK_EASE :
		near_ < -seconds / VR_STOCK_EASE ? -seconds / VR_STOCK_EASE : near_;
	for (axis = 0; axis < 3; axis++)
	{
		stock->turning[axis] += ((hands[axis] - stock->hands[axis]) / seconds - stock->turning[axis]) *
			vr_stock_share(VR_STOCK_SPEED, seconds);
		speed += stock->turning[axis] * stock->turning[axis];
	}
	back = 1.0f - (1.0f - vr_stock_share(VR_STOCK_REST + VR_STOCK_TURNS * speed, seconds)) * stock->share;
	for (axis = 0; axis < 3; axis++)
	{
		float way = stock->way[axis] + VR_STOCK_LINE * (line[axis] - stock->line[axis]);

		stock->way[axis] = (way - hands[axis]) * (1.0f - back);
		error += stock->way[axis] * stock->way[axis];
	}
	/* (nearing the most, ever less of it: no edge to feel) */
	error = 1.0f / sqrtf(1.0f + error / (VR_STOCK_MOST * VR_STOCK_MOST));
	for (axis = 0; axis < 3; axis++)
		stock->way[axis] = hands[axis] + stock->way[axis] * error;
	vr_stock_unit(stock->way);
	memcpy(stock->hands, hands, sizeof(hands));
	memcpy(stock->line, line, sizeof(line));
	stock->frame = frame->index;
	stock->valid = 1;
	for (axis = 0; stock->share > 0.0f && axis < 3; axis++)
		off[axis] = main_hand->grip.position[axis] + stock->way[axis] * apart;
	settled = stock->settled ? stock->share > 0.1f : stock->share > 0.9f;
	if (settled == stock->settled)
		return 0;
	stock->settled = settled;
	return 1;
}

#endif
