/*
VR_WINDOW.C

The window's picture of the headset's view (display.vr): what both eyes see
together (vr.window_view), and that held steady (vr.window_steady).

Each eye sees further on its own side than the other does. The window's picture
is one eye's, and past that one's edge the other's, each pixel of it found where
the first eye would have seen it: the eyes are 6 cm apart, and a hand at half a
metre is 7 degrees further aside to one than to the other. Two pictures only
laid side by side would show it twice, or cut. That needs how far each pixel is,
which the other eye's depth tells (vr_window_gl.c looks for it). The eye the
picture is from is the one on the side of the weapon, which is then never one
of the things moved.

A head is never still: its tremor and its quick looks about are nothing to
whoever wears it, and make a film of what they see hard to watch. An eye's
picture is wider than what a film shows, and the rest is room to move in: the
window's camera follows the head's turn late and smoothly, its horizon level,
and shows the part of the eye's picture that lies there. It never leaves that
picture: when the head has gone too far ahead, the camera is brought as near as
it must be. Only its turn is steadied; the picture is the eye's own, drawn
once.

The headset's own view is not touched.
*/

#ifndef HALO_GLES

#include "vr_window.h"
#include "vr_math.h"

#include <math.h>
#include <string.h>

/* the camera shows this much of the widest view that fits about the eye's
middle: the rest is its room */
#define VR_WINDOW_SHARE 0.75f
/* each of the two steps by which it follows takes this long (seconds) */
#define VR_WINDOW_LAG 0.14f
/* a turn of more than this from one frame to the next (radians) is a view reset
*/
#define VR_WINDOW_CUT 0.6f
/* its horizon is level while it looks up or down less than the first (sines),
and the head's own from the second on */
#define VR_WINDOW_LEVEL 0.75f
#define VR_WINDOW_STEEP 0.95f
/* the furthest aside the picture goes (a tangent: 72 degrees) */
#define VR_WINDOW_WIDEST 3.0f
/* halvings, to find how near the head it must be */
#define VR_WINDOW_HALVINGS 8

/* the turn that looks the same way, its horizon level */
static void vr_window_level(const float turn[4], float out[4])
{
	static const float ahead[3] = { 0.0f, 0.0f, 1.0f };
	float x[3], y[3], z[3], level[4], length, share;

	vr_rotate(turn, ahead, z);
	share = (VR_WINDOW_STEEP - (float)fabs(z[1])) / (VR_WINDOW_STEEP - VR_WINDOW_LEVEL);
	share = share < 0.0f ? 0.0f : share > 1.0f ? 1.0f : share;
	length = sqrtf(z[0] * z[0] + z[2] * z[2]);
	if (!(share > 0.0f) || !(length > 0.0f))
	{
		memcpy(out, turn, sizeof(level));
		return;
	}
	/* (up crossed with it, and it with that) */
	x[0] = z[2] / length;
	x[1] = 0.0f;
	x[2] = -z[0] / length;
	y[0] = z[1] * x[2] - z[2] * x[1];
	y[1] = z[2] * x[0] - z[0] * x[2];
	y[2] = z[0] * x[1] - z[1] * x[0];
	vr_quaternion_from_axes(x, y, z, level);
	vr_quaternion_toward(turn, level, share, out);
}

/* the rays of a camera turned `turn` from the eye; whether its four corners lie
within the eye's picture */
static int vr_window_rays(const float eye[4], const float turn[4], const float half[2], const float tangents[4],
	float rays[3][3])
{
	const float back[4] = { -eye[0], -eye[1], -eye[2], eye[3] };
	const float axes[3][3] = { { 0.0f, 0.0f, -1.0f }, { half[0], 0.0f, 0.0f }, { 0.0f, half[1], 0.0f } };
	float way[4];
	int index, axis;

	vr_quaternion_multiply(back, turn, way);
	for (index = 0; index < 3; index++)
		vr_rotate(way, axes[index], rays[index]);
	for (index = 0; index < 4; index++)
	{
		float ray[3];

		for (axis = 0; axis < 3; axis++)
			ray[axis] = rays[0][axis] + (index & 1 ? 1.0f : -1.0f) * rays[1][axis] +
				(index & 2 ? 1.0f : -1.0f) * rays[2][axis];
		if (!(ray[2] < 0.0f) || ray[0] < tangents[0] * -ray[2] || ray[0] > tangents[1] * -ray[2] ||
			ray[1] < tangents[2] * -ray[2] || ray[1] > tangents[3] * -ray[2])
		{
			return 0;
		}
	}
	return 1;
}

