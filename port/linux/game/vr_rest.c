/*
VR_REST.C

A first-person weapon as it is held at rest, from its camera. In the left hand
the arms are mirrored and the weapon is not, but how an animation moves it from
its rest is (vr_view.c's vr_arms_mirror); and where a weapon lies in the palm is
its rest's (vr_weapon_learn). The rest was what the weapon was seen in, idle:
one never held before had none while it was drawn the first time, which the left
hand did with the right's movement, the weapon off its palm.

So a weapon not seen idle yet has the rest its animations give: its idle one's
first frame, with the rounds that are in it (the needler's needles).
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "interface/first_person_weapons.h"
#include "models/model_animation_definitions.h"
#include "render/render_cameras.h"
#include "vr_arms.h"
#include "vr_rest.h"

/* the weapon in hand's, and the other hand's (dual_wield.c) */
static struct vr_weapon_rest
{
	long weapon_index;
	short count;
	real_matrix4x3 nodes[MAXIMUM_NODES_PER_ANIMATION];
} vr_rests[2] = { { NONE }, { NONE } };

/* the nodes from the weapon's camera, as its animations have them at rest */
static boolean vr_rest_animated(
	short weapon,
	real_matrix4x3 *nodes,
	short count)
{
	struct animation_graph *graph = first_person_weapon_get_animation_graph(weapon);
	real_orientation orientations[MAXIMUM_NODES_PER_ANIMATION];
	short parents[MAXIMUM_NODES_PER_ANIMATION];

	if (!graph || count <= 0 || count > MAXIMUM_NODES_PER_ANIMATION ||
		first_person_weapon_rest_orientations(weapon, orientations) != count)
	{
		return FALSE;
	}
	vr_arms_graph_parents(graph, count, parents);
	vr_arms_from_orientations(orientations, parents, count, nodes);
	return TRUE;
}

void vr_rest_learn(
	short weapon,
	struct render_camera const *camera,
	long weapon_index,
	real_matrix4x3 const *matrices,
	short count)
{
	struct vr_weapon_rest *rest = &vr_rests[weapon >= FIRST_PERSON_WEAPON_OTHER_HAND];
	real_matrix4x3 from_camera;
	short index;

	if (weapon_index == NONE || count <= 0 || count > MAXIMUM_NODES_PER_ANIMATION)
		return;
	if (first_person_weapon_idle(weapon))
	{
		matrix4x3_from_point_and_vectors(&from_camera, &camera->position, &camera->forward, &camera->up);
		for (index = 0; index < count; index++)
			vr_arms_detach(&from_camera, &matrices[index], &rest->nodes[index]);
	}
	else if ((rest->weapon_index == weapon_index && rest->count == count) ||
		!vr_rest_animated(weapon, rest->nodes, count))
	{
		return;
	}
	rest->weapon_index = weapon_index;
	rest->count = count;
}

real_matrix4x3 const *vr_rest_nodes(
	short weapon,
	long weapon_index,
	short count)
{
	struct vr_weapon_rest const *rest = &vr_rests[weapon >= FIRST_PERSON_WEAPON_OTHER_HAND];

	return rest->weapon_index == weapon_index && rest->count == count ? rest->nodes : NULL;
}

boolean vr_rest_pose(
	short weapon,
	struct render_camera const *camera,
	real_matrix4x3 *matrices,
	short count)
{
	real_matrix4x3 from_camera;
	short index;

	if (!vr_rest_animated(weapon, matrices, count))
		return FALSE;
	matrix4x3_from_point_and_vectors(&from_camera, &camera->position, &camera->forward, &camera->up);
	for (index = 0; index < count; index++)
	{
		real_matrix4x3 local = matrices[index];

		vr_arms_attach(&from_camera, &local, &matrices[index]);
	}
	return TRUE;
}

void vr_rest_reset(
	void)
{
	vr_rests[0].weapon_index = vr_rests[1].weapon_index = NONE;
}

#endif
