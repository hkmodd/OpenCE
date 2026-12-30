/*
VR_SOLID_WORLD.C

What a headset's hands and the weapons in them stop at (display.vr,
vr.solid_hands): the level, the scenery, the vehicles, the doors and the other
devices, and each other. vr_solid.c has how; here is what is near them, asked
of the game's own collision (the faces and the edges in a sphere about them,
as a biped that walks asks), the shape of each weapon, from its first-person
model as it rests in the hand, and what is felt and heard.

Not the bipeds, which a hand strikes; nor what lies about: a hand takes it. A
surface that is not seen (a level's end, a ledge's guard) stops no hand. This
machine's alone: the others are sent where the hands are drawn.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "halo_vr.h"
#include "object_mesh.h"
#include "vr_arms.h"
#include "vr_math.h"
#include "vr_rest.h"
#include "vr_solid.h"
#include "vr_solid_world.h"
#include "game/game_globals.h"
#include "interface/first_person_weapons.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "models/model_animation_definitions.h"
#include "models/model_definitions.h"
#include "objects/objects.h"
#include "physics/collision_features.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "tag_files/tag_groups.h"

#include <math.h>
#include <string.h>

/* ---------- constants */

/* (collision_bsp.c's) */
enum
{
	_vr_solid_surface_two_sided_bit = 0,
	_vr_solid_surface_invisible_bit = 1
};

#define VR_SOLID_STOPS (FLAG(_collision_test_front_facing_surfaces_bit) | \
	FLAG(_collision_test_ignore_invisible_surfaces_bit) | FLAG(_collision_test_structure_bit) | \
	FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_vehicles_bit) | \
	FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit) | \
	FLAG(_collision_test_objects_controls_bit))
#define VR_SOLID_FACES 128
#define VR_SOLID_EDGES 128
/* what is this near the hands is looked at (metres) */
#define VR_SOLID_NEAR 0.10f
/* the view turned or moved by more than this at once (radians, metres a
frame): the hands start over */
#define VR_SOLID_CUT_TURN 0.17f
#define VR_SOLID_CUT 0.6f
/* a closed hand, and the forearm behind it, down the grip's wrist: from and to
(metres; their radii) */
#define VR_SOLID_FIST 0.042f
#define VR_SOLID_FOREARM 0.035f
#define VR_SOLID_WRIST 0.08f
#define VR_SOLID_ELBOW 0.26f
/* the weapons whose shapes are kept, and the points each is learnt from */
#define VR_SOLID_SHAPES 12
#define VR_SOLID_POINTS 4096
#define VR_SOLID_WEAPON_RODS 3
/* a touch is felt: at least so strong, stronger by this for each metre a
second it came at, at most so; this long; and not again within a moment
(seconds) */
#define VR_SOLID_FELT 0.10f
#define VR_SOLID_FELT_BY 0.22f
#define VR_SOLID_FELT_MOST 0.6f
#define VR_SOLID_FELT_SECONDS 0.02f
#define VR_SOLID_FELT_QUIET 0.12f
/* ... and sliding on it, faster than this (metres a second), a faint grain */
#define VR_SOLID_SCRAPES 0.12f
#define VR_SOLID_SCRAPE 0.05f
#define VR_SOLID_SCRAPE_BY 0.06f
#define VR_SOLID_SCRAPE_SECONDS 0.012f
#define VR_SOLID_SCRAPE_EVERY 0.05f
/* a weapon is heard from this hard a touch (metres a second), as loud as when
it falls at this, at most so, and not again within a moment */
#define VR_SOLID_HEARD 0.7f
#define VR_SOLID_HARD 4.0f
#define VR_SOLID_LOUD 0.35f
#define VR_SOLID_HEARD_QUIET 0.25f

/* ---------- globals */