void vr_window_step(struct vr_window *window, const float eye[4], const float tangents[4], float aspect,
	float seconds, float rays[3][3])
{
	float wide = -tangents[0] < tangents[1] ? -tangents[0] : tangents[1];
	float high = -tangents[2] < tangents[3] ? -tangents[2] : tangents[3];
	float half[2], turn[4], share;
	int count;

	half[0] = VR_WINDOW_SHARE * (wide < high * aspect ? wide : high * aspect);
	half[1] = half[0] / aspect;
	if (!window->valid || vr_quaternion_angle(window->last, eye) > VR_WINDOW_CUT)
	{
		memcpy(window->first, eye, sizeof(window->first));
		memcpy(window->steady, eye, sizeof(window->steady));
		window->valid = 1;
	}
	memcpy(window->last, eye, sizeof(window->last));
	share = seconds > 0.0f ? 1.0f - (float)exp(-seconds / VR_WINDOW_LAG) : 0.0f;
	vr_quaternion_toward(window->first, eye, share, window->first);
	vr_quaternion_toward(window->steady, window->first, share, window->steady);
	vr_window_level(window->steady, turn);
	if (!vr_window_rays(eye, turn, half, tangents, rays))
	{
		float out = 0.0f, in = 1.0f;

		/* (as the eye itself is turned, it always fits) */
		for (count = 0; count < VR_WINDOW_HALVINGS; count++)
		{
			float middle = (out + in) * 0.5f, near_eye[4];

			vr_quaternion_toward(turn, eye, middle, near_eye);
			if (vr_window_rays(eye, near_eye, half, tangents, rays))
				in = middle;
			else
				out = middle;
		}
		vr_quaternion_toward(turn, eye, in, turn);
		vr_window_rays(eye, turn, half, tangents, rays);
		/* (it follows from where it was brought, or it would fall back as
		the head comes to rest) */
		vr_quaternion_toward(window->first, eye, in, window->first);
		vr_quaternion_toward(window->steady, eye, in, window->steady);
	}
}

void vr_window_crop(const float tangents[4], float aspect, float rays[3][3])
{
	float wide = (tangents[1] - tangents[0]) * 0.5f, high = (tangents[3] - tangents[2]) * 0.5f;

	memset(rays, 0, sizeof(float[3][3]));
	rays[0][0] = (tangents[0] + tangents[1]) * 0.5f;
	rays[0][1] = (tangents[2] + tangents[3]) * 0.5f;
	rays[0][2] = -1.0f;
	rays[1][0] = wide < high * aspect ? wide : high * aspect;
	rays[2][1] = rays[1][0] / aspect;
}

/* from the axes of a pose into those of another */
static void vr_window_turn(const struct vr_pose *from, const struct vr_pose *to, float turn[4])
{
	const float back[4] = { -to->orientation[0], -to->orientation[1], -to->orientation[2], to->orientation[3] };

	vr_quaternion_multiply(back, from->orientation, turn);
}

void vr_window_field(const struct vr_window_eye *own, const struct vr_window_eye *other, float tangents[4])
{
	float turn[4];
	int side;

	memcpy(tangents, own->tangents, sizeof(float[4]));
	vr_window_turn(&other->pose, &own->pose, turn);
	for (side = 0; side < 2; side++)
	{
		float edge[3], seen[3], reach;

		edge[0] = other->tangents[side];
		edge[1] = 0.0f;
		edge[2] = -1.0f;
		vr_rotate(turn, edge, seen);
		/* (canted screens: an edge may be abeam of this eye) */
		reach = side ? VR_WINDOW_WIDEST : -VR_WINDOW_WIDEST;
		if ((float)fabs(seen[0]) < VR_WINDOW_WIDEST * -seen[2])
			reach = seen[0] / -seen[2];
		if (side ? reach > tangents[1] : reach < tangents[0])
			tangents[side] = reach;
	}
}

void vr_window_across(const struct vr_window_eye *own, const struct vr_window_eye *other, float rows[3][4])
{
	const float *q = other->pose.orientation;
	const float back[4] = { -q[0], -q[1], -q[2], q[3] };
	float turn[4], apart[3], moved[3];
	int axis, row;

	vr_window_turn(&own->pose, &other->pose, turn);
	for (axis = 0; axis < 3; axis++)
	{
		float unit[3] = { 0.0f, 0.0f, 0.0f }, column[3];

		unit[axis] = 1.0f;
		vr_rotate(turn, unit, column);
		for (row = 0; row < 3; row++)
			rows[row][axis] = column[row];
		apart[axis] = own->pose.position[axis] - other->pose.position[axis];
	}
	vr_rotate(back, apart, moved);
	for (row = 0; row < 3; row++)
		rows[row][3] = moved[row];
}

int vr_window_before(const struct vr_pose *place, const struct vr_pose *pose, float rays[3][3], float from[3],
	float turned[3][3])
{
	const float *q = place->orientation;
	const float back[4] = { -q[0], -q[1], -q[2], q[3] };
	float turn[4], apart[3];
	int axis;

	for (axis = 0; axis < 3; axis++)
		apart[axis] = pose->position[axis] - place->position[axis];
	vr_rotate(back, apart, from);
	vr_window_turn(pose, place, turn);
	for (axis = 0; axis < 3; axis++)
		vr_rotate(turn, rays[axis], turned[axis]);
	return from[2] > 0.0f;
}

#endif
