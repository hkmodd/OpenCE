/*
VR_LOADING.H

The loading of a level, in the headset: a ring far off in space that is built
as the level is read (port/linux/src/vr_loading.c, vr.loading).
*/

#ifndef VR_LOADING_H
#define VR_LOADING_H

#include "vr_math.h"

/* metres: how far off the ring's middle is, and its radius. A load draws a few
frames a second at its worst, and between them the headset can turn the last
picture with the head but not move it: from here a hand's breadth of the head's
way is a tenth of a degree */
#define VR_LOADING_FAR 60.0f
#define VR_LOADING_RADIUS 27.0f

struct vr_loading
{
	/* it is up: placed where the head then faced */
	int on;
	/* the level is there, and it goes: how long ago that began (seconds) */
	int leaving;
	float left_for;
	/* the ring's middle, and its turn: its own +z is its axle, +y its top
	(LOCAL space) */
	struct vr_pose ring;
	/* how much of it is built, 0 to 1 */
	float built;
};

/* a frame of the load, `seconds` after the last, with so much of it done (0 to
1), the head at `head` */
void vr_loading_step(struct vr_loading *loading, const struct vr_pose *head, float done, float seconds);
/* a frame of the game after it: how much of the ring is still seen over the
world, 0 when it has gone */
float vr_loading_leave(struct vr_loading *loading, float seconds);
/* what the ring's shader is given: the eye's place in the ring's own axes, in
the ring's radii, and there the rays of the eye's picture, its tangents (left,
right, down, up): the pixel at (x, y), 0 to 1 from the top left, looks along
rays[0] + x rays[1] + y rays[2] */
void vr_loading_rays(const struct vr_loading *loading, const struct vr_pose *eye, const float tangents[4],
	float place[3], float rays[3][3]);

#endif