static struct
{
	struct vr_solid solid;
	/* the last frame's: is known, the head, where ahead was */
	boolean known;
	real_point3d head;
	real heading, metre;
	/* a weapon type's rods, from its camera (its model's metres) */
	struct
	{
		boolean known;
		long definition_index;
		int count;
		struct vr_solid_rod rods[VR_SOLID_WEAPON_RODS];
	} shapes[VR_SOLID_SHAPES];
	short next_shape;
	struct vr_solid_face faces[VR_SOLID_FACES];
	struct vr_solid_edge edges[VR_SOLID_EDGES];
	/* until each is felt, scrapes and is heard again */
	real felt[VR_HAND_COUNT], scraped[VR_HAND_COUNT], heard;
} vr_solids;

/* what vr_solid_clear asks from */
static struct
{
	long unit_index;
	real metre;
	real_point3d head;
} vr_solid_asks;

/* ---------- private code */

/* the solver's axes are LOCAL space's for a player who faces the world's
ahead: right, up, back, in metres from the head */
static void vr_solid_from_world(
	real_point3d const *point,
	float out[3])
{
	out[0] = -(point->y - vr_solid_asks.head.y) / vr_solid_asks.metre;
	out[1] = (point->z - vr_solid_asks.head.z) / vr_solid_asks.metre;
	out[2] = -(point->x - vr_solid_asks.head.x) / vr_solid_asks.metre;
}

static void vr_solid_to_world(
	float const place[3],
	real_point3d *point)
{
	point->x = vr_solid_asks.head.x - place[2] * vr_solid_asks.metre;
	point->y = vr_solid_asks.head.y - place[0] * vr_solid_asks.metre;
	point->z = vr_solid_asks.head.z + place[1] * vr_solid_asks.metre;
}

static int vr_solid_clear(
	void *context,
	float const from[3],
	float const to[3])
{
	struct collision_result collision;
	real_point3d start, end;
	real_vector3d way;

	(void)context;
	vr_solid_to_world(from, &start);
	vr_solid_to_world(to, &end);
	vector_from_points3d(&start, &end, &way);
	return !collision_test_vector(VR_SOLID_STOPS, &start, &way, vr_solid_asks.unit_index, &collision);
}

/* the rods of a weapon's model as it rests in the hand, from its camera */
static int vr_solid_shape_get(
	long weapon_index,
	short weapon,
	struct vr_solid_rod const **rods)
{
	static float points[VR_SOLID_POINTS][3];
	static float const none[3];
	long definition_index = object_get(weapon_index)->definition_index;
	struct animation_graph *graph = first_person_weapon_get_animation_graph(weapon);
	short nodes = graph ? (short)graph->nodes.count : 0, index, node;
	real_matrix4x3 const *rest = nodes > 0 ? vr_rest_nodes(weapon, weapon_index, nodes) : NULL;
	short of_graph[OBJECT_MESH_MAXIMUM_NODES];
	struct object_mesh const *mesh;
	struct model *model;
	long model_index, vertex, step;
	int count = 0;

