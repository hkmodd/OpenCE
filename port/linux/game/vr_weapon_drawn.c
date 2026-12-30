/*
VR_WEAPON_DRAWN.C

Where the surface of a first-person weapon is, as its animation poses it: what
vr_view.c holds a map's own weapon by that has no marker at its muzzle
(vr_weapon_places.c), and what the survey measures the others against
(vr_survey.c). The model's nodes are found in the weapon's animation graph by
their names, as the game finds them.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "interface/first_person_weapons.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "models/model_animation_definitions.h"
#include "models/model_definitions.h"
#include "objects/objects.h"
#include "tag_files/tag_groups.h"
#include "object_mesh.h"
#include "vr_arms.h"
#include "vr_weapon_drawn.h"

#include <math.h>
#include <string.h>

/* an end of it is what is within this of its furthest point (world units:
2 cm) */
#define VR_DRAWN_END 0.0066f
#define VR_DRAWN_WAYS 2

boolean vr_weapon_drawn(
	short weapon,
	long weapon_index,
	real_matrix4x3 const *matrices,
	short node_count,
	real_point3d const *const *places,
	real *away,
	short count,
	real_vector3d const *ways,
	real_point3d *ends,
	short way_count)
{
	struct weapon_definition const *definition = weapon_definition_get(object_get(weapon_index)->definition_index);
	long model_index = definition->weapon.interface_definition.first_person_model.index;
	struct object_mesh const *mesh = model_index == NONE ? NULL : object_mesh_of_model(model_index);
	struct model *model = mesh ? model_definition_get(model_index) : NULL;
	struct animation_graph *graph = first_person_weapon_get_animation_graph(weapon);
	short to[OBJECT_MESH_MAXIMUM_NODES], nodes, node, index, pass;
	real furthest[VR_DRAWN_WAYS];
	real_vector3d sum[VR_DRAWN_WAYS];
	long vertex, met = 0, by[VR_DRAWN_WAYS];

	if (!mesh || !graph || !matrices || way_count > VR_DRAWN_WAYS)
		return FALSE;
	nodes = (short)MIN(mesh->node_count, model->nodes.count);
	for (node = 0; node < nodes; node++)
	{
		char const *name = TAG_BLOCK_GET_ELEMENT(&model->nodes, node, struct model_node)->name;

		to[node] = NONE;
		for (index = 0; index < node_count && to[node] == NONE; index++)
		{
			if (!strcmp(vr_arms_graph_node_name(graph, index), name))
				to[node] = index;
		}
	}
	csmemset(sum, 0, sizeof(sum));
	csmemset(by, 0, sizeof(by));
	/* (the furthest each way first, then the middle of what is beside it) */
	for (pass = 0; pass < 2; pass++)
	{
		for (vertex = 0; vertex < mesh->vertex_count; vertex++)
		{
			struct object_mesh_vertex const *at = &mesh->vertices[vertex];
			real_point3d local, place;

			if (at->nodes[0] >= nodes || to[at->nodes[0]] == NONE)
				continue;
			matrix4x3_transform_point(&mesh->inverse[at->nodes[0]], &at->position, &local);
			matrix4x3_transform_point(&matrices[to[at->nodes[0]]], &local, &place);
			for (index = 0; pass == 0 && index < count; index++)
			{
				real distance = distance_squared3d(&place, places[index]);

				away[index] = met ? MIN(away[index], distance) : distance;
			}
			for (index = 0; index < way_count; index++)
			{
				real along = place.x * ways[index].i + place.y * ways[index].j + place.z * ways[index].k;

				if (pass == 0)
				{
					furthest[index] = met ? MAX(furthest[index], along) : along;
				}
				else if (along >= furthest[index] - VR_DRAWN_END)
				{
					sum[index].i += place.x;
					sum[index].j += place.y;
					sum[index].k += place.z;
					by[index]++;
				}
			}
			if (pass == 0)
				met++;
		}
		if (!met)
			return FALSE;
	}
	for (index = 0; index < count; index++)
		away[index] = (real)sqrt(away[index]);
	for (index = 0; index < way_count; index++)
	{
		ends[index].x = sum[index].i / (real)by[index];
		ends[index].y = sum[index].j / (real)by[index];
		ends[index].z = sum[index].k / (real)by[index];
	}
	return TRUE;
}

#endif
