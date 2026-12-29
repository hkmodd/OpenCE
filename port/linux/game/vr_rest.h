/*
VR_REST.H

A first-person weapon as it is held at rest (vr_rest.c).
*/

#ifndef __VR_REST_H
#define __VR_REST_H

struct render_camera;

/* once a frame, before anything of a headset's turns the weapon in the hand:
the first-person weapon `weapon` (the weapon in hand's or the other hand's,
first_person_weapons.h), the weapon `weapon_index`, posed from `camera` */
void vr_rest_learn(short weapon, struct render_camera const *camera, long weapon_index,
	real_matrix4x3 const *matrices, short count);
/* its nodes at rest, from its camera; NULL: not known */
real_matrix4x3 const *vr_rest_nodes(short weapon, long weapon_index, short count);
/* its nodes at rest in the world, as its animations have them, whatever it
does now; FALSE: they have none */
boolean vr_rest_pose(short weapon, struct render_camera const *camera, real_matrix4x3 *matrices, short count);
/* a new map */
void vr_rest_reset(void);

#endif
