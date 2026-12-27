/*
VR_VISOR.C

The HUD's fixed pieces (the shield and the health, the ammunition, the
grenades, the motion sensor) where a helmet's visor shows them: each out at
its own edge of the view, not all on one flat picture ahead. The picture the
game draws is cut into three columns of two rows (vr_openxr.c); each piece is
placed by its corner nearest the screen's, facing the eyes, its lines falling
away from the visor's middle as a curved glass's do.

What marks a direction in the world (the nav points, the names, the damage
arrows) is not here: its place on the HUD's panel is that direction.
*/

#include "vr_visor.h"

#include <math.h>

#define VR_VISOR_DEGREES 0.01745329f
/* the pieces' edges in the game's screen: its HUD's safe frame */
#define VR_VISOR_LEFT 48.0f
#define VR_VISOR_RIGHT 592.0f
#define VR_VISOR_TOP 36.0f
#define VR_VISOR_BOTTOM 444.0f
/* how far up and down the edges are, of how far they are to the sides: eyes
look down more easily than up */
#define VR_VISOR_RISE 0.66f
#define VR_VISOR_FALL 0.76f
/* the corners are nearer the middle's height than the middle's own edge, by
this much of it: the view through a lens is round */
#define VR_VISOR_ROUND 0.9f
/* how far a corner's lines fall away outward, in degrees */
#define VR_VISOR_TILT 7.0f
/* a slope of 1 at the game's own size: 37 degrees for the screen's width */
#define VR_VISOR_UNITS 960.0f
/* out at the edges the eye sees less finely */
#define VR_VISOR_LARGER 1.4f
/* what the image spans past the pieces' edges */
#define VR_VISOR_MARGIN 1.25f

static void vr_visor_piece_shape(struct vr_visor_piece *piece, int column, int row, float spread)
{
	float side = (float)(column - 1), upward = row ? -1.0f : 1.0f;
	float yaw = side * spread * VR_VISOR_DEGREES;
	float pitch = upward * spread * (row ? VR_VISOR_FALL : VR_VISOR_RISE) * (column == 1 ? 1.0f : VR_VISOR_ROUND) *
		VR_VISOR_DEGREES;
	float tilt = -side * upward * VR_VISOR_TILT * VR_VISOR_DEGREES;
	float along[2], facing, length;
	int axis;

	piece->corner[0] = column == 0 ? VR_VISOR_LEFT : column == 1 ? VR_VISOR_SCREEN_WIDTH * 0.5f : VR_VISOR_RIGHT;
	piece->corner[1] = row ? VR_VISOR_BOTTOM : VR_VISOR_TOP;
	piece->ahead[0] = (float)(sin(yaw) * cos(pitch));
	piece->ahead[1] = (float)sin(pitch);
	piece->ahead[2] = (float)(-cos(yaw) * cos(pitch));
	/* (right is the way the tilted line goes in the view, laid flat on the
	piece) */
	along[0] = (float)cos(tilt);
	along[1] = (float)sin(tilt);
	facing = along[0] * piece->ahead[0] + along[1] * piece->ahead[1];
	piece->right[0] = along[0] - facing * piece->ahead[0];
	piece->right[1] = along[1] - facing * piece->ahead[1];
	piece->right[2] = -facing * piece->ahead[2];
	length = (float)sqrt(piece->right[0] * piece->right[0] + piece->right[1] * piece->right[1] +
		piece->right[2] * piece->right[2]);
	for (axis = 0; axis < 3; axis++)
		piece->right[axis] /= length;
	piece->up[0] = piece->right[1] * piece->ahead[2] - piece->right[2] * piece->ahead[1];
	piece->up[1] = piece->right[2] * piece->ahead[0] - piece->right[0] * piece->ahead[2];
	piece->up[2] = piece->right[0] * piece->ahead[1] - piece->right[1] * piece->ahead[0];
}

void vr_visor_shape(struct vr_visor *visor, float spread, float size)
{
	float outer, column = VR_VISOR_SCREEN_WIDTH / VR_VISOR_COLUMNS, inner;
	int index;

	for (index = 0; index < VR_VISOR_PIECES; index++)
		vr_visor_piece_shape(&visor->pieces[index], index % VR_VISOR_COLUMNS, index / VR_VISOR_COLUMNS, spread);
	outer = (float)tan(spread * VR_VISOR_DEGREES);
	visor->units = VR_VISOR_UNITS / (size * VR_VISOR_LARGER);
	/* (no larger than leaves the columns apart) */
	inner = (column - VR_VISOR_LEFT + column * 0.5f) / outer;
	if (visor->units < inner)
		visor->units = inner;
	visor->across = outer * VR_VISOR_MARGIN;
	visor->along = (float)tan(spread * VR_VISOR_FALL * VR_VISOR_DEGREES) * VR_VISOR_MARGIN;
	/* (halfway between where the middle column ends and an outer one starts) */
	inner = outer - (column - VR_VISOR_LEFT) / visor->units;
	visor->middle = (inner + column * 0.5f / visor->units) * 0.5f;
}
