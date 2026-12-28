/*
VR_SCOPE_GL.H

The sniper rifle's scope lit (port/linux/src/vr_scope_gl.c), for the game's
side of it (port/linux/game/vr_view.c).
*/

#ifndef VR_SCOPE_GL_H
#define VR_SCOPE_GL_H

/* the plate at the scope's back, in its model's "frame gun", in centimetres:
all of it (left and up are more), how far back it is, how much nearer to the
eye it is drawn on, over the dials painted there, and where the picture ends,
short of the red lamp */
#define VR_SCOPE_PLATE_BACK (-11.10f)
#define VR_SCOPE_PLATE_BEFORE 0.08f
#define VR_SCOPE_PLATE_LEFT 2.36f
#define VR_SCOPE_PLATE_RIGHT (-9.39f)
#define VR_SCOPE_PLATE_TOP 10.90f
#define VR_SCOPE_PLATE_BOTTOM 6.66f
#define VR_SCOPE_PICTURE_RIGHT (-6.05f)

struct vr_scope_glass
{
	/* the node's frame, in centimetres, to the picture's clip space
	(Direct3D's, column by column) */
	float clip[16];
	float lit;     /* the picture: 0 dark to 1 */
	float night;   /* the night vision's power, 0 to 1 */
	float lamp;    /* its lamp */
	unsigned int picture; /* the zoomed world, and the game's marks on it */
	unsigned int marks;
};

void vr_scope_gl_draw(const struct vr_scope_glass *glass);

#endif
