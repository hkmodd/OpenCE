/*
VR_SCREEN.H

A Ghost's hood as its driver's screen (vr_screen.c): the glass laid inside
the hood, found in the vehicle's own hull.

Metres and radians, from the driver's eyes at rest: x ahead, y to the left,
z up, as the vehicle's root node has them.
*/

#ifndef VR_SCREEN_H
#define VR_SCREEN_H

enum
{
	VR_SCREEN_SECTORS = 64,
	/* from the middle to the glass's edge, and the frame past it */
	VR_SCREEN_RINGS = 10,
	VR_SCREEN_FRAME_RINGS = 2,
	VR_SCREEN_VERTICES = 1 + VR_SCREEN_SECTORS * (VR_SCREEN_RINGS + VR_SCREEN_FRAME_RINGS),
	/* the glass's triangles, and the frame's after them */
	VR_SCREEN_GLASS_INDICES = 3 * VR_SCREEN_SECTORS * (2 * VR_SCREEN_RINGS - 1),
	VR_SCREEN_INDICES = 3 * VR_SCREEN_SECTORS * (2 * (VR_SCREEN_RINGS + VR_SCREEN_FRAME_RINGS) - 1)
};

struct vr_screen_vertex
{
	float place[3];
	float angle[2]; /* from the glass's middle: to the right and up */
	float edge;     /* degrees inside the glass's edge (past it, negative) */
	float from;     /* 0 at the middle, 1 at the edge */
};

struct vr_screen
{
	struct vr_screen_vertex vertices[VR_SCREEN_VERTICES];
	unsigned short indices[VR_SCREEN_INDICES];
};

/* a triangle of the hull, its corners as above; 0 past the last */
typedef int (*vr_screen_triangle)(const void *hull, long index, float corners[3][3]);

/* the glass in the hood before the driver's eyes; 0 when there is no hood to
lay one in */
int vr_screen_fit(vr_screen_triangle triangle, const void *hull, struct vr_screen *screen);

/* the glass opening from its middle (`open` 0 to 1), this much later */
float vr_screen_open(float open, int shown, float seconds);

#endif
