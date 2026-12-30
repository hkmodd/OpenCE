/*
VR_SOLID_WORLD.H

What a headset's hands and the weapons in them stop at (vr_solid_world.c).
*/

#ifndef VR_SOLID_WORLD_H
#define VR_SOLID_WORLD_H

#include "math/real_math.h"
#include "vr_input.h"

/* a hand where the player has it, and what is in it */
struct vr_solid_held
{
	/* it is there; it goes through everything */
	boolean valid, through;
	/* the weapon in it (NONE: it is bare), as a first-person weapon (the
	weapon in hand's or the other hand's, first_person_weapons.h), and the
	other hand holds it too */
	long weapon_index;
	short weapon;
	boolean both;
	/* the hand's place from the head (LOCAL space), and where it points: the
	weapon's aim, or a bare hand's grip */
	float place[3], turn[4];
	/* the weapon's model for a hand that points straight ahead, and the grip
	from its camera then (vr_weapon_in_hand, vr_weapon_grip_turned) */
	float model[4], grip[3];
};

struct vr_solid_view
{
	long unit_index;
	real_point3d head;
	/* where LOCAL space's ahead is in the world */
	real heading;
	real seconds;
	/* the two stop at each other */
	boolean each_other;
	struct vr_solid_held hands[VR_HAND_COUNT];
};

/* how a hand is drawn away from there: turned about its grip, then moved
(LOCAL space) */
struct vr_solid_drawn
{
	boolean moved;
	float turn[4], shift[3];
};

/* once a frame; NULL: nothing is held off this frame, and what was starts over */
void vr_solid_world_update(struct vr_solid_view const *view, struct vr_solid_drawn drawn[VR_HAND_COUNT]);
/* a new map: its weapons are others */
void vr_solid_world_reset(struct vr_solid_drawn drawn[VR_HAND_COUNT]);

#endif
