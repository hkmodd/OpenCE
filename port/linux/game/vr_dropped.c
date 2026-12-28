/*
VR_DROPPED.C

The magazines a headset's player lets fall: the old one let go or pushed out
by the new, and with a weapon in each hand the one a whip flings out of the
weapon (vr_input.c, VR_WHIP_). Each is the weapon's own first-person model
with nothing of it but the magazine, in the world and at its size, and falls
as vr_drop.c has it, from where it was and as it moved. It strikes with the
sound the weapon strikes the ground with, quietly; it goes once the player
looks elsewhere, or VR_DROPPED_MOST more have fallen.

They are this machine's alone: no object of the game's, nothing sent.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "halo_vr.h"
#include "object_mesh.h"
#include "vr_arms.h"
#include "vr_drop.h"
#include "vr_dropped.h"
#include "vr_magazine.h"
#include "vr_math.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "models/model_animation_definitions.h"
#include "models/model_definitions.h"
#include "objects/objects.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "tag_files/tag_groups.h"

#include <math.h>
#include <string.h>

/* ---------- constants */

#define VR_DROPPED_MOST VR_RENDER_DROPPED
#define VR_DROPPED_SHAPES 4
/* it stays at least this long, and goes unseen: this far from the gaze (a
cosine) */
#define VR_DROPPED_STAYS 10.0f
#define VR_DROPPED_UNSEEN 0.35f
/* it is heard from this hard a blow (metres a second), at most so loud, as
of a blow this hard, and not again within a moment */
#define VR_DROPPED_HEARD 0.8f
#define VR_DROPPED_LOUD 0.35f
#define VR_DROPPED_HARD 5.0f
#define VR_DROPPED_QUIET 0.12f
/* flung: down out of the weapon and ahead, where it is seen (metres a
second), and tumbling (radians) */
#define VR_DROPPED_FLUNG 1.6f
#define VR_DROPPED_AHEAD 1.8f
#define VR_DROPPED_TUMBLES 9.0f
#define VR_DROPPED_TURNS 2.0f
/* the animation's magazine has left the weapon, and is in it (metres); the
reload begins within this long, or does not (seconds) */
#define VR_DROPPED_OUT 0.06f
#define VR_DROPPED_IN 0.015f
#define VR_DROPPED_WAIT 0.5f

/* ---------- globals */

struct vr_dropped_magazine
{
	struct vr_drop drop;
	long model_index, sound_index;
	real quiet;
	real scale;
	short count;
	/* the model's nodes from the magazine's (those not of it: no size) */
	real_matrix4x3 local[MAXIMUM_NODES_PER_MODEL];
};

static struct
{
	struct vr_dropped_magazine magazines[VR_DROPPED_MOST];
	short next;
	/* the magazine's box in each model, by the definition's index */
	struct
	{
		boolean known;
		long model_index;
		struct vr_drop_shape shape;
	} shapes[VR_DROPPED_SHAPES];
	short next_shape;
	struct vr_drop_hand hands[NUMBER_OF_VR_DROPPED_HANDS];
	/* a weapon whose magazine was flung: which, where its magazine sits,
	whether the animation's has left, and how long ago */
	struct
	{
		boolean hidden, away;
		long weapon_index;
		real_point3d home;
		real waited;
	} flung[NUMBER_OF_VR_DROPPED_HANDS];
} vr_dropped;

/* ---------- private code */

static int vr_dropped_hit(
	void *data,
	float const from[3],
	float const along[3],
	float point[3],
	float normal[3])
{
	struct collision_result collision;
	real_point3d start;
	real_vector3d vector;
	int k;

	(void)data;
	for (k = 0; k < 3; k++)
	{
		start.n[k] = from[k];
		vector.n[k] = along[k];
	}
	if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit),
		&start, &vector, NONE, &collision))
	{
		return 0;
	}
	for (k = 0; k < 3; k++)
	{
		point[k] = collision.point.n[k];
		normal[k] = collision.plane.n.n[k];
	}
	return 1;
}

