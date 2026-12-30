/*
VR_WRIST_VIEW.H

The armour's display over the left wrist (vr.wrist;
port/linux/game/vr_wrist_view.c, for vr_view.c).
*/

#ifndef VR_WRIST_VIEW_H
#define VR_WRIST_VIEW_H

struct render_camera;

/* once a frame: the player's unit (NONE: none in play), the eyes and the way
they face and their up, the left hand's grip (OpenXR's: its right is out of
the palm), the player's world units a metre */
void vr_wrist_frame(long unit_index, real_point3d const *eyes, real_vector3d const *forward,
	real_vector3d const *head_up, struct render_camera const *grip, boolean grip_valid, real metre, real seconds);
/* the arms posed: the left one's forearm (vr_arms_forearm) */
void vr_wrist_forearm(real_matrix4x3 const *forearm);
/* in the eye being drawn, over the world and the hands */
void vr_wrist_draw(void);

#endif
