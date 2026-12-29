/*
VR_HATCH_GL.H

The glass and the instruments round a tank's driver shut in, drawn
(port/linux/src/vr_hatch_gl.c), for the game's side of them
(port/linux/game/vr_view.c).
*/

#ifndef VR_HATCH_GL_H
#define VR_HATCH_GL_H

struct vr_hatch_view
{
	/* the shell's frame (vr_hatch.h) to the picture's clip space
	(Direct3D's, column by column); the picture's eye in it, and the world's
	north, west and up */
	float clip[16];
	float eye[4];
	float world[3][4];
	float lit;        /* the glass: 0 to 1 */
	float hull, gun;  /* where the tank's nose and its gun point: radians to the left of north */
	float look;       /* where the player looks, as those */
	float speed;      /* of its most */
	float kilometres; /* ... and an hour */
	float loaded;     /* the next shell: 0 to 1 */
	float ready;      /* it has just been: 1 to 0 */
	float range;      /* metres to where the gun's shell lands (negative: nowhere) */
};

/* the shell (vr_hatch.h's vertices); 0 without the means to draw it */
int vr_hatch_gl_store(const void *vertices, int vertex_bytes, int stride, const unsigned short *indices,
	int index_count);
void vr_hatch_gl_draw(const struct vr_hatch_view *view);

#endif