/* the graph's nodes that are the magazine's or under it; its own, or NONE */
static short vr_dropped_nodes(
	struct animation_graph *graph,
	short count,
	boolean *of_magazine)
{
	short parents[MAXIMUM_NODES_PER_ANIMATION];
	short top = vr_magazine_find(graph, count), index;

	if (top == NONE)
		return NONE;
	vr_arms_graph_parents(graph, count, parents);
	for (index = 0; index < count; index++)
		of_magazine[index] = index == top || (parents[index] != NONE && of_magazine[parents[index]]);
	return top;
}

/* the box about the magazine, from its node */
static void vr_dropped_shape(
	long model_index,
	boolean const *of_magazine,
	short top,
	struct vr_drop_shape *shape)
{
	struct object_mesh const *mesh;
	real_point3d low, high;
	boolean any = FALSE;
	long vertex;
	short index;
	int k;

	for (index = 0; index < VR_DROPPED_SHAPES; index++)
	{
		if (vr_dropped.shapes[index].known && vr_dropped.shapes[index].model_index == model_index)
		{
			*shape = vr_dropped.shapes[index].shape;
			return;
		}
	}
	mesh = object_mesh_of_model(model_index);
	for (vertex = 0; mesh && top < mesh->node_count && vertex < mesh->vertex_count; vertex++)
	{
		struct object_mesh_vertex const *at = &mesh->vertices[vertex];
		real_point3d place;

		if (at->nodes[0] >= mesh->node_count || !of_magazine[at->nodes[0]])
			continue;
		matrix4x3_transform_point(&mesh->inverse[top], &at->position, &place);
		for (k = 0; k < 3; k++)
		{
			low.n[k] = any ? MIN(low.n[k], place.n[k]) : place.n[k];
			high.n[k] = any ? MAX(high.n[k], place.n[k]) : place.n[k];
		}
		any = TRUE;
	}
	for (k = 0; k < 3; k++)
	{
		/* (no mesh: a magazine's size) */
		shape->middle[k] = any ? 0.5f * (low.n[k] + high.n[k]) : 0.0f;
		shape->half[k] = any ? 0.5f * (high.n[k] - low.n[k]) : 0.02f * VR_UNITS_PER_METRE;
		if (shape->half[k] < 0.004f * VR_UNITS_PER_METRE)
			shape->half[k] = 0.004f * VR_UNITS_PER_METRE;
	}
	index = vr_dropped.next_shape;
	vr_dropped.next_shape = (short)((index + 1) % VR_DROPPED_SHAPES);
	vr_dropped.shapes[index].known = TRUE;
	vr_dropped.shapes[index].model_index = model_index;
	vr_dropped.shapes[index].shape = *shape;
}

