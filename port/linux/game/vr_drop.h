/*
VR_DROP.H

A small thing that falls, bounces, and comes to lie on its flat side: a
magazine let go (vr_drop.c).
*/

#ifndef __VR_DROP_H
#define __VR_DROP_H

/* a box about it, in its own axes: its middle, and half its size each way */
struct vr_drop_shape
{
	float middle[3];
	float half[3];
};

struct vr_drop
{
	/* there is one; it lies still; it goes over onto its flat side */
	int live, resting, turning;
	struct vr_drop_shape shape;
	/* the box's middle, its axes and how it moves, in the world */
	float middle[3];
	float axes[3][3];
	float velocity[3];
	float spin[3];
	/* where it touched last */
	float ground[3], normal[3];
	/* since it was let go; since it began to go over */
	float seconds, turned;
};

/* what is in the way `along` from `from`: where, and which way it faces */
typedef int (*vr_drop_hit_proc)(void *data, float const from[3], float const along[3], float point[3],
	float normal[3]);

/* let go at `origin`, the place its shape is from */
void vr_drop_let(struct vr_drop *drop, struct vr_drop_shape const *shape, float const origin[3],
	float const axes[3][3], float const velocity[3], float const spin[3]);
/* a frame; `metre` in the world's units. How hard it struck something
(metres a second; 0, nothing) */
float vr_drop_move(struct vr_drop *drop, float seconds, float metre, vr_drop_hit_proc hit, void *data);
/* where its origin is */
void vr_drop_origin(struct vr_drop const *drop, float origin[3]);

/* a point in the hand, as it has moved of late */
struct vr_drop_hand
{
	int valid;
	float last[3];
	float velocity[3];
	/* the fastest of late, and how long ago */
	float fastest[3];
	float age;
};

/* the point this frame, or that it is not there (NULL) */
void vr_drop_hand_moves(struct vr_drop_hand *hand, float const point[3], float seconds, float metre);

#endif
