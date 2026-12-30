/*
VR_PUNCH.C

What a headset's player's closed fist does to what it hits (vr.fists), where
the game is the player's own or by a VR server's rules. In another's, the host
does it to its own world, told of the blow (network_vr_blow.c). It is
the game's melee blow, from the body's head to where the fist touched
(units.c), as many times as hard as the fist was fast (vr_fist.c), with no wait
between one and the next and no animation of a weapon that is at the back. And
the body goes where the arm sent it (vr_flung.c): a grunt flies, an elite is
knocked back, a hunter staggers.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "halo_vr.h"
#include "vr_fist.h"
#include "vr_punch.h"
#include "network_vr_blow.h"
#include "vr_sword.h"
#include "vr_flung.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "objects/damage.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "physics/collision_usage.h"
#include "units/bipeds.h"
#include "units/units.h"

#include <math.h>

/* ---------- constants */

/* world units a tick, of metres a second */
#define VR_PUNCH_TICK (1.0f / (3.048f * 30.0f))
/* a blow that no tick has dealt in so many (their player died, or sat down) is
none: it is not dealt when they next stand */
#define VR_PUNCH_LATE 2

/* ---------- globals */

static struct
{
	/* each hand's blow that waits for the tick */
	boolean waits[VR_HAND_COUNT];
	long time[VR_HAND_COUNT];
	struct vr_melee_touch touch[VR_HAND_COUNT];
	real_vector3d velocity[VR_HAND_COUNT];
	/* the one that lands now (else the blow is the game's own) */
	boolean lands;
	int hand;
	real strength;
} vr_punch;

/* ---------- code */

void vr_punch_strikes(
	int hand,
	struct vr_melee_touch const *touch,
	real_vector3d const *velocity)
{
	vr_punch.waits[hand] = touch->kind != VR_TOUCH_NONE;
	vr_punch.time[hand] = game_time_get();
	vr_punch.touch[hand] = *touch;
	vr_punch.velocity[hand] = *velocity;
}

void vr_punch_reset(
	void)
{
	csmemset(&vr_punch, 0, sizeof(vr_punch));
	vr_flung_reset();
}

void vr_player_punches(
	long unit_index)
{
	int hand;

	if (vr_render_punching_unit(unit_index))
		vr_sword_tick(unit_index);
	if (!vr_render_fists() || !vr_render_punching_unit(unit_index))
		return;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		long late = game_time_get() - vr_punch.time[hand];

		if (!vr_punch.waits[hand])
			continue;
		vr_punch.waits[hand] = FALSE;
		if (late < 0 || late > VR_PUNCH_LATE)
			continue;
		vr_punch.hand = hand;
		vr_punch.lands = TRUE;
		vr_punch.strength = vr_fist_strength(magnitude3d(&vr_punch.velocity[hand]));
		unit_cause_player_melee_damage(unit_index);
		vr_punch.lands = FALSE;
	}
}

int vr_player_punch_point(
	long unit_index,
	real_point3d *point,
	long *object_index)
{
	if (!vr_punch.lands || !vr_render_punching_unit(unit_index))
		return FALSE;
	vr_melee_place(&vr_punch.touch[vr_punch.hand], point);
	*object_index = vr_punch.touch[vr_punch.hand].object_index;
	return TRUE;
}

int vr_player_punch_lands(
	long unit_index)
{
	return vr_punch.lands && vr_render_punching_unit(unit_index);
}

float vr_player_punch_damage(
	long unit_index,
	long object_index)
{
	struct unit_datum const *struck = unit_try_and_get(object_index);
	real blows;

	if (!vr_punch.lands || !vr_render_punching_unit(unit_index))
		return 1.0f;
	blows = vr_fist_damage(vr_punch.strength);
	return struck && struck->unit.player_index != NONE ? vr_fist_on_player(blows) : blows;
}

float vr_player_punch_shove(
	long unit_index)
{
	return !vr_punch.lands || !vr_render_punching_unit(unit_index) ? 1.0f : vr_fist_shove(vr_punch.strength);
}

int vr_player_punch_told(
	long unit_index,
	long object_index)
{
	struct network_vr_blow blow;
	real_point3d origin, point;

	if (!vr_punch.lands || !vr_render_punching_unit(unit_index) || !network_vr_blow_asks())
		return FALSE;
	csmemset(&blow, 0, sizeof(blow));
	blow.hand = (short)vr_punch.hand;
	blow.object_index = object_index;
	/* (what stood before what the hand touched is struck where it was going) */
	vr_melee_place(&vr_punch.touch[vr_punch.hand], &point);
	/* (no object: the glass there, if it is any) */
	object_get_origin(object_index == NONE ? unit_index : object_index, &origin);
	vector_from_points3d(&origin, &point, &blow.place);
	scale_vector3d(&vr_punch.velocity[vr_punch.hand], VR_PUNCH_TICK, &blow.way);
	network_vr_blow_send(unit_index, &blow);
	return TRUE;
}

void vr_player_punched(
	long unit_index,
	long object_index,
	long damage_index)
{
	if (vr_punch.lands && vr_render_punching_unit(unit_index))
	{
		vr_flung_by_fist(unit_index, object_index, damage_index, &vr_punch.velocity[vr_punch.hand],
			vr_punch.touch[vr_punch.hand].kind == VR_TOUCH_FOE);
	}
}

#endif