static void vr_dropped_new(
	long weapon_index,
	struct animation_graph *graph,
	real_matrix4x3 const *matrices,
	short count,
	float const velocity[3],
	real tumbles)
{
	struct weapon_datum *weapon = weapon_try_and_get(weapon_index);
	struct weapon_definition *definition = weapon ? weapon_definition_get(weapon->definition_index) : NULL;
	long model_index = definition ? definition->weapon.interface_definition.first_person_model.index : NONE;
	struct model *model = model_index == NONE ? NULL : model_definition_get(model_index);
	boolean of_magazine[MAXIMUM_NODES_PER_ANIMATION], of_model[OBJECT_MESH_MAXIMUM_NODES];
	short top = vr_dropped_nodes(graph, count, of_magazine), model_top = NONE, index, node;
	struct vr_dropped_magazine *magazine;
	struct vr_drop_shape shape;
	float axes[3][3], spin[3], origin[3];
	int k;

	if (!model || top == NONE || model->nodes.count < 1 || model->nodes.count > MAXIMUM_NODES_PER_MODEL ||
		model->nodes.count > OBJECT_MESH_MAXIMUM_NODES)
	{
		return;
	}
	magazine = &vr_dropped.magazines[vr_dropped.next];
	memset(magazine, 0, sizeof(*magazine));
	/* (the model's nodes are the graph's of the same names) */
	for (index = 0; index < model->nodes.count; index++)
	{
		char const *name = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node)->name;

		for (node = 0; node < count && strcmp(vr_arms_graph_node_name(graph, node), name); node++)
		{
		}
		of_model[index] = node < count && of_magazine[node];
		vr_arms_detach(&matrices[top], &matrices[of_model[index] ? node : top], &magazine->local[index]);
		if (!of_model[index])
			magazine->local[index].scale = 0.0f;
		else if (node == top)
			model_top = index;
	}
	if (model_top == NONE)
		return;
	vr_dropped_shape(model_index, of_model, model_top, &shape);
	magazine->scale = matrices[top].scale;
	for (k = 0; k < 3; k++)
	{
		axes[0][k] = matrices[top].forward.n[k];
		axes[1][k] = matrices[top].left.n[k];
		axes[2][k] = matrices[top].up.n[k];
		origin[k] = matrices[top].position.n[k];
		shape.middle[k] *= magazine->scale;
		shape.half[k] *= magazine->scale;
	}
	/* (over its side to side, as it goes out nose or tail first) */
	for (k = 0; k < 3; k++)
		spin[k] = axes[1][k] * tumbles + axes[2][k] * tumbles * 0.3f;
	vr_drop_let(&magazine->drop, &shape, origin, (float const (*)[3])axes, velocity, spin);
	magazine->model_index = model_index;
	magazine->sound_index = definition->item.collision_sound.index;
	magazine->count = (short)model->nodes.count;
	vr_dropped.next = (short)((vr_dropped.next + 1) % VR_DROPPED_MOST);
}

/* ---------- public code */

void vr_dropped_reset(
	void)
{
	memset(&vr_dropped, 0, sizeof(vr_dropped));
}

void vr_dropped_update(
	real seconds,
	real_point3d const *eye,
	real_vector3d const *gaze)
{
	short index;

	for (index = 0; index < VR_DROPPED_MOST; index++)
	{
		struct vr_dropped_magazine *magazine = &vr_dropped.magazines[index];
		float struck;

		if (!magazine->drop.live)
			continue;
		struck = vr_drop_move(&magazine->drop, seconds, VR_UNITS_PER_METRE, vr_dropped_hit, NULL);
		magazine->quiet -= seconds;
		if (struck > VR_DROPPED_HEARD && magazine->quiet <= 0.0f && magazine->sound_index != NONE)
		{
			struct sound_location location;
			real loud = struck / VR_DROPPED_HARD;
			int k;

			memset(&location, 0, sizeof(location));
			for (k = 0; k < 3; k++)
				location.position.n[k] = magazine->drop.middle[k];
			location.forward.k = 1.0f;
			scenario_location_from_point(&location.game_location, &location.position);
			unattached_impulse_sound_new(magazine->sound_index, &location,
				VR_DROPPED_LOUD * (loud < 1.0f ? loud : 1.0f));
			magazine->quiet = VR_DROPPED_QUIET;
		}
		if (magazine->drop.seconds > VR_DROPPED_STAYS)
		{
			float away = 0.0f, along = 0.0f;
			int k;

			for (k = 0; k < 3; k++)
			{
				float to = magazine->drop.middle[k] - eye->n[k];

				away += to * to;
				along += to * gaze->n[k];
			}
			if (along < VR_DROPPED_UNSEEN * (float)sqrt(away))
				magazine->drop.live = 0;
		}
	}
}

void vr_dropped_moves(
	short whose,
	struct animation_graph *graph,
	real_matrix4x3 const *matrices,
	short count,
	real seconds)
{
	short top = matrices ? vr_magazine_find(graph, count) : NONE;

	vr_drop_hand_moves(&vr_dropped.hands[whose], top != NONE ? matrices[top].position.n : NULL, seconds,
		VR_UNITS_PER_METRE);
}

void vr_dropped_fall(
	short whose,
	long weapon_index,
	struct animation_graph *graph,
	real_matrix4x3 const *matrices,
	short count)
{
	vr_dropped_new(weapon_index, graph, matrices, count, vr_dropped.hands[whose].velocity, VR_DROPPED_TURNS);
}