	for (index = 0; index < VR_SOLID_SHAPES; index++)
	{
		if (vr_solids.shapes[index].known && vr_solids.shapes[index].definition_index == definition_index)
		{
			*rods = vr_solids.shapes[index].rods;
			return vr_solids.shapes[index].count;
		}
	}
	*rods = NULL;
	model_index = weapon_definition_get(definition_index)->weapon.interface_definition.first_person_model.index;
	/* (not drawn yet: its rest is not known) */
	if (!rest || model_index == NONE)
		return 0;
	index = vr_solids.next_shape;
	vr_solids.next_shape = (short)((vr_solids.next_shape + 1) % VR_SOLID_SHAPES);
	vr_solids.shapes[index].known = TRUE;
	vr_solids.shapes[index].definition_index = definition_index;
	vr_solids.shapes[index].count = 0;
	mesh = object_mesh_of_model(model_index);
	model = model_definition_get(model_index);
	if (mesh && mesh->node_count <= model->nodes.count)
	{
		for (node = 0; node < mesh->node_count; node++)
		{
			char const *name = TAG_BLOCK_GET_ELEMENT(&model->nodes, node, struct model_node)->name;

			of_graph[node] = 0;
			while (of_graph[node] < nodes && strcmp(vr_arms_graph_node_name(graph, of_graph[node]), name))
				of_graph[node]++;
		}
		step = 1 + mesh->vertex_count / VR_SOLID_POINTS;
		for (vertex = 0; vertex < mesh->vertex_count && count < VR_SOLID_POINTS; vertex += step)
		{
			struct object_mesh_vertex const *at = &mesh->vertices[vertex];
			real_point3d place, from_camera;

			node = at->nodes[0];
			if (node >= mesh->node_count || of_graph[node] >= nodes)
				continue;
			matrix4x3_transform_point(&mesh->inverse[node], &at->position, &place);
			matrix4x3_transform_point(&rest[of_graph[node]], &place, &from_camera);
			points[count][0] = -from_camera.y / VR_UNITS_PER_METRE;
			points[count][1] = from_camera.z / VR_UNITS_PER_METRE;
			points[count][2] = -from_camera.x / VR_UNITS_PER_METRE;
			count++;
		}
		vr_solids.shapes[index].count = vr_solid_fit((float const (*)[3])points, count, none, vr_solids.shapes[index].rods,
			VR_SOLID_WEAPON_RODS);
	}
	*rods = vr_solids.shapes[index].rods;
	for (count = 0; count < vr_solids.shapes[index].count; count++)
	{
		struct vr_solid_rod const *rod = &vr_solids.shapes[index].rods[count];

		platform_log("vr: a rod of %s: %.3f %.3f from %.3f to %.3f, %.3f thick", tag_get_name(definition_index),
			rod->a[0], rod->a[1], rod->a[2], rod->b[2], rod->radius);
	}
	return vr_solids.shapes[index].count;
}

/* a hand, and the weapon in it, from its grip */
static void vr_solid_hand_shape(
	struct vr_solid_held const *held,
	struct vr_solid_shape *shape)
{
	struct vr_solid_rod const *rods;
	int count, index, axis, end;

	memset(shape, 0, sizeof(*shape));
	shape->rods[0].radius = VR_SOLID_FIST;
	shape->count = 1;
	if (held->weapon_index == NONE)
	{
		/* (the grip's up is back along the wrist) */
		shape->rods[1].a[1] = VR_SOLID_WRIST;
		shape->rods[1].b[1] = VR_SOLID_ELBOW;
		shape->rods[1].radius = VR_SOLID_FOREARM;
		shape->count = 2;
		shape->inner = 1;
		return;
	}
	count = vr_solid_shape_get(held->weapon_index, held->weapon, &rods);
	for (index = 0; index < count; index++)
	{
		struct vr_solid_rod *rod = &shape->rods[shape->count++];

		rod->radius = rods[index].radius * vr_world_scale;
		for (end = 0; end < 2; end++)
		{
			float from[3], *to = end ? rod->b : rod->a;

			for (axis = 0; axis < 3; axis++)
				from[axis] = (end ? rods[index].b : rods[index].a)[axis] * vr_world_scale;
			vr_rotate(held->model, from, to);
			for (axis = 0; axis < 3; axis++)
				to[axis] -= held->grip[axis];
		}
	}
}

static void vr_solid_near(
	struct vr_solid_pose const *pose,
	struct vr_solid_shape const *shape,
	float low[3],
	float high[3])
{
	int rod, end, axis;

	for (rod = 0; rod < shape->count - shape->inner; rod++)
	{
		for (end = 0; end < 2; end++)
		{
			float place[3];

			vr_rotate(pose->turn, end ? shape->rods[rod].b : shape->rods[rod].a, place);
			for (axis = 0; axis < 3; axis++)
			{
				float at = place[axis] + pose->place[axis], most = shape->rods[rod].radius + VR_SOLID_NEAR;

				low[axis] = MIN(low[axis], at - most);
				high[axis] = MAX(high[axis], at + most);
			}
		}
	}
}

/* the game's face as the solver has it; from behind too, for one that is
solid from both sides */
static void vr_solid_face_add(
	struct collision_prism const *prism,
	boolean behind,
	struct vr_solid_world *world)
{
	struct vr_solid_face *face = &vr_solids.faces[world->face_count];
	real sign = behind ? -1.0f : 1.0f;
	float about[3] = { 0.0f, 0.0f, 0.0f };
	int corner, axis;

