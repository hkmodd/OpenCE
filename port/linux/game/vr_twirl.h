/*
VR_TWIRL.H

The twirl of a weapon in the hand after it has struck: the pistol's (vr_twirl.c).
*/

#ifndef __VR_TWIRL_H
#define __VR_TWIRL_H

struct animation;
struct animation_graph;
struct model;

/* a hand's weapon has struck (`other`: the hand that does not aim); its
twirl begins, if its melee's animation has one */
void vr_twirl_begin(short other);
/* once a frame, that hand's weapon posed (`matrices`, its graph's nodes in
the world): turned in the hand, the wrist as it is. `busy`, the hand does
something else, ends it. TRUE while it lasts */
boolean vr_twirl(short other, struct animation_graph *graph, struct model *hands, struct animation *melee,
	boolean busy, real seconds, real_matrix4x3 *matrices, short count);
/* a new map, a new view */
void vr_twirl_reset(void);

#endif