void vr_dropped_fling(
	short whose,
	long weapon_index,
	struct animation_graph *graph,
	real_matrix4x3 const *matrices,
	short count)
{
	short parents[MAXIMUM_NODES_PER_ANIMATION];
	short top = vr_magazine_find(graph, count);
	real_matrix4x3 local;
	float velocity[3];
	int k;

	if (top == NONE)
		return;
	vr_arms_graph_parents(graph, count, parents);
	if (parents[top] == NONE)
		return;
	for (k = 0; k < 3; k++)
	{
		velocity[k] = vr_dropped.hands[whose].fastest[k] + (matrices[parents[top]].forward.n[k] * VR_DROPPED_AHEAD -
			matrices[parents[top]].up.n[k] * VR_DROPPED_FLUNG) * VR_UNITS_PER_METRE;
	}
	vr_dropped_new(weapon_index, graph, matrices, count, velocity, VR_DROPPED_TUMBLES);
	vr_arms_detach(&matrices[parents[top]], &matrices[top], &local);
	vr_dropped.flung[whose].hidden = TRUE;
	vr_dropped.flung[whose].away = FALSE;
	vr_dropped.flung[whose].weapon_index = weapon_index;
	vr_dropped.flung[whose].home = local.position;
	vr_dropped.flung[whose].waited = 0.0f;
}

void vr_dropped_hide(
	short whose,
	long weapon_index,
	struct animation_graph *graph,
	real_matrix4x3 *matrices,
	short count,
	boolean idle,
	real seconds)
{
	short parents[MAXIMUM_NODES_PER_ANIMATION];
	boolean of_magazine[MAXIMUM_NODES_PER_ANIMATION];
	real_matrix4x3 local;
	float apart = 0.0f;
	short top, index;
	int k;

	if (!vr_dropped.flung[whose].hidden)
		return;
	vr_dropped.flung[whose].waited += seconds;
	top = vr_dropped_nodes(graph, count, of_magazine);
	if (top != NONE)
		vr_arms_graph_parents(graph, count, parents);
	if (vr_dropped.flung[whose].weapon_index != weapon_index || top == NONE || parents[top] == NONE ||
		(idle && vr_dropped.flung[whose].waited > VR_DROPPED_WAIT))
	{
		vr_dropped.flung[whose].hidden = FALSE;
		return;
	}
	vr_arms_detach(&matrices[parents[top]], &matrices[top], &local);
	for (k = 0; k < 3; k++)
	{
		float to = local.position.n[k] - vr_dropped.flung[whose].home.n[k];

		apart += to * to;
	}
	apart = (float)sqrt(apart) / VR_UNITS_PER_METRE;
	if (apart > VR_DROPPED_OUT)
		vr_dropped.flung[whose].away = TRUE;
	else if (vr_dropped.flung[whose].away && apart < VR_DROPPED_IN)
	{
		vr_dropped.flung[whose].hidden = FALSE;
		return;
	}
	for (index = 0; index < count; index++)
	{
		if (of_magazine[index])
			matrices[index].scale = 0.0f;
	}
}

long vr_render_dropped(
	short index,
	real_matrix4x3 *matrices)
{
	struct vr_dropped_magazine const *magazine;
	real_matrix4x3 place;
	float origin[3];
	short node;
	int k;

	if (index < 0 || index >= VR_DROPPED_MOST || !vr_dropped.magazines[index].drop.live)
		return NONE;
	magazine = &vr_dropped.magazines[index];
	vr_drop_origin(&magazine->drop, origin);
	place.scale = magazine->scale;
	for (k = 0; k < 3; k++)
	{
		place.forward.n[k] = magazine->drop.axes[0][k];
		place.left.n[k] = magazine->drop.axes[1][k];
		place.up.n[k] = magazine->drop.axes[2][k];
		place.position.n[k] = origin[k];
	}
	for (node = 0; node < magazine->count; node++)
		vr_arms_attach(&place, &magazine->local[node], &matrices[node]);
	return magazine->model_index;
}

#endif
