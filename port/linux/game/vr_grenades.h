/*
VR_GRENADES.H

The grenades a headset's player sees on the chest and in the hands
(port/linux/game/vr_grenades.c, for vr_view.c).
*/

#ifndef VR_GRENADES_H
#define VR_GRENADES_H

/* a frame of the player's hands, as vr_view.c has them (the world's) */
struct vr_grenades_view
{
	long unit_index;
	real seconds;
	/* the grips, and whether each is known */
	struct real_matrix4x3 grips[2];
	boolean grip_valid[2];
	/* the neck, and the body's forward, level */
	real_point3d neck;
	real_vector3d forward;
};

/* once a frame, before the world is drawn */
void vr_grenades_frame(struct vr_grenades_view const *view);
/* nothing worn, held or on its way: a new game's */
void vr_grenades_reset(void);

#endif
