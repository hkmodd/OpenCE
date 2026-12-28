/*
VR_REACH.C

People point at a thing in two ways: with the arm stretched, they put the
hand on the line from the eye to it (missing it by some 3 degrees); with the
arm at rest, they turn the hand to it (by some 8 with a finger, more with a
fist: Mayer et al., "The Effect of Offset Correction and Cursor on Mid-Air
Pointing", CHI 2018). Either will do here, the better of the two counted, and
what the player looks at decides between weapons that lie close together. The
weapon is as long as it is: a sniper rifle, whose origin is about its grip,
has its muzzle 1.2 metres from it.
*/

#include "cseries.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "physics/collision_bsp_definitions.h"
#include "physics/collision_model_definitions.h"
#include "tag_files/tag_groups.h"
#include "vr_reach.h"

#include <math.h>

/* a hand no nearer to the eyes than this (metres) is on a line from them */
#define VR_REACH_ARM 0.35f
/* the angles (radians) at which each way ends: the hand on the eye's line
(14 degrees), the hand's own pointing (28), and the palm turned away from the
weapon (75), which asks for nothing; and the one at which looking away counts
whole (45) */
#define VR_REACH_LINE 0.244f
#define VR_REACH_AIM 0.489f
#define VR_REACH_AWAY 1.309f
#define VR_REACH_LOOK 0.785f

/* ---------- private code */

/* the angle at `from` between `way` (any length) and the point (radians) */
static real vr_reach_angle(
	real_point3d const *from,
	real_vector3d const *way,
	real_point3d const *point)
{
	real_vector3d to_point;
	real lengths;

	vector_from_points3d(from, point, &to_point);
	lengths = (real)sqrt(dot_product3d(&to_point, &to_point) * dot_product3d(way, way));
	return lengths > 0.0f ? (real)acos(PIN(dot_product3d(&to_point, way) / lengths, -1.0f, 1.0f)) : 0.0f;
}

/* the point of the segment nearest to the ray from `from` along `way` */
static void vr_reach_nearest(
	real_point3d const *from,
	real_vector3d const *way,
	real_point3d const *a,
	real_point3d const *b,
	real_point3d *nearest)
{
	real_vector3d along, to_from;
	real way_way, way_along, along_along, way_from, along_from, square, t;

	vector_from_points3d(a, b, &along);
	vector_from_points3d(a, from, &to_from);
	way_way = dot_product3d(way, way);
	way_along = dot_product3d(way, &along);
	along_along = dot_product3d(&along, &along);
	way_from = dot_product3d(way, &to_from);
	along_from = dot_product3d(&along, &to_from);
	square = way_way * along_along - way_along * way_along;
	/* (pointed along the weapon itself: its nearer end) */
	if (square > 0.0001f * way_way * along_along)
		t = (way_way * along_from - way_along * way_from) / square;
	else
		t = way_along > 0.0f ? 0.0f : 1.0f;
	t = PIN(t, 0.0f, 1.0f);
	/* (behind the hand: the point nearest to the hand itself) */
	point_from_line3d(a, &along, t, nearest);
	vector_from_points3d(from, nearest, &to_from);
	if (dot_product3d(&to_from, way) <= 0.0f && along_along > 0.0f)
	{
		t = along_from / along_along;
		t = PIN(t, 0.0f, 1.0f);
		point_from_line3d(a, &along, t, nearest);
	}
}

/* ---------- public code */

