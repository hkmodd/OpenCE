/*
VR_SURVEY.H

What the headset makes of a map's weapons and vehicles (vr_survey.c).
*/

#ifndef __VR_SURVEY_H
#define __VR_SURVEY_H

#include "math/real_math.h"

/* a weapon in a hand of the headset's player, as vr_view.c has it: what is
learnt of its type (metres from its camera, LOCAL's axes: vr_weapon_fit), and
this frame, in the world, its camera, its barrel and where its shots leave */
struct vr_survey_hand
{
	short by; /* vr_weapon_places.h; 0 till it is learnt */
	boolean off_learnt;
	float muzzle[3], forward[3], grip[3], off[3];
	real_point3d camera, shot;
	real_vector3d camera_forward, camera_up, barrel;
};

/* the seat the headset's player is in, as vr_view.c has it: seen from it, and
its own turn; the eyes in the world (no lean) and whether they are known; what
of the vehicle's the hands may take: its wheel or its sticks, or a gun's
handles, and which hands have them (a bit each); the way the main hand points */
struct vr_survey_seat
{
	boolean seen, eye_known, wheel, sticks, turret, faced;
	int held;
	short type;
	real_point3d eye;
	real_vector3d hand;
};

boolean vr_view_survey_seat(struct vr_survey_seat *seat);

/* vr_view.c's: the weapon in hand's, or the other hand's (`other`); FALSE:
that hand has none drawn */
boolean vr_view_survey_hand(boolean other, struct vr_survey_hand *hand);

#endif
