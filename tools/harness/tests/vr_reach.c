#include <math.h>
#include <string.h>
#include "harness.h"
/* A weapon on the ground as a headset's hand reaches for it
(port/linux/game/vr_reach.c, whole): its ends by its collision model, and how
well a hand points at it. In metres here (metre 1). */
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#ifndef PIN
#define PIN(n, low, high) MIN(MAX(n, low), high)
#endif
typedef union { struct { real x, y, z; }; real n[3]; } test_point3d;
typedef union { struct { real i, j, k; }; real n[3]; } test_vector3d;
#define real_point3d test_point3d
#define real_vector3d test_vector3d
typedef struct { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
struct tag_block { long count; void *address; };
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&((type *)(block)->address)[index])
struct collision_vertex { real_point3d point; long first_edge_index; };
struct collision_bsp { struct tag_block vertices; };
struct collision_node { struct tag_block bsps; };
struct collision_model { struct tag_block nodes; };
struct object_definition { struct { struct { long index; } collision_model; } object; };
struct object_datum { long definition_index; struct { real_point3d position, bounding_sphere_center;
	struct { long size; } node_matrices; } object; };
static struct object_datum ground;
static struct object_definition definition;
static struct collision_model collision;
static real_matrix4x3 world_matrix;
#define object_get(index) ((void)(index), &ground)
#define object_definition_get(index) ((void)(index), &definition)
#define collision_model_definition_get(index) ((void)(index), &collision)
#define object_get_node_matrix(object_index, node) ((void)(object_index), (void)(node), &world_matrix)
#define object_get_world_matrix(object_index, matrix) ((void)(object_index), (void)(*(matrix) = world_matrix))
#define square_root(n) sqrtf(n)
#include "math.inc"
static void matrix4x3_transform_point(real_matrix4x3 const *m, real_point3d const *p, real_point3d *out)
{
	short k;

	for (k = 0; k < 3; k++)
		out->n[k] = m->position.n[k] + p->x * m->forward.n[k] + p->y * m->left.n[k] + p->z * m->up.n[k];
}
#include "under_test.inc"