	if (world->face_count >= VR_SOLID_FACES || prism->point_count < 3 || prism->point_count > VR_SOLID_CORNERS)
		return;
	face->normal[0] = -prism->plane.n.j * sign;
	face->normal[1] = prism->plane.n.k * sign;
	face->normal[2] = -prism->plane.n.i * sign;
	face->count = (int)prism->point_count;
	face->what = prism->object_index;
	for (corner = 0; corner < face->count; corner++)
	{
		real_point3d point;

		project_point2d(&prism->points[corner], &prism->plane, prism->projection_axis, prism->projection_sign, &point);
		vr_solid_from_world(&point, face->corners[corner]);
	}
	/* (their order about the normal) */
	for (corner = 0; corner < face->count; corner++)
	{
		float const *a = face->corners[corner], *b = face->corners[(corner + 1) % face->count];

		about[0] += (a[1] - b[1]) * (a[2] + b[2]);
		about[1] += (a[2] - b[2]) * (a[0] + b[0]);
		about[2] += (a[0] - b[0]) * (a[1] + b[1]);
	}
	if (about[0] * face->normal[0] + about[1] * face->normal[1] + about[2] * face->normal[2] < 0.0f)
	{
		for (corner = 0; corner < face->count / 2; corner++)
		{
			for (axis = 0; axis < 3; axis++)
			{
				float *a = &face->corners[corner][axis], *b = &face->corners[face->count - 1 - corner][axis], kept = *a;

				*a = *b;
				*b = kept;
			}
		}
	}
	face->distance = 0.0f;
	for (axis = 0; axis < 3; axis++)
		face->distance += face->normal[axis] * face->corners[0][axis];
	vr_solid_face_bound(face);
	world->face_count++;
}

/* what is solid in the box about the hands */
static void vr_solid_gather(
	float const low[3],
	float const high[3],
	struct vr_solid_world *world)
{
	static struct collision_feature_list features;
	float middle[3], half = 0.0f;
	real_point3d center;
	int index, axis;

	for (axis = 0; axis < 3; axis++)
	{
		middle[axis] = (low[axis] + high[axis]) * 0.5f;
		half += (high[axis] - middle[axis]) * (high[axis] - middle[axis]);
	}
	vr_solid_to_world(middle, &center);
	world->faces = vr_solids.faces;
	world->edges = vr_solids.edges;
	world->clear = vr_solid_clear;
	if (!collision_get_features_in_sphere(VR_SOLID_STOPS, &center, (real)sqrt(half) * vr_solid_asks.metre, 0.0f, 0.0f,
		vr_solid_asks.unit_index, &features))
	{
		return;
	}
	for (index = 0; index < features.count[_collision_feature_prism]; index++)
	{
		struct collision_prism const *prism = &features.prisms[index];

		if (TEST_FLAG(prism->flags, _vr_solid_surface_invisible_bit))
			continue;
		vr_solid_face_add(prism, FALSE, world);
		if (TEST_FLAG(prism->flags, _vr_solid_surface_two_sided_bit))
			vr_solid_face_add(prism, TRUE, world);
	}
	for (index = 0; index < features.count[_collision_feature_cylinder] && world->edge_count < VR_SOLID_EDGES; index++)
	{
		struct collision_cylinder const *cylinder = &features.cylinders[index];
		struct vr_solid_edge *edge = &vr_solids.edges[world->edge_count];
		real_point3d end;

		if (TEST_FLAG(cylinder->flags, _vr_solid_surface_invisible_bit))
			continue;
		point_from_line3d(&cylinder->base, &cylinder->height, 1.0f, &end);
		vr_solid_from_world(&cylinder->base, edge->a);
		vr_solid_from_world(&end, edge->b);
		edge->what = cylinder->object_index;
		world->edge_count++;
	}
}

/* how hard what is touched answers the hand */
static real vr_solid_hardness(
	struct vr_solid_result const *result)
{
	struct collision_result collision;
	real_point3d from, to;
	real_vector3d way;
	float place[3];
	int axis;