void vr_reach_weapon_ends(
	long weapon_index,
	real_point3d *butt,
	real_point3d *muzzle)
{
	struct object_datum *weapon = object_get(weapon_index);
	long collision_index = object_definition_get(weapon->definition_index)->object.collision_model.index;
	real low[3] = { 0.0f, 0.0f, 0.0f }, high[3] = { 0.0f, 0.0f, 0.0f };
	real_matrix4x3 world;
	long node_index, bsp_index, vertex_index, node_count = 0;
	boolean any = FALSE;
	short axis;

	object_get_world_matrix(weapon_index, &world);
	if (collision_index != NONE)
	{
		node_count = MIN(collision_model_definition_get(collision_index)->nodes.count,
			(long)(weapon->object.node_matrices.size / sizeof(real_matrix4x3)));
	}
	for (node_index = 0; node_index < node_count; node_index++)
	{
		struct collision_node *node = TAG_BLOCK_GET_ELEMENT(&collision_model_definition_get(collision_index)->nodes,
			node_index, struct collision_node);
		real_matrix4x3 const *matrix = object_get_node_matrix(weapon_index, (short)node_index);

		for (bsp_index = 0; bsp_index < node->bsps.count; bsp_index++)
		{
			struct collision_bsp *bsp = TAG_BLOCK_GET_ELEMENT(&node->bsps, bsp_index, struct collision_bsp);

			for (vertex_index = 0; vertex_index < bsp->vertices.count; vertex_index++)
			{
				real_point3d point;
				real_vector3d from_origin;
				real local[3];

				matrix4x3_transform_point(matrix,
					&TAG_BLOCK_GET_ELEMENT(&bsp->vertices, vertex_index, struct collision_vertex)->point, &point);
				vector_from_points3d(&world.position, &point, &from_origin);
				local[0] = dot_product3d(&from_origin, &world.forward);
				local[1] = dot_product3d(&from_origin, &world.left);
				local[2] = dot_product3d(&from_origin, &world.up);
				for (axis = 0; axis < 3; axis++)
				{
					low[axis] = any ? MIN(low[axis], local[axis]) : local[axis];
					high[axis] = any ? MAX(high[axis], local[axis]) : local[axis];
				}
				any = TRUE;
			}
		}
	}
	if (!any)
	{
		*butt = weapon->object.position;
		for (axis = 0; axis < 3; axis++)
			muzzle->n[axis] = 2.0f * weapon->object.bounding_sphere_center.n[axis] - butt->n[axis];
		return;
	}
	for (axis = 0; axis < 3; axis++)
	{
		real middle = world.position.n[axis] + 0.5f * (low[1] + high[1]) * world.left.n[axis] +
			0.5f * (low[2] + high[2]) * world.up.n[axis];

		butt->n[axis] = middle + low[0] * world.forward.n[axis];
		muzzle->n[axis] = middle + high[0] * world.forward.n[axis];
	}
}

real vr_reach_cost(
	real_point3d const *eyes,
	real_vector3d const *looking,
	real_point3d const *hand,
	real_vector3d const *aim,
	real_point3d const *butt,
	real_point3d const *muzzle,
	real metre,
	real_point3d *nearest)
{
	real_vector3d arm;
	real_point3d on_line;
	real line = VR_REACH_NONE, pointed, look, better, worse;

	vr_reach_nearest(hand, aim, butt, muzzle, nearest);
	pointed = vr_reach_angle(hand, aim, nearest) / VR_REACH_AIM;
	vector_from_points3d(eyes, hand, &arm);
	if (magnitude3d(&arm) >= VR_REACH_ARM * metre)
	{
		vr_reach_nearest(eyes, &arm, butt, muzzle, &on_line);
		if (vr_reach_angle(hand, aim, &on_line) <= VR_REACH_AWAY)
			line = vr_reach_angle(eyes, &arm, &on_line) / VR_REACH_LINE;
	}
	better = MIN(line, pointed);
	if (!(better <= 1.0f))
		return VR_REACH_NONE;
	if (line < pointed)
		*nearest = on_line;
	worse = MAX(line, pointed);
	look = vr_reach_angle(eyes, looking, nearest) / VR_REACH_LOOK;
	return 0.7f * better + 0.2f * MIN(worse, 2.0f) + 0.15f * MIN(look, 1.0f) +
		0.02f * distance3d(hand, nearest) / metre;
}
