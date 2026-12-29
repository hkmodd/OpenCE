/*
VR_SCOPE_KICK.H

A shot's kick with the eye at the weapon's scope (vr_scope_kick.c).
*/

#ifndef __VR_SCOPE_KICK_H
#define __VR_SCOPE_KICK_H

/* once a frame, the weapon in hand posed: `matrices`, its nodes in the world,
`gun` the one its scope is on, behind `camera`. At rest (`idle`) that is where
it goes back to; otherwise, by as much as the eye is at the scope (`share`, 0
to 1), its screen `screen` (from the camera: metres to the right, up and
back) goes no further from there than a kick that the eye keeps to */
void vr_scope_kick(long weapon_index, boolean idle, real_matrix4x3 const *camera, float const screen[3], short gun,
	real share, real_matrix4x3 *matrices, short count);

#endif
