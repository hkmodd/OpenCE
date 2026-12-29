#ifndef VR_GAIT_H
#define VR_GAIT_H
#include "cseries.h"
/* the headsets' players' legs, at their own pace (vr_gait.c) */

/* no foot fell this tick */
#define VR_GAIT_NO_FALL 2

struct real_orientation;

/* (unit_update_animation) the state a headset's player's unit moves in: the
one the way they go is nearest to; any other's as it is */
short vr_gait_state(long unit_index, short desired_state);
/* (unit_update_animation, a tick) whether the unit's moving animation went on
here, by the ground covered, and not by a frame */
boolean vr_gait_update(long unit_index);
/* (biped_try_to_make_footsteps) the foot that fell since the last tick: 0 the
left, 1 the right, or VR_GAIT_NO_FALL; NONE: the animation's frame tells */
short vr_gait_footfall(long unit_index);
/* (unit_preprocess_node_orientations) the hips' and legs' pose of the cycle */
void vr_gait_legs(long unit_index, struct real_orientation *node_orientations);
/* the legs this frame: how far they are turned from the way the body faces, to
go where it goes (radians, to the left); how much they move (1) or stand (0);
how much shorter their steps are than the pose's, and along what (the world's,
level) */
struct vr_gait_steps
{
	real turn;
	real moving;
	real less;
	real_vector3d way;
	/* they go over a deck that goes too */
	boolean rides;
};
void vr_gait_drawn(long unit_index, struct vr_gait_steps *steps);
#endif
