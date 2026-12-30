/*
VR_WEAPON_DRAWN.H

A first-person weapon's surface as it is posed (port/linux/game/vr_weapon_drawn.c).
*/

#ifndef __VR_WEAPON_DRAWN_H
#define __VR_WEAPON_DRAWN_H
#pragma once

/* how far each of `count` places is from what is drawn of the first-person
weapon `weapon` (first_person_weapons.h), the weapon `weapon_index`, as
`matrices` pose it, and the middles of its ends along each of `ways`.
World units. FALSE: nothing of it can be read, and nothing is written */
boolean vr_weapon_drawn(
	short weapon,
	long weapon_index,
	real_matrix4x3 const *matrices,
	short node_count,
	real_point3d const *const *places,
	real *away,
	short count,
	real_vector3d const *ways,
	real_point3d *ends,
	short way_count);

#endif // __VR_WEAPON_DRAWN_H
