/*
VR_GRENADES.C

What there is to see of the grenades (vr_pouch.c has the hands): the ones the
player carries hang on the chest of his own body, up to four of the kind a hand
would take, so that a look down counts them. One taken goes from its place there
into the palm, also when its button takes it with the hand elsewhere: it comes
from somewhere. One given back flies home the same way.

They are the grenades' own models, as the game throws them, and this
machine's alone: nothing is sent, and no object is made till one is thrown.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "halo_vr.h"
#include "vr_grenades.h"
#include "vr_catch_live.h"
#include "vr_input.h"
#include "game/game_globals.h"
#include "models/model_definitions.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"

#include <math.h>
#include <string.h>

/* ---------- constants */

/* the places on the chest: two to a side, a side's upper one first */
#define VR_GRENADE_PLACES 4
/* into the palm and home again (seconds) */
#define VR_GRENADE_COMES 0.12f
#define VR_GRENADE_GOES 0.22f
/* the places from the chest's node, along its own axes (the biped's: up,
ahead, left), in world units: on the breastplate under its edge, 0.09 m to a
side of its middle, the lower ones further out: all four seen from above */
#define VR_GRENADE_UPPER_UP -0.010f
#define VR_GRENADE_LOWER_UP -0.059f
#define VR_GRENADE_UPPER_AHEAD 0.072f
#define VR_GRENADE_LOWER_AHEAD 0.064f
#define VR_GRENADE_UPPER_ASIDE 0.030f
#define VR_GRENADE_LOWER_ASIDE 0.052f
/* no body drawn: the chest's node under the neck, and ahead (world units) */
#define VR_GRENADE_CHEST_BELOW 0.10f

/* ---------- structures */

struct vr_grenade_flight
{
	int type;
	/* the seconds left, and where it left the hand */
	real seconds;
	real_matrix4x3 from;
};

/* ---------- globals */

static struct
{
	struct vr_grenades_view view;
	/* what hangs on the chest: the kind, and which places are full */
	int type;
	boolean full[VR_GRENADE_PLACES];
	/* each hand's: held the frame before, the place its own came from, and
	the ones given back, as last counted */
	boolean held[VR_HAND_COUNT];
	int from[VR_HAND_COUNT];
	unsigned long back[VR_HAND_COUNT];
	struct vr_grenade_flight flights[VR_HAND_COUNT];
} vr_grenades;

/* first_person_legs.c */
void first_person_legs_new_frame(void);
boolean first_person_legs_chest(long object_index, real_matrix4x3 *chest);

/* ---------- code */

void vr_grenades_reset(
	void)
{
	int hand, type;

	memset(&vr_grenades, 0, sizeof(vr_grenades));
	vr_grenades.view.unit_index = NONE;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
		vr_grenades.back[hand] = vr_input_grenades_back(hand, &type);
}

/* (the left hand's places are 0 and 2, the right one's 1 and 3) */
static int vr_grenades_place(
	int hand,
	boolean full)
{
	static int const sides[VR_HAND_COUNT][VR_GRENADE_PLACES] = { { 2, 0, 3, 1 }, { 3, 1, 2, 0 } };
	int index;

	/* (the lower one goes first and comes last) */
	for (index = 0; index < VR_GRENADE_PLACES; index++)
	{
		int place = sides[hand == VR_HAND_RIGHT][full ? index : index ^ 1];

		if (vr_grenades.full[place] == full)
			return place;
	}
	return NONE;
}

void vr_grenades_frame(
	struct vr_grenades_view const *view)
{
	int chosen = 0, other = 0, left[VR_GRENADE_KINDS], carried, hung = 0, hand, place, shown;
	boolean worn = vr_input_grenades_worn() != 0;

	if (view->unit_index != vr_grenades.view.unit_index)
		vr_grenades_reset();
	vr_grenades.view = *view;
	first_person_legs_new_frame();
	carried = vr_render_grenades(&chosen, &other);
	left[chosen] = carried;
	left[!chosen] = other;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_grenade_flight *flight = &vr_grenades.flights[hand];
		int type, live;
		float seconds;
		boolean held = vr_input_grenade(hand, &type, &live, &seconds) != 0;
		unsigned long back = vr_input_grenades_back(hand, &type);

