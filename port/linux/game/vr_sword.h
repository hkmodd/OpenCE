/*
VR_SWORD.H

The energy sword in a headset's player's hand (vr_sword.c).
*/

#ifndef VR_SWORD_H
#define VR_SWORD_H

#include "math/real_math.h"

/* a frame of the player's hands (left, right) */
struct vr_sword_view
{
	/* NONE: no hand holds one */
	long unit_index;
	real seconds;
	/* where the room's forward points in the world (radians) */
	real heading;
	/* the eyes, in the world */
	real_point3d eyes;
	real_vector3d look;
	/* they run with their arms (vr.run_gesture) */
	boolean running;
	struct vr_sword_hand
	{
		/* the sword in it (NONE: none), and its trigger (0 to 1) */
		long weapon_index;
		boolean valid;
		/* not seen just now, only kept where it was: no stroke */
		boolean kept;
		real trigger;
		/* where it is drawn, in the world: the bar in the palm, the way the
		blade goes and the way of the bar's thumb end */
		real_point3d grip;
		real_vector3d along, up;
		/* where it is in the player's own space (metres) */
		float place[3], way[3];
	} hands[2];
};

/* once a frame, before the world is drawn */
void vr_sword_frame(struct vr_sword_view const *view);
/* once a tick: what was cut since the last */
void vr_sword_tick(long unit_index);
void vr_sword_reset(void);
/* no eyes are drawn (a menu, a film on its screen): no hand has one */
void vr_sword_unseen(void);
/* the hand holds one */
boolean vr_sword_held(int hand);
/* the nodes of one that a hand holds, where that hand has it (else `nodes`) */
real_matrix4x3 *vr_sword_node_matrices(long object_index, real_matrix4x3 *nodes);
/* what of it the hand feels between its blows (the light motor, 0 to 1) */
real vr_sword_felt(long weapon_index);

#endif