	if (result->kind != VR_SOLID_WORLD)
		return 1.0f;
	for (axis = 0; axis < 3; axis++)
		place[axis] = result->point[axis] + result->normal[axis] * 0.05f;
	vr_solid_to_world(place, &from);
	for (axis = 0; axis < 3; axis++)
		place[axis] = result->point[axis] - result->normal[axis] * 0.05f;
	vr_solid_to_world(place, &to);
	vector_from_points3d(&from, &to, &way);
	if (!collision_test_vector(VR_SOLID_STOPS, &from, &way, vr_solid_asks.unit_index, &collision))
		return 0.8f;
	switch (collision.material_type)
	{
	case _material_dirt:
	case _material_sand:
	case _material_snow:
		return 0.5f;
	case _material_wood:
		return 0.8f;
	}
	return 1.0f;
}

static void vr_solid_felt(
	struct vr_solid_held const *held,
	int hand,
	struct vr_solid_result const *result)
{
	real strength = 0.0f, seconds = VR_SOLID_FELT_SECONDS;

	if (result->met && vr_solids.felt[hand] <= 0.0f)
	{
		strength = MIN(VR_SOLID_FELT + VR_SOLID_FELT_BY * result->speed, VR_SOLID_FELT_MOST) * vr_solid_hardness(result);
		vr_solids.felt[hand] = VR_SOLID_FELT_QUIET;
		vr_solids.scraped[hand] = VR_SOLID_SCRAPE_EVERY;
	}
	else if (result->kind != VR_SOLID_NOTHING && result->slides > VR_SOLID_SCRAPES && vr_solids.scraped[hand] <= 0.0f)
	{
		strength = VR_SOLID_SCRAPE + VR_SOLID_SCRAPE_BY * MIN(result->slides, 1.0f);
		seconds = VR_SOLID_SCRAPE_SECONDS;
		vr_solids.scraped[hand] = VR_SOLID_SCRAPE_EVERY;
	}
	if (strength > 0.0f)
	{
		vr_haptic(hand, strength, seconds);
		if (held->both)
			vr_haptic(!hand, strength * 0.7f, seconds);
	}
	/* (as the weapon sounds when it falls) */
	if (result->met && result->speed > VR_SOLID_HEARD && held->weapon_index != NONE && vr_solids.heard <= 0.0f)
	{
		long sound_index = weapon_definition_get(object_get(held->weapon_index)->definition_index)->
			item.collision_sound.index;
		struct sound_location location;

		if (sound_index == NONE)
			return;
		memset(&location, 0, sizeof(location));
		vr_solid_to_world(result->point, &location.position);
		location.forward.k = 1.0f;
		scenario_location_from_point(&location.game_location, &location.position);
		unattached_impulse_sound_new(sound_index, &location, VR_SOLID_LOUD * MIN(result->speed / VR_SOLID_HARD, 1.0f));
		vr_solids.heard = VR_SOLID_HEARD_QUIET;
	}
}

/* ---------- public code */

