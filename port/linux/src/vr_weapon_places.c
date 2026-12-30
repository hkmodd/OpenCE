/*
VR_WEAPON_PLACES.C

Where a weapon's barrel, its grip and its fore-end are, for a headset's hands
to hold it by and its shots to leave by (vr_view.c). The game's own weapons
say it all: a "primary trigger" marker on the first-person model at the
muzzle, facing along the barrel, and hands posed on the weapon. A map's own
weapons need not: the game shoots from the player's eyes, and what of their
models is wrong is never seen there. Of those surveyed (tools/vr_survey.py) a
third had no such marker (swords, bows, potions, a whole launcher), or one that
faces back at the player or lies a metre from anything drawn, or a left hand
waving in the air beside the weapon; or no hands
at all, the weapon floating before the player (its model's arms left where
they were made, a metre below the view).

What the game does with such a weapon is right all the same: it is drawn ahead
of the player, and its shots go ahead. So it is held as the game holds it, by
the palm of its model's hand, or by its lowest and nearest end, where a
handle is, without one; its shots leave by the foremost of what is
drawn, and they go the way the game has it face: a weapon never shoots away
from where it is seen to point.
*/

#ifndef HALO_GLES

#include "vr_math.h"
#include "vr_weapon_places.h"

#include <math.h>
#include <string.h>

/* (metres) a barrel's marker is at most this far from the camera: the sniper
rifle's is 1.6 */
#define VR_PLACES_MARKER_MOST 2.0f
/* ... within 45 degrees of ahead (the cosine) */
#define VR_PLACES_MARKER_AHEAD 0.7f
/* ... this near what is drawn (the game's are within 9 cm) */
#define VR_PLACES_MARKER_NEAR 0.25f
/* ... with nothing drawn and no palm to tell by, this far ahead */
#define VR_PLACES_MARKER_ALONE 0.25f
/* ... and not further than this behind the palm that holds it */
#define VR_PLACES_MARKER_BEHIND 0.05f
/* a palm is within an arm of the camera, the weapon in it (the game's are
within 6 cm), and the other within this of it */
#define VR_PLACES_PALM_NEAR 0.25f
#define VR_PLACES_PALM_MOST 1.0f
#define VR_PLACES_OFF_MOST 0.75f
/* ... and holds the weapon by what is drawn (the game's are within 7 cm) */
#define VR_PLACES_OFF_NEAR 0.12f
/* the muzzle of a weapon with no surface: from its grip */
static float const vr_places_bare[3] = { 0.0f, 0.04f, -0.25f };

static float vr_places_length(
	float const vector[3])
{
	return (float)sqrt(vector[0] * vector[0] + vector[1] * vector[1] + vector[2] * vector[2]);
}

/* the marker is the barrel's end */
static int vr_places_marker(
	struct vr_weapon_found const *found,
	int palmed)
{
	float length = vr_places_length(found->along), from_palm[3];

	/* (nothing of it is so for a number that is none) */
	if (!found->marked || !(found->along[2] < -VR_PLACES_MARKER_AHEAD * length) ||
		!(vr_places_length(found->marker) < VR_PLACES_MARKER_MOST))
	{
		return 0;
	}
	if (found->drawn && !(found->marker_away < VR_PLACES_MARKER_NEAR))
		return 0;
	if (!palmed)
		return found->drawn || found->marker[2] < -VR_PLACES_MARKER_ALONE;
	from_palm[0] = found->marker[0] - found->palm[0];
	from_palm[1] = found->marker[1] - found->palm[1];
	from_palm[2] = found->marker[2] - found->palm[2];
	return (from_palm[0] * found->along[0] + from_palm[1] * found->along[1] +
		from_palm[2] * found->along[2]) / length > -VR_PLACES_MARKER_BEHIND;
}

int vr_weapon_places_of(
	struct vr_weapon_found const *found,
	float const usual[3],
	struct vr_weapon_places *places)
{
	int palmed = found->palmed && vr_places_length(found->palm) < VR_PLACES_PALM_MOST &&
		(!found->drawn || found->palm_away < VR_PLACES_PALM_NEAR);
	int marked = vr_places_marker(found, palmed), axis, by;
	float length;

	memset(places, 0, sizeof(*places));
	if (marked)
	{
		by = VR_WEAPON_BY_MARKER;
		length = vr_places_length(found->along);
		for (axis = 0; axis < 3; axis++)
		{
			places->muzzle[axis] = found->marker[axis];
			places->forward[axis] = found->along[axis] / length;
		}
	}
	else
	{
		by = found->drawn && vr_finite(found->front, 3) ? VR_WEAPON_BY_SURFACE : VR_WEAPON_BY_HAND;
		places->forward[2] = -1.0f;
		for (axis = 0; axis < 3; axis++)
		{
			places->muzzle[axis] = by == VR_WEAPON_BY_SURFACE ? found->front[axis] :
				(palmed ? found->palm[axis] : usual[axis]) + vr_places_bare[axis];
		}
	}
	places->held = palmed;
	for (axis = 0; axis < 3; axis++)
	{
		places->grip[axis] = palmed ? found->palm[axis] :
			found->drawn && vr_finite(found->end, 3) ? found->end[axis] : usual[axis];
	}
	if (palmed)
	{
		for (axis = 0; axis < 3; axis++)
			places->off[axis] = found->off[axis] - found->palm[axis];
		places->off_valid = vr_places_length(places->off) < VR_PLACES_OFF_MOST &&
			(found->drawn ? found->off_away < VR_PLACES_OFF_NEAR : by == VR_WEAPON_BY_MARKER);
	}
	return by;
}

#endif
