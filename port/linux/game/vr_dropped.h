/*
VR_DROPPED.H

The magazines a headset's player lets fall (vr_dropped.c).
*/

#ifndef VR_DROPPED_H
#define VR_DROPPED_H

#include "math/real_math.h"

struct animation_graph;

/* whose magazine: the weapon's in hand, the other hand's weapon's, and the
one in the free hand */
enum
{
	_vr_dropped_main,
	_vr_dropped_other,
	_vr_dropped_hand,
	NUMBER_OF_VR_DROPPED_HANDS
};

/* a new map */
void vr_dropped_reset(void);
/* once a frame, first */
void vr_dropped_update(real seconds, real_point3d const *eye, real_vector3d const *gaze);
/* a weapon's nodes as it is drawn, or the magazine's in the hand (NULL: not
there): how that magazine moves */
void vr_dropped_moves(short whose, struct animation_graph *graph, real_matrix4x3 const *matrices, short count,
	real seconds);
/* that magazine, where `matrices` have it, falls as it moved */
void vr_dropped_fall(short whose, long weapon_index, struct animation_graph *graph, real_matrix4x3 const *matrices,
	short count);
/* ... is flung out of its weapon, which has none until its animation has put
one in */
void vr_dropped_fling(short whose, long weapon_index, struct animation_graph *graph,
	real_matrix4x3 const *matrices, short count);
/* after it, each frame: the weapon without it (`idle`: it does nothing) */
void vr_dropped_hide(short whose, long weapon_index, struct animation_graph *graph, real_matrix4x3 *matrices,
	short count, boolean idle, real seconds);

#endif
