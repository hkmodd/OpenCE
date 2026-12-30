/*
VR_LOADING.C

The loading of a level, in the headset (display.vr, vr.loading).

The game shows a band of light that goes from left to right over a flat
picture. Here a ring hangs in space before the player, its frame drawn in thin
lines, and is built from its foot round, sunwise, as the level is read: how far
it has come is the band's own number. When it is whole the level is there, and
shows through as the ring goes.

It is far away on purpose. A load leaves the picture alone for a third of a
second at a time; what is near would swim with the head for as long, and what is
far does not. Nothing in it moves by itself but the light that builds it.
*/

#ifndef HALO_GLES

#include "vr_loading.h"

#include <math.h>
#include <string.h>

/* its middle is so far over the eyes' height, and it is turned so about its
upright and then leant so toward the player (radians): the near side's outer
face and the far side's inner one are both seen */
#define VR_LOADING_HIGH 3.0f
#define VR_LOADING_TURNED 0.62f
#define VR_LOADING_LEANT 0.30f
/* what is built follows what is read within this (seconds), and it goes in so
long */
#define VR_LOADING_LAG 0.12f
#define VR_LOADING_LEAVES 0.8f
/* (a level's first frames are long ones: no more of its going than this in one,
or it would be gone between two of them) */
#define VR_LOADING_LEAVES_MOST 0.034f

static void vr_loading_place(struct vr_loading *loading, const struct vr_pose *head)
{
	static const float ahead[3] = { 0.0f, 0.0f, -1.0f };
	float way[3], yaw, turn[4] = { 0.0f, 0.0f, 0.0f, 1.0f }, lean[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

	vr_rotate(head->orientation, ahead, way);
	yaw = (float)atan2(-way[0], -way[2]);
	loading->ring.position[0] = head->position[0] - sinf(yaw) * VR_LOADING_FAR;
	loading->ring.position[1] = head->position[1] + VR_LOADING_HIGH;
	loading->ring.position[2] = head->position[2] - cosf(yaw) * VR_LOADING_FAR;
	turn[1] = sinf((yaw + VR_LOADING_TURNED) * 0.5f);
	turn[3] = cosf((yaw + VR_LOADING_TURNED) * 0.5f);
	lean[0] = sinf(VR_LOADING_LEANT * 0.5f);
	lean[3] = cosf(VR_LOADING_LEANT * 0.5f);
	vr_quaternion_multiply(turn, lean, loading->ring.orientation);
}

void vr_loading_step(struct vr_loading *loading, const struct vr_pose *head, float done, float seconds)
{
	/* (one that was leaving is another load's now) */
	if (!loading->on || loading->leaving)
	{
		memset(loading, 0, sizeof(*loading));
		loading->on = 1;
		vr_loading_place(loading, head);
	}
	if (done >= 1.0f)
		loading->built = 1.0f;
	else if (done > loading->built && seconds > 0.0f)
		loading->built += (done - loading->built) * (1.0f - (float)exp(-seconds / VR_LOADING_LAG));
}

float vr_loading_leave(struct vr_loading *loading, float seconds)
{
	float left;

	if (!loading->on)
		return 0.0f;
	/* (from the first frame of the game, however long that was in coming) */
	if (loading->leaving && seconds > 0.0f)
		loading->left_for += seconds < VR_LOADING_LEAVES_MOST ? seconds : VR_LOADING_LEAVES_MOST;
	loading->leaving = 1;
	left = 1.0f - loading->left_for / VR_LOADING_LEAVES;
	if (!(left > 0.0f))
	{
		loading->on = loading->leaving = 0;
		return 0.0f;
	}
	return left * left * (3.0f - 2.0f * left);
}

void vr_loading_rays(const struct vr_loading *loading, const struct vr_pose *eye, const float tangents[4],
	float place[3], float rays[3][3])
{
	const float *turn = loading->ring.orientation;
	const float back[4] = { -turn[0], -turn[1], -turn[2], turn[3] };
	const float corners[3][3] = { { tangents[0], tangents[3], -1.0f }, { tangents[1] - tangents[0], 0.0f, 0.0f },
		{ 0.0f, tangents[2] - tangents[3], 0.0f } };
	float from[3], way[4];
	int axis;

	for (axis = 0; axis < 3; axis++)
		from[axis] = (eye->position[axis] - loading->ring.position[axis]) / VR_LOADING_RADIUS;
	vr_rotate(back, from, place);
	vr_quaternion_multiply(back, eye->orientation, way);
	for (axis = 0; axis < 3; axis++)
		vr_rotate(way, corners[axis], rays[axis]);
}

#endif
