/*
VR_VISOR.H

The HUD's fixed pieces on a helmet's visor about the head
(port/linux/src/vr_visor.c, vr.hud "helmet").
*/

#ifndef VR_VISOR_H
#define VR_VISOR_H

/* the game's screen, in its units, and its pieces: three columns of two rows
(the shield, the ammunition and the motion sensor each in a corner's) */
#define VR_VISOR_SCREEN_WIDTH 640.0f
#define VR_VISOR_SCREEN_HEIGHT 480.0f
#define VR_VISOR_COLUMNS 3
#define VR_VISOR_PIECES 6

/* a piece: the corner of it that faces the screen's (or the middle of its
edge), in the screen's units from the top left, which way that is seen from
the eyes, and what is right and up on it, which faces them (x right, y up,
-z ahead) */
struct vr_visor_piece
{
	float corner[2];
	float ahead[3];
	float right[3];
	float up[3];
};

struct vr_visor
{
	struct vr_visor_piece pieces[VR_VISOR_PIECES];
	/* the screen's units in a slope of 1 on a piece */
	float units;
	/* where the middle column ends, and what the image spans to each side
	and up and down, as slopes from straight ahead */
	float middle;
	float across;
	float along;
};

/* the visor with its pieces' outer edges `spread` degrees to each side, the
HUD `size` times as large as the game's */
void vr_visor_shape(struct vr_visor *visor, float spread, float size);

#endif
