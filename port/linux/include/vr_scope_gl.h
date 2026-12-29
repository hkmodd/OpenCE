/*
VR_SCOPE_GL.H

The sniper rifle's scope lit (port/linux/src/vr_scope_gl.c), for the game's
side of it (port/linux/game/vr_view.c).
*/

#ifndef VR_SCOPE_GL_H
#define VR_SCOPE_GL_H

/* the plate at the scope's back, in its model's "frame gun", in centimetres:
all of it (left and up are more), how far back it is, and how much nearer to
the eye the picture is drawn on it, over the dials painted there */
#define VR_SCOPE_PLATE_BACK (-11.10f)
#define VR_SCOPE_PLATE_BEFORE 0.15f
#define VR_SCOPE_PLATE_LEFT 2.36f
#define VR_SCOPE_PLATE_RIGHT (-9.39f)
#define VR_SCOPE_PLATE_TOP 10.90f
#define VR_SCOPE_PLATE_BOTTOM 6.66f

struct vr_scope_glass
{
	/* the node's frame, in centimetres, to the picture's clip space
	(Direct3D's, column by column) */
	float clip[16];
	float lit;     /* the picture: 0 dark to 1 */
	float open;    /* ... on the plate, 0, or larger than it, 1; */
	float size[2]; /* its size then, and its corners' (vr_scope_picture) */
	float corner;
	float night;   /* the night vision's power, 0 to 1 */
	float lamp;    /* its lamp */
	float hand;    /* a hand is at it, 0 to 1 */
	float magnification;
	float range;   /* to what the barrel points at, metres (none: negative) */
	int rounds, rounds_most; /* in the weapon */
	int target;    /* the barrel is on an enemy */
	unsigned int picture; /* the zoomed world */
};

void vr_scope_gl_draw(const struct vr_scope_glass *glass);

#endif