		if (flight->seconds > 0.0f)
			flight->seconds -= view->seconds;
		/* (one passed from the other hand comes from no place) */
		if (held && !vr_grenades.held[hand])
		{
			place = vr_input_grenade_passed(hand) ? NONE : vr_grenades_place(hand, TRUE);
			if (place != NONE)
				vr_grenades.full[place] = FALSE;
			vr_grenades.from[hand] = place;
		}
		vr_grenades.held[hand] = held;
		if (back != vr_grenades.back[hand] && view->grip_valid[hand] && worn)
		{
			flight->type = type;
			flight->seconds = VR_GRENADE_GOES;
			flight->from = view->grips[hand];
			flight->from.scale = 1.0f;
		}
		vr_grenades.back[hand] = back;
		if (held)
			left[type]--;
		if (flight->seconds > 0.0f)
			left[flight->type]--;
	}
	/* (what a hand would take: the kind chosen while any is there) */
	shown = left[chosen] > 0 || left[!chosen] <= 0 ? chosen : !chosen;
	if (shown != vr_grenades.type)
	{
		memset(vr_grenades.full, 0, sizeof(vr_grenades.full));
		vr_grenades.type = shown;
	}
	carried = worn ? left[shown] : 0;
	for (place = 0; place < VR_GRENADE_PLACES; place++)
		hung += vr_grenades.full[place];
	for (place = VR_GRENADE_PLACES - 1; place >= 0 && hung > MAX(carried, 0); place--)
	{
		hung -= vr_grenades.full[place];
		vr_grenades.full[place] = FALSE;
	}
	for (place = 0; place < VR_GRENADE_PLACES && hung < carried; place++)
	{
		hung += !vr_grenades.full[place];
		vr_grenades.full[place] = TRUE;
	}
}

/* a place on the chest, in the world; FALSE: no body is drawn to hang it on,
and it is where the chest would be */
static boolean vr_grenades_hung(
	int place,
	real_matrix4x3 *matrix)
{
	real_matrix4x3 chest, local;
	boolean drawn = first_person_legs_chest(vr_grenades.view.unit_index, &chest);
	boolean lower = place >= 2;
	real aside = lower ? VR_GRENADE_LOWER_ASIDE : VR_GRENADE_UPPER_ASIDE;
	real_point3d on;
	real_vector3d ahead, up;

	if (!drawn)
	{
		chest.scale = 1.0f;
		chest.forward = *global_up3d;
		chest.left = vr_grenades.view.forward;
		cross_product3d(&chest.forward, &chest.left, &chest.up);
		point_from_line3d(&vr_grenades.view.neck, global_up3d, -VR_GRENADE_CHEST_BELOW, &chest.position);
	}
	set_real_vector3d(&ahead, 0.0f, 1.0f, 0.0f);
	set_real_vector3d(&up, 1.0f, 0.0f, 0.0f);
	set_real_point3d(&on, lower ? VR_GRENADE_LOWER_UP : VR_GRENADE_UPPER_UP,
		lower ? VR_GRENADE_LOWER_AHEAD : VR_GRENADE_UPPER_AHEAD, place & 1 ? -aside : aside);
	matrix4x3_from_point_and_vectors(&local, &on, &ahead, &up);
	matrix4x3_multiply(&chest, &local, matrix);
	return drawn;
}

/* from one place toward another, as a hand would bring it: soon there */
static void vr_grenades_between(
	real_matrix4x3 const *from,
	real_matrix4x3 const *to,
	real done,
	real_matrix4x3 *matrix)
{
	real_point3d position;
	real_vector3d forward, up, left;
	int k;

	done = PIN(done, 0.0f, 1.0f);
	done = done * (2.0f - done);
	for (k = 0; k < 3; k++)
	{
		position.n[k] = from->position.n[k] + (to->position.n[k] - from->position.n[k]) * done;
		forward.n[k] = from->forward.n[k] + (to->forward.n[k] - from->forward.n[k]) * done;
		up.n[k] = from->up.n[k] + (to->up.n[k] - from->up.n[k]) * done;
	}
	*matrix = *to;
	matrix->position = position;
	/* (half a turn apart, halfway there: as it will lie) */
	cross_product3d(&up, &forward, &left);
	if (normalize3d(&forward) > 0.0f && normalize3d(&left) > 0.0f)
	{
		cross_product3d(&forward, &left, &up);
		matrix->forward = forward;
		matrix->left = left;
		matrix->up = up;
	}
}

