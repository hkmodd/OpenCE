/*
VR_SOUND.H

What the headset's player hears, from where it is: his ears, and the sounds
of what is in his hands (vr_sound.c).
*/

#ifndef __VR_SOUND_H
#define __VR_SOUND_H

#include "math/real_math.h"

/* a weapon in a hand, as this frame has it (vr_view.c) */
struct vr_sound_weapon
{
	long weapon_index;
	/* its first-person weapon (first_person_weapons.h) */
	short first_person;
	/* the camera its model is posed from, the hand's grip, and the barrel's
	end and the way it points */
	real_matrix4x3 camera;
	real_point3d grip;
	real_point3d muzzle;
	real_vector3d barrel;
};

struct vr_sound_view
{
	/* the eyes are drawn; from inside the unit's own body */
	boolean stereo, first_person;
	long unit_index;
	/* the head between the eyes, in the world, and his body's way, level */
	real_matrix4x3 head;
	real_vector3d body;
	/* the main hand's and the other's (NONE: none in it) */
	struct vr_sound_weapon weapons[2];
	/* the blows struck, and where the last landed, if on anything */
	unsigned long strikes;
	boolean strike;
	real_point3d strike_place;
	/* the grenades thrown, the last by which hand, and where the hands are */
	unsigned long throws;
	int throw_hand;
	real_point3d hands[2];
};

/* vr_view.c: this frame's */
void vr_view_sound(struct vr_sound_view *view);

/* object_impulse_sound_new's node for a place on the first-person weapon's
node: from the gun of a reload's script (vr_reload_sound.c) */
#define VR_SOUND_FIRST_PERSON_NODE 0x4000
/* ... and for the player's belt, a sound of the unit's (vr_sound_unplaced) */
#define VR_SOUND_BELT_NODE (VR_SOUND_FIRST_PERSON_NODE | 1)

#endif