void vr_solid_world_update(
	struct vr_solid_view const *view,
	struct vr_solid_drawn drawn[VR_HAND_COUNT])
{
	struct vr_solid_frame frame;
	struct vr_solid_result results[2];
	float low[3], high[3], round[4], back[4];
	boolean any = FALSE;
	real turned;
	int hand, axis;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		drawn[hand].moved = FALSE;
		drawn[hand].turn[0] = drawn[hand].turn[1] = drawn[hand].turn[2] = 0.0f;
		drawn[hand].turn[3] = 1.0f;
		drawn[hand].shift[0] = drawn[hand].shift[1] = drawn[hand].shift[2] = 0.0f;
		any |= view && view->hands[hand].valid;
	}
	if (!any || !(vr_player_metre > 0.0f))
	{
		vr_solids.known = FALSE;
		memset(&vr_solids.solid, 0, sizeof(vr_solids.solid));
		return;
	}
	memset(&frame, 0, sizeof(frame));
	vr_solid_asks.unit_index = view->unit_index;
	vr_solid_asks.metre = vr_player_metre;
	vr_solid_asks.head = view->head;
	/* (LOCAL space to the solver's axes, and back) */
	round[0] = round[2] = back[0] = back[2] = 0.0f;
	round[1] = (float)sin(view->heading * 0.5f);
	round[3] = back[3] = (float)cos(view->heading * 0.5f);
	back[1] = -round[1];
	frame.seconds = view->seconds;
	frame.each_other = view->each_other;
	if (vr_solids.known)
	{
		real_point3d was = vr_solids.head;
		float far_ = 0.0f;

		vr_solid_from_world(&was, frame.moved);
		for (axis = 0; axis < 3; axis++)
		{
			frame.moved[axis] = -frame.moved[axis];
			far_ += frame.moved[axis] * frame.moved[axis];
		}
		turned = view->heading - vr_solids.heading;
		turned -= 2.0f * _pi * (real)floor(turned / (2.0f * _pi) + 0.5f);
		frame.cut = far_ > VR_SOLID_CUT * VR_SOLID_CUT || fabs(turned) > VR_SOLID_CUT_TURN ||
			vr_solids.metre != vr_player_metre;
	}
	vr_solids.known = TRUE;
	vr_solids.head = view->head;
	vr_solids.heading = view->heading;
	vr_solids.metre = vr_player_metre;
	for (axis = 0; axis < 3; axis++)
	{
		low[axis] = 1e9f;
		high[axis] = -1e9f;
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_solid_held const *held = &view->hands[hand];
		struct vr_solid_hand *to = &frame.hands[hand];
		struct vr_solid_pose was = vr_solids.solid.hands[hand].held;

		to->on = held->valid;
		to->through = held->through;
		/* (a bare hand gives way, the weapon stays where its hand has it) */
		to->yields = held->weapon_index == NONE || view->hands[!hand].weapon_index != NONE ? 1.0f : 0.0f;
		if (!held->valid)
			continue;
		vr_solid_hand_shape(held, &to->shape);
		vr_rotate(round, held->place, to->real.place);
		vr_quaternion_multiply(round, held->turn, to->real.turn);
		if (held->through)
			continue;
		vr_solid_near(&to->real, &to->shape, low, high);
		if (vr_solids.solid.hands[hand].valid && !frame.cut)
		{
			for (axis = 0; axis < 3; axis++)
				was.place[axis] -= frame.moved[axis];
			vr_solid_near(&was, &to->shape, low, high);
		}
	}
	frame.world.clear = vr_solid_clear;
	if (low[0] <= high[0])
		vr_solid_gather(low, high, &frame.world);
	vr_solid_update(&vr_solids.solid, &frame, results);
	vr_solids.heard -= view->seconds;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		vr_solids.felt[hand] -= view->seconds;
		vr_solids.scraped[hand] -= view->seconds;
		if (!view->hands[hand].valid)
			continue;
		vr_solid_felt(&view->hands[hand], hand, &results[hand]);
		if (results[hand].moved)
		{
			float shift[3], real_back[4], turn[4], local[4];

			for (axis = 0; axis < 3; axis++)
				shift[axis] = results[hand].drawn.place[axis] - frame.hands[hand].real.place[axis];
			vr_rotate(back, shift, drawn[hand].shift);
			for (axis = 0; axis < 3; axis++)
				real_back[axis] = -frame.hands[hand].real.turn[axis];
			real_back[3] = frame.hands[hand].real.turn[3];
			vr_quaternion_multiply(results[hand].drawn.turn, real_back, turn);
			vr_quaternion_multiply(back, turn, local);
			vr_quaternion_multiply(local, round, drawn[hand].turn);
			drawn[hand].moved = TRUE;
		}
	}
}

void vr_solid_world_reset(
	struct vr_solid_drawn drawn[VR_HAND_COUNT])
{
	memset(vr_solids.shapes, 0, sizeof(vr_solids.shapes));
	vr_solids.next_shape = 0;
	vr_solid_world_update(NULL, drawn);
}

#endif
