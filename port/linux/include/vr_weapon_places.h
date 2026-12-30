/*
VR_WEAPON_PLACES.H

Where the parts of a weapon are that a headset's hands and shots need, from
what its first-person model has (port/linux/src/vr_weapon_places.c). All are
in metres from the camera the model is posed from: x to the right, y up, -z
ahead.
*/

#ifndef __VR_WEAPON_PLACES_H
#define __VR_WEAPON_PLACES_H
#pragma once

/* what the model has, as its hands hold it at rest */
struct vr_weapon_found
{
	int marked; /* its "primary trigger" marker, and the way that faces */
	float marker[3];
	float along[3];
	int palmed; /* the middles of its hands' palms: the weapon's, the other */
	float palm[3];
	float off[3];
	int drawn; /* its surface: the middle of the foremost of it, that of its
	lowest and nearest end, and how far each of the places above is from it */
	float front[3];
	float end[3];
	float marker_away;
	float palm_away;
	float off_away;
};

enum
{
	VR_WEAPON_BY_NOTHING = 0, /* not looked for yet */
	VR_WEAPON_BY_MARKER, /* its barrel is where its marker is */
	VR_WEAPON_BY_SURFACE, /* no use of a marker: the foremost of it, ahead as the game holds it */
	VR_WEAPON_BY_HAND /* nor a surface: just ahead of the hand */
};

struct vr_weapon_places
{
	float muzzle[3];
	float forward[3]; /* of length 1 */
	float grip[3];
	int held; /* by its model's hand, whose palm the grip is; else no hand of it is there */
	float off[3]; /* the other hand's from the grip */
	int off_valid;
};

/* what its barrel's place is from; `usual`, where the grip is with nothing to
take it from */
int vr_weapon_places_of(struct vr_weapon_found const *found, float const usual[3], struct vr_weapon_places *places);

#endif