/* a grenade's model, its nodes with the first at `place` */
static long vr_grenades_model(
	int type,
	real_matrix4x3 const *place,
	real_matrix4x3 *matrices)
{
	struct game_globals const *globals = scenario_get_game_globals();
	struct game_globals_grenade const *grenade;
	struct model const *model;
	long model_index;
	short index;

	if (type < 0 || type >= globals->grenades.count)
		return NONE;
	grenade = TAG_BLOCK_GET_ELEMENT(&globals->grenades, type, struct game_globals_grenade);
	model_index = grenade->projectile.index == NONE ? NONE :
		object_definition_get(grenade->projectile.index)->object.model.index;
	if (model_index == NONE)
		return NONE;
	model = model_definition_get(model_index);
	if (model->nodes.count < 1 || model->nodes.count > MAXIMUM_NODES_PER_MODEL)
		return NONE;
	for (index = 0; index < model->nodes.count; index++)
	{
		struct model_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node);
		real_matrix4x3 local;

		if (index == 0 || node->parent_node_index < 0 || node->parent_node_index >= index)
		{
			matrices[index] = *place;
			continue;
		}
		matrix4x3_from_point_and_quaternion(&local, &node->default_translation, &node->default_rotation);
		matrix4x3_multiply(&matrices[node->parent_node_index], &local, &matrices[index]);
	}
	return model_index;
}

long vr_render_grenade(
	short index,
	real_matrix4x3 *matrices,
	float functions[4],
	int *before)
{
	struct unit_datum const *unit = unit_try_and_get(vr_grenades.view.unit_index);
	real_matrix4x3 from, place;
	int type = vr_grenades.type, live = 0, k;
	float seconds;

	*before = 0;
	if (!vr_active() || !unit || unit->object.parent_object_index != NONE)
		return NONE;
	if (index < VR_HAND_COUNT)
	{
		int held = vr_input_grenade(index, &type, &live, &seconds);

		/* (a live one it caught: vr_catch_live.c) */
		if (!held && vr_catch_type(index) != NONE)
		{
			type = vr_catch_type(index);
			seconds = VR_GRENADE_COMES;
			held = VR_GRENADE_BUTTON;
		}
		if (!held || !vr_grenades.view.grip_valid[index])
			return NONE;
		place = vr_grenades.view.grips[index];
		if (seconds < VR_GRENADE_COMES && vr_grenades.from[index] != NONE)
		{
			vr_grenades_hung(vr_grenades.from[index], &from);
			vr_grenades_between(&from, &place, seconds / VR_GRENADE_COMES, &place);
		}
		/* (the button's is thrown as it is let go: live from the first) */
		live |= held == VR_GRENADE_BUTTON;
		*before = 1;
	}
	else if (index < 2 * VR_HAND_COUNT)
	{
		struct vr_grenade_flight const *flight = &vr_grenades.flights[index - VR_HAND_COUNT];
		int home = vr_grenades_place(index - VR_HAND_COUNT, FALSE);

		if (!(flight->seconds > 0.0f))
			return NONE;
		type = flight->type;
		vr_grenades_hung(home == NONE ? index & 1 : home, &from);
		vr_grenades_between(&flight->from, &from, 1.0f - flight->seconds / VR_GRENADE_GOES, &place);
	}
	else if (index >= VR_RENDER_GRENADES || !vr_grenades.full[index - 2 * VR_HAND_COUNT] ||
		!vr_grenades_hung(index - 2 * VR_HAND_COUNT, &place))
	{
		return NONE;
	}
	for (k = 0; k < 4; k++)
		functions[k] = live ? 1.0f : 0.0f;
	return vr_grenades_model(type, &place, matrices);
}

#endif
