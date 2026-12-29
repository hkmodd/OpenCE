/*
VR_TANK_GL.H

The marks a tank's driver aims by (port/linux/src/vr_tank_gl.c), for the
game's side of them (port/linux/game/vr_view.c).
*/

#ifndef VR_TANK_GL_H
#define VR_TANK_GL_H

enum
{
	VR_TANK_MARK_SHELL, /* round where the shell lands: the next one's loading */
	VR_TANK_MARK_ARM,   /* where the gun is going, that has not come there yet */
	VR_TANK_MARK_COAXIAL, /* where the machine gun's bullets land */
	NUMBER_OF_VR_TANK_MARKS
};

struct vr_tank_mark
{
	int kind;
	/* its middle, a degree to the right of it and one up, in the picture's
	clip space (the last two as ways, w 0) */
	float middle[4], right[4], up[4];
	float shown;  /* how much of its light */
	float loaded; /* the shell's: of the next one, 0 to 1 */
	float ready;  /* ... and how newly it is there: 1 at once, then to 0 */
	float spread; /* the machine gun's: how far they stray, degrees */
	int target;   /* the gun is on an enemy */
};

void vr_tank_gl_mark(const struct vr_tank_mark *mark);

#endif
