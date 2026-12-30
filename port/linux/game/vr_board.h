/*
VR_BOARD.H

A headset's player on a vehicle that a foe drives (vr.board_foes; vr_board.c).
*/

#ifndef VR_BOARD_H
#define VR_BOARD_H

#ifndef HALO_GLES

#include "math/real_math.h"

/* the player's hands this frame, in the world */
struct vr_board_hands
{
	/* on foot, or NONE */
	long unit_index;
	/* the game's units a metre; the frame's length (seconds) */
	real metre, seconds;
	real_point3d eyes;
	struct
	{
		/* tracked and holding nothing, and its grip closed */
		boolean empty, closed;
		real_point3d palm;
	} hand[2];
};

/* a new map, or a game's state loaded */
void vr_board_reset(void);
/* the players are back at a checkpoint: none rides, wherever the ride was */
void vr_board_checkpoint(void);
/* once a frame, the hands placed */
void vr_board_frame(struct vr_board_hands const *hands);
/* where the eyes of one who stands are, in the stead of `base`, where the
game's camera has them, and how far the vehicle has turned since the last frame
(radians, to the left); FALSE: as the game has them. Once a frame, the objects
as they are drawn */
boolean vr_board_view(real_point3d const *base, real seconds, real_point3d *eyes, real *turned);

#endif
#endif
