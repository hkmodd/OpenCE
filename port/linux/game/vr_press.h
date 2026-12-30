/*
VR_PRESS.H

The world's switches pressed, and a vehicle on its back turned over, by a
headset's player's empty hands (vr_press.c).
*/

#ifndef VR_PRESS_H
#define VR_PRESS_H

struct vr_press_hand
{
	/* it holds nothing, and is seen */
	boolean empty;
	/* its grip closed */
	boolean closed;
	/* the palm, the way it points and its height in the room (metres) */
	real_point3d palm;
	real_vector3d ahead;
	float height;
};

struct vr_press_hands
{
	/* on foot, or NONE */
	long unit_index;
	/* world units a metre */
	real metre;
	real_point3d eyes;
	struct vr_press_hand hand[2];
};

/* once a frame */
void vr_press_frame(struct vr_press_hands const *hands);

#endif
