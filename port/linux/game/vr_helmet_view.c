/*
VR_HELMET_VIEW.C

The helmet off the head (vr_helmet.c has the hands). It is the player's own:
the part of the biped's model that hangs on its head's node, drawn with every
other node drawn together to nothing inside it, so that it is whole, with its
visor, in the armour's colour, and nothing of it is ours to ship.

The model is a shell with no inside. Its back faces are drawn first, unlit, so
that the hollow under it is dark and not empty.

A body without a helmet: the model has no head under it. The player's own body
is drawn without one anyway, and what is left to see is its shadow, whose head
is drawn as small as a man's is in such a helmet (vr_helmet_bare).
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "halo_vr.h"
#include "vr_body.h"
#include "vr_helmet_view.h"
#include "vr_input.h"
#include "cutscene/cinematics.h"
#include "models/model_definitions.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "render/render.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"

#include <math.h>
#include <string.h>

/* ---------- constants */

/* the eyes from the head's node, standing (world units: 0.08 m ahead of it,
behind the visor, and 0.13 above) */
#define VR_HELMET_EYES_AHEAD 0.026f
#define VR_HELMET_EYES_ABOVE 0.044f
/* the nodes that are not the head's, and a head without its helmet, of its
size with it */
#define VR_HELMET_NOTHING 0.0001f
#define VR_HELMET_BARE 0.62f
/* at the hip, from the pelvis along its own axes (the biped's: up, ahead,
left; world units), the eyes' place in it: clear of the thigh, and turned to
face out a little */
#define VR_HELMET_HIP_UP 0.03f
#define VR_HELMET_HIP_FORWARD 0.03f
#define VR_HELMET_HIP_ASIDE 0.098f
#define VR_HELMET_HIP_TURNED 0.5f

/* ---------- globals */

static struct
{
	long unit_index;
	real_matrix4x3 pose;
} vr_helmet_view = { NONE };

/* first_person_legs.c, d3d8_gl.c */
boolean first_person_legs_hips(long object_index, real_matrix4x3 *hips);
void halo_vr_mirror_winding(int mirrored);

/* ---------- code */

void vr_helmet_view_frame(
	long unit_index,
	real_matrix4x3 const *pose)
{
	vr_helmet_view.unit_index = unit_index;
	vr_helmet_view.pose = *pose;
}

/* the unit's model with the head it has (NULL: it has none, or its head is no
helmet: another's body in a mod's level) */
static struct vr_body_model const *vr_helmet_model(
	struct unit_datum const *unit)
{
	long model_index = unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ?
		object_definition_get(unit->definition_index)->object.model.index : NONE;
	struct vr_body_model const *bones;

	if (model_index == NONE || !strstr(tag_get_name(model_index), "cyborg"))
		return NULL;
	bones = vr_body_model_get(model_index, (short)model_definition_get(model_index)->nodes.count);
	return bones && bones->head != NONE ? bones : NULL;
}

int vr_render_helmet_known(
	void)
{
	return vr_render_walking() && !cinematic_in_progress() &&
		vr_helmet_model(unit_try_and_get(vr_helmet_view.unit_index)) != NULL;
}

int vr_render_helmet_off(
	void)
{
	int state = vr_input_helmet()->state;

	return vr_active() && state != VR_HELMET_WORN && state != VR_HELMET_PULLED;
}

int vr_render_wrist_wanted(
	void)
{
	char const *wrist = config_string("vr.wrist");

	return !strcmp(wrist, "always") || (!strcmp(wrist, "helmet") && vr_render_helmet_off());
}

void vr_helmet_bare(
	long unit_index,
	short head,
	real_matrix4x3 *nodes)
{
	if (unit_index == vr_helmet_view.unit_index && head != NONE && vr_render_helmet_off())
		nodes[head].scale *= VR_HELMET_BARE;
}

long vr_render_helmet(
	long unit_index,
	real_matrix4x3 *matrices,
	int *before)
{
	struct unit_datum const *unit = unit_try_and_get(unit_index);
	struct vr_body_model const *bones;
	real_matrix4x3 pose = vr_helmet_view.pose, local, head;
	short index;

	if (!vr_render_helmet_off() || unit_index != vr_helmet_view.unit_index || !(bones = vr_helmet_model(unit)))
		return NONE;
	*before = vr_input_helmet()->state != VR_HELMET_HUNG;
	if (!*before)
	{
		boolean left = vr_input_helmet()->side == VR_HAND_LEFT;
		real_matrix4x3 hips;
		real_vector3d forward, up;
		real_point3d on;

		if (!first_person_legs_hips(unit_index, &hips))
			return NONE;
		set_real_vector3d(&forward, 0.0f, (real)cos(VR_HELMET_HIP_TURNED),
			(real)sin(VR_HELMET_HIP_TURNED) * (left ? 1.0f : -1.0f));
		set_real_vector3d(&up, 1.0f, 0.0f, 0.0f);
		set_real_point3d(&on, VR_HELMET_HIP_UP, VR_HELMET_HIP_FORWARD,
			left ? VR_HELMET_HIP_ASIDE : -VR_HELMET_HIP_ASIDE);
		matrix4x3_from_point_and_vectors(&local, &on, &forward, &up);
		matrix4x3_multiply(&hips, &local, &pose);
	}
	/* (the head's node as the model stands, from its eyes) */
	head = bones->rest[bones->head];
	set_real_point3d(&head.position, -VR_HELMET_EYES_AHEAD, 0.0f, -VR_HELMET_EYES_ABOVE);
	matrix4x3_multiply(&pose, &head, &head);
	for (index = 0; index < bones->node_count; index++)
	{
		matrices[index] = head;
		if (index != bones->head)
			matrices[index].scale = VR_HELMET_NOTHING;
	}
	return bones->model_index;
}

void vr_render_helmet_inside(
	int drawing)
{
	halo_vr_mirror_winding(drawing && VR_RENDER_WORLD());
}

#endif
