/*
NETWORK_VR_HANDS.C

The fingers of the headsets' players as the others see them. A body's hand is
a fist with no bones in it: a hand that holds no weapon is drawn, near, by the
model of the hands its own player sees, posed as theirs is (vr_arms.c) by the
fingers their pose tells (network_vr.c).
*/

#include "cseries.h"
#include "network_vr_hands.h"

#include <math.h>

/* ---------- constants */

enum
{
	_network_vr_fingers_index_shift = 4,
	_network_vr_fingers_off_shift = 8,
	_network_vr_fingers_thumb_shift = 10,
	_network_vr_fingers_place_shift = 12,
	_network_vr_fingers_free_bit = 15
};

/* ---------- code */

static word network_vr_fingers_part(
	real value,
	short most)
{
	return (word)(long)floor((value > 0.0f ? MIN(value, 1.0f) : 0.0f) * most + 0.5f);
}

word network_vr_fingers_pack(
	struct network_vr_fingers const *fingers)
{
	word place = fingers->thumb_place >= 0 && fingers->thumb_place < NETWORK_VR_THUMB_PLACES ?
		(word)(fingers->thumb_place + 1) : 0;

	return (word)(network_vr_fingers_part(fingers->squeeze, 15) |
		network_vr_fingers_part(fingers->index, 15) << _network_vr_fingers_index_shift |
		network_vr_fingers_part(fingers->index_off, 3) << _network_vr_fingers_off_shift |
		network_vr_fingers_part(fingers->thumb, 3) << _network_vr_fingers_thumb_shift |
		place << _network_vr_fingers_place_shift |
		(fingers->free ? FLAG(_network_vr_fingers_free_bit) : 0));
}

boolean network_vr_fingers_unpack(
	word packed,
	struct network_vr_fingers *fingers)
{
	short place = (short)((packed >> _network_vr_fingers_place_shift) & 7);

	fingers->squeeze = (real)(packed & 15) / 15.0f;
	fingers->index = (real)((packed >> _network_vr_fingers_index_shift) & 15) / 15.0f;
	fingers->index_off = (real)((packed >> _network_vr_fingers_off_shift) & 3) / 3.0f;
	fingers->thumb = (real)((packed >> _network_vr_fingers_thumb_shift) & 3) / 3.0f;
	fingers->thumb_place = place ? (short)(place - 1) : NONE;
	fingers->free = TEST_FLAG(packed, _network_vr_fingers_free_bit) != 0;
	return place <= NETWORK_VR_THUMB_PLACES;
}

#ifndef HALO_GLES

#include "game/game_globals.h"
#include "game/players.h"
#include "models/model_definitions.h"
#include "models/models.h"
#include "network_distributed.h"
#include "network_vr.h"
#include "network_vr_body.h"
#include "objects/objects.h"
#include "render/render.h"
#include "scenario/scenario.h"
#include "units/units.h"
#include "vr_arms.h"

/* so near they are drawn (world units: 25 m) */
#define NETWORK_VR_HANDS_NEAR 8.2f
/* and come to what is told in about this long (seconds) */
#define NETWORK_VR_HANDS_EASE 0.05f

typedef char network_vr_thumb_places_assert[NETWORK_VR_THUMB_PLACES == VR_THUMB_PLACES ? 1 : -1];

/* each player's, as drawn last, and when (milliseconds) */
static struct
{
	unsigned long time;
	struct vr_arms_hand hand;
} network_vr_hands_drawn[MAXIMUM_TRACKED_PLAYERS][2];

static long network_vr_hands_model(
	void)
{
	struct game_globals *globals = scenario_get_game_globals();

	return globals && globals->first_person_interface.count > 0 ? TAG_BLOCK_GET_ELEMENT(&globals->first_person_interface, 0,
		struct game_globals_first_person_interface)->hands.index : NONE;
}

boolean network_vr_hand_shown(
	struct network_vr_pose const *pose,
	short side,
	real_point3d const *place)
{
	long model_index = network_vr_hands_model();

	return TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + side) && pose->fingers[side].free &&
		distance_squared3d(place, &render.camera.position) < NETWORK_VR_HANDS_NEAR * NETWORK_VR_HANDS_NEAR &&
		model_index != NONE && vr_arms_known(model_definition_get(model_index));
}

static void network_vr_hand_toward(
	real *value,
	real to,
	real share)
{
	*value += (to - *value) * share;
}

void network_vr_hands_render(
	long unit_index,
	struct render_lighting const *lighting,
	struct render_model_effect const *effect)
{
	static real const functions[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct network_vr_pose const *pose = unit && unit->unit.player_index != NONE && network_vr_bodies() ?
		network_vr_pose_get(unit->unit.player_index) : NULL;
	real_matrix4x3 matrices[MAXIMUM_NODES_PER_MODEL], forearm;
	long model_index = network_vr_hands_model();
	unsigned long now = system_milliseconds();
	short side, place;

	if (!pose || model_index == NONE)
		return;
	for (side = 0; side < 2; side++)
	{
		struct network_vr_fingers const *fingers = &pose->fingers[side];
		struct vr_arms_hand *hand;
		real share;

		if (!network_vr_hand_shown(pose, side, &unit->object.position) ||
			!network_vr_body_forearm(unit_index, side, &forearm))
		{
			continue;
		}
		hand = &network_vr_hands_drawn[DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) % MAXIMUM_TRACKED_PLAYERS][side].hand;
		share = 1.0f - (real)exp(-(real)(now - network_vr_hands_drawn[DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) %
			MAXIMUM_TRACKED_PLAYERS][side].time) * 0.001f / NETWORK_VR_HANDS_EASE);
		network_vr_hands_drawn[DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) % MAXIMUM_TRACKED_PLAYERS][side].time = now;
		network_vr_hand_toward(&hand->squeeze, fingers->squeeze, share);
		network_vr_hand_toward(&hand->index, fingers->index, share);
		network_vr_hand_toward(&hand->index_off, fingers->index_off, share);
		network_vr_hand_toward(&hand->thumb, fingers->thumb, share);
		for (place = 0; place < VR_THUMB_PLACES; place++)
			network_vr_hand_toward(&hand->thumb_over[place], fingers->thumb_place == place ? 1.0f : 0.0f, share);
		/* (the handle's axes, of what the hand points along) */
		hand->valid = TRUE;
		hand->forward = pose->hand_ups[side];
		set_real_vector3d(&hand->up, -pose->hand_forwards[side].i, -pose->hand_forwards[side].j, -pose->hand_forwards[side].k);
		if (vr_arms_hand_alone(matrices, model_definition_get(model_index), side == 0, hand, &forearm.position, forearm.scale))
		{
			render_model(model_index, 0.0f, matrices, NULL, unit->object.outgoing_change_colors, functions, lighting,
				&unit->object.bounding_sphere_center, unit->object.bounding_sphere_radius, effect, unit_index, 0, 0);
		}
	}
}

#endif
