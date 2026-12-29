#ifndef VR_FEET_H
#define VR_FEET_H
#include "cseries.h"
#include "math/real_math.h"
/* the feet of the headsets' players' bodies kept where they bear (vr_feet.c) */

enum
{
	_vr_sole_heel,
	_vr_sole_ball,
	NUMBER_OF_VR_SOLE_ENDS
};

/* once a frame, a player's body (`player`, their place among the players) as
its legs are posed: `origin`, its place, `soles`, each foot's heel and ball,
the left's first (the world's). `goes`, it goes over ground that is still.
`shift` is how far each foot is to be drawn from there */
void vr_feet_hold(short player, long unit_index, long tick, real fraction, real_point3d const *origin,
	real_point3d soles[2][NUMBER_OF_VR_SOLE_ENDS], boolean goes, real_vector3d shift[2]);
#endif
