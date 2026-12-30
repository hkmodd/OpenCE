/*
VR_HELMET_VIEW.H

The helmet as a headset's player sees it off the head
(port/linux/game/vr_helmet_view.c, for vr_view.c and first_person_weapons.c).
*/

#ifndef VR_HELMET_VIEW_H
#define VR_HELMET_VIEW_H

/* once a frame: the player's unit (NONE: none in play), and the helmet's pose
in the world while it is off (vr_helmet.c's: the eyes in it, facing out) */
void vr_helmet_view_frame(long unit_index, struct real_matrix4x3 const *pose);

#endif