static real_point3d point(real x, real y, real z) { real_point3d p; p.x = x; p.y = y; p.z = z; return p; }
static real_vector3d way(real i, real j, real k) { real_vector3d v; v.i = i; v.j = j; v.k = k; return v; }
/* the eyes 1.7 m up looking a little down ahead (x), a weapon lying across (y) from butt to muzzle */
static real cost(real_point3d hand, real_vector3d aim, real_point3d butt, real_point3d muzzle, real_point3d *nearest)
{
	real_point3d eyes = point(0.0f, 0.0f, 1.7f);
	real_vector3d looking = way(1.0f, 0.0f, -0.8f);

	return vr_reach_cost(&eyes, &looking, &hand, &aim, &butt, &muzzle, 1.0f, nearest);
}
static real_vector3d to(real_point3d a, real_point3d b) { return way(b.x - a.x, b.y - a.y, b.z - a.z); }

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	real_point3d butt, muzzle, nearest, hand, at;
	real a, b;

	CASE("ends") {
		static struct collision_vertex vertices[3];
		static struct collision_bsp bsp;
		static struct collision_node node;

		/* a sniper rifle (its muzzle 1.19 m from its origin, its butt 0.7), lying on its side along y */
		vertices[0].point = point(-0.7f, 0.0f, 0.1f);
		vertices[1].point = point(1.19f, 0.0f, 0.1f);
		vertices[2].point = point(0.2f, 0.0f, -0.1f);
		bsp.vertices.count = 3; bsp.vertices.address = vertices;
		node.bsps.count = 1; node.bsps.address = &bsp;
		collision.nodes.count = 1; collision.nodes.address = &node;
		ground.object.node_matrices.size = sizeof(real_matrix4x3);
		world_matrix.scale = 1.0f;
		world_matrix.position = point(5.0f, 6.0f, 0.5f);
		world_matrix.forward = way(0.0f, 1.0f, 0.0f);
		world_matrix.left = way(0.0f, 0.0f, 1.0f);
		world_matrix.up = way(1.0f, 0.0f, 0.0f);
		ground.object.position = world_matrix.position;
		ground.object.bounding_sphere_center = point(5.0f, 6.1f, 0.5f);
		vr_reach_weapon_ends(7, &butt, &muzzle);
		CHECK(fabsf(butt.y - 5.3f) < 0.001f && fabsf(muzzle.y - 7.19f) < 0.001f, "end to end (%f, %f)", butt.y, muzzle.y);
		CHECK(fabsf(butt.x - 5.0f) < 0.001f && fabsf(muzzle.z - 0.5f) < 0.001f, "along its middle");
		definition.object.collision_model.index = NONE;
		vr_reach_weapon_ends(7, &butt, &muzzle);
		CHECK(fabsf(butt.y - 6.0f) < 0.001f && fabsf(muzzle.y - 6.2f) < 0.001f, "no collision model: its sphere's");
		definition.object.collision_model.index = 0;
		ground.object.node_matrices.size = 0;
		vr_reach_weapon_ends(7, &butt, &muzzle);
		CHECK(fabsf(muzzle.y - 6.2f) < 0.001f, "nor with no node of its own");
	} else CASE("pointing") {
		butt = point(2.0f, -0.3f, 0.1f);
		muzzle = point(2.0f, 0.6f, 0.1f);
		/* the arm stretched, the hand on the eyes' line to it, the wrist bent 40 degrees off */
		at = point(2.0f, 0.0f, 0.1f);
		hand = point(0.5f, 0.0f, 1.3f);
		CHECK(cost(hand, way(1.0f, 0.0f, 0.0f), butt, muzzle, &nearest) < 1.2f, "the hand over it, the wrist bent");
		CHECK(cost(hand, way(-1.0f, 0.0f, 0.3f), butt, muzzle, &nearest) == VR_REACH_NONE, "the palm turned away: not");
		/* from the hip: by the hand's own way alone */
		hand = point(0.1f, -0.3f, 1.0f);
		CHECK(cost(hand, to(hand, at), butt, muzzle, &nearest) < 1.0f, "from the hip, pointed at it");
		CHECK(cost(hand, way(1.0f, 0.0f, 0.4f), butt, muzzle, &nearest) == VR_REACH_NONE, "from the hip, over it: not");
		/* its far end is as good as its grip */
		at = point(2.0f, 0.55f, 0.1f);
		a = cost(hand, to(hand, at), butt, muzzle, &nearest);
		CHECK(a < 1.0f && fabsf(nearest.y - 0.55f) < 0.02f, "its muzzle pointed at: there (%f at %f)", a, nearest.y);
		/* behind the back, a hand hanging: none */
		CHECK(cost(hand, way(0.0f, 0.0f, 1.0f), butt, muzzle, &nearest) == VR_REACH_NONE, "up: none");
	} else CASE("choice") {
		/* two side by side 20 cm apart: the one pointed at; the nearer of two in line; what is looked at */
		hand = point(0.1f, -0.3f, 1.0f);
		at = point(1.5f, 0.1f, 0.0f);
		a = cost(hand, to(hand, at), at, at, &nearest);
		b = cost(hand, to(hand, at), point(1.5f, 0.3f, 0.0f), point(1.5f, 0.3f, 0.0f), &nearest);
		CHECK(a < b - 0.08f, "the one pointed at, even from the other (VR_PULL_KEEP: %f, %f)", a, b);
		at = point(1.0f, 0.0f, 0.0f);
		a = cost(point(0.0f, 0.0f, 1.0f), way(1.0f, 0.0f, -1.0f), at, at, &nearest);
		at = point(1.0f, 0.0f, 0.0f);
		b = cost(point(-1.0f, 0.0f, 2.0f), way(1.0f, 0.0f, -1.0f), at, at, &nearest);
		CHECK(a < b, "the nearer (%f, %f)", a, b);
		/* (either side of where the hand points, as far; the eyes look at one) */
		{
			real_point3d eyes = point(0.0f, 0.0f, 1.7f), left = point(2.0f, 0.3f, 0.0f), right = point(2.0f, -0.3f, 0.0f);
			real_vector3d aim = way(2.0f, 0.0f, -1.0f), looking = to(eyes, left);

			hand = point(0.0f, 0.0f, 1.0f);
			hand.x = 0.1f;
			a = vr_reach_cost(&eyes, &looking, &hand, &aim, &left, &left, 1.0f, &nearest);
			b = vr_reach_cost(&eyes, &looking, &hand, &aim, &right, &right, 1.0f, &nearest);
			CHECK(a < b && b < VR_REACH_NONE, "the one looked at (%f, %f)", a, b);
		}
	}
	else return 2;
	return 0;
}
