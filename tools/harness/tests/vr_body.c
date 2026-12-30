#define real_point3d harness_point3d
#define real_vector3d harness_vector3d
#include "harness.h"
#undef real_point3d
#undef real_vector3d
#include <math.h>
#include <float.h>
/* A headset's player's body (port/linux/game/vr_body.c): the head under the
eyes, each palm where its hand holds, along what it holds, the feet where the
game's animation has them, and every bone as long as the model's, however the
player stands. */
typedef union { real n[3]; struct { real x, y, z; }; } real_point3d;
typedef union { real n[3]; struct { real i, j, k; }; } real_vector3d;
typedef struct { real_vector3d v; real w; } real_quaternion;
typedef struct { real_quaternion rotation; real_point3d translation; real scale; } real_orientation;
typedef struct real_matrix4x3
{
	real scale;
	union { real n[3][3]; struct { real_vector3d forward, left, up; }; };
	real_point3d position;
} real_matrix4x3;
struct tag_block { long count; void *address; };
#define TAG_STRING_LENGTH 31
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&((type *)(block)->address)[index])
#define PIN(v, a, b) ((v) < (a) ? (a) : (v) > (b) ? (b) : (v))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define csmemset memset
#define csmemcpy memcpy
#define square_root(x) ((real)sqrt(x))
struct model_marker_instance { byte node_index; real_point3d translation; real_quaternion rotation; };
struct model_marker { char name[32]; struct tag_block instances; };
struct model_node { char name[32]; short parent_node_index; real_point3d default_translation; real_quaternion default_rotation; };
struct model { struct tag_block markers, nodes; };
static struct model model_of;
static struct model const *model_definition_get(long index) { (void)index; return &model_of; }
static real dot_product3d(real_vector3d const *a, real_vector3d const *b) { return a->i*b->i + a->j*b->j + a->k*b->k; }
static real magnitude3d(real_vector3d const *v) { return (real)sqrt(dot_product3d(v, v)); }
static real normalize3d(real_vector3d *v)
{
	real length = magnitude3d(v);
	if (length < 1e-4f) return 0.0f;
	v->i /= length; v->j /= length; v->k /= length;
	return length;
}
static real_vector3d *cross_product3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *result)
{
	real_vector3d c;
	c.i = a->j*b->k - a->k*b->j; c.j = a->k*b->i - a->i*b->k; c.k = a->i*b->j - a->j*b->i;
	*result = c; return result;
}
static real_vector3d *vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *result)
{ result->i = b->x - a->x; result->j = b->y - a->y; result->k = b->z - a->z; return result; }
static real_point3d *point_from_line3d(real_point3d const *p, real_vector3d const *v, real t, real_point3d *result)
{ result->x = p->x + v->i*t; result->y = p->y + v->j*t; result->z = p->z + v->k*t; return result; }
static real_vector3d *add_vectors3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *result)
{ result->i = a->i + b->i; result->j = a->j + b->j; result->k = a->k + b->k; return result; }
static real distance_squared3d(real_point3d const *a, real_point3d const *b)
{ real_vector3d v; vector_from_points3d(a, b, &v); return dot_product3d(&v, &v); }
static real_vector3d *perpendicular3d(real_vector3d const *a, real_vector3d *result)
{ real_vector3d v = *a; result->i = -v.k; result->j = 0.0f; result->k = v.i; if (!v.i && !v.k) result->i = 1.0f; return result; }
static real_vector3d *rotate_vector_about_axis(real_vector3d *v, real_vector3d const *n, real sine, real cosine)
{
	real_vector3d c; real along = dot_product3d(v, n) * (1.0f - cosine); int k;
	cross_product3d(n, v, &c);
	for (k = 0; k < 3; k++) v->n[k] = v->n[k] * cosine + c.n[k] * sine + n->n[k] * along;
	return v;
}
static void matrix4x3_identity(real_matrix4x3 *m) { memset(m, 0, sizeof(*m)); m->scale = m->n[0][0] = m->n[1][1] = m->n[2][2] = 1.0f; }
static void matrix4x3_multiply(real_matrix4x3 const *a, real_matrix4x3 const *b, real_matrix4x3 *result)
{
	real_matrix4x3 m; int i, k;
	m.scale = a->scale * b->scale;
	for (i = 0; i < 3; i++)
		for (k = 0; k < 3; k++)
			m.n[i][k] = b->n[i][0]*a->n[0][k] + b->n[i][1]*a->n[1][k] + b->n[i][2]*a->n[2][k];
	for (k = 0; k < 3; k++)
		m.position.n[k] = a->position.n[k] + a->scale * (b->position.x*a->n[0][k] + b->position.y*a->n[1][k] + b->position.z*a->n[2][k]);
	*result = m;
}
static void matrix4x3_inverse(real_matrix4x3 const *a, real_matrix4x3 *result)
{
	real_matrix4x3 m; int i, k;
	m.scale = 1.0f / a->scale;
	for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) m.n[i][k] = a->n[k][i];
	for (k = 0; k < 3; k++)
		m.position.n[k] = -m.scale * (a->position.x*m.n[0][k] + a->position.y*m.n[1][k] + a->position.z*m.n[2][k]);
	*result = m;
}
/* (the test's model turns none of its nodes but by a quaternion of its own) */
static void matrix4x3_from_point_and_quaternion(real_matrix4x3 *m, real_point3d const *p, real_quaternion const *q)
{ matrix4x3_identity(m); m->position = *p; (void)q; }
static void matrix4x3_from_orientation(real_matrix4x3 *m, real_orientation const *o)
{ matrix4x3_from_point_and_quaternion(m, &o->translation, &o->rotation); }
/* (the engine initializes its unions without inner braces) */
#pragma clang diagnostic ignored "-Wmissing-braces"
#include "vr_body.h"
#include "under_test.inc"

/* the game's cyborg: its nodes' places standing (world units) */
enum { ROOT_NODES = 20 };
static struct { char const *name; short parent; real x, y, z; } const nodes_of[ROOT_NODES] = {
	{ "bip01 pelvis", -1, 0.0f, 0.0f, 0.394f }, { "bip01 l thigh", 0, 0.0f, 0.045f, 0.394f }, { "bip01 r thigh", 0, 0.0f, -0.045f, 0.394f },
	{ "bip01 spine", 0, -0.004f, 0.0f, 0.431f }, { "bip01 l calf", 1, 0.012f, 0.05f, 0.222f }, { "bip01 r calf", 2, 0.012f, -0.05f, 0.222f },
	{ "bip01 spine1", 3, -0.008f, 0.0f, 0.505f }, { "bip01 l clavicle", 6, 0.0f, 0.02f, 0.57f }, { "bip01 l foot", 4, -0.01f, 0.055f, 0.067f },
	{ "bip01 neck", 6, -0.01f, 0.0f, 0.592f }, { "bip01 r clavicle", 6, 0.0f, -0.02f, 0.57f }, { "bip01 r foot", 5, -0.01f, -0.055f, 0.067f },
	{ "Bip01 Head", 9, -0.008f, 0.0f, 0.609f }, { "bip01 l upperarm", 7, 0.0f, 0.09f, 0.569f }, { "bip01 r upperarm", 10, 0.0f, -0.09f, 0.569f },
	{ "bip01 l forearm", 13, -0.01f, 0.13f, 0.468f }, { "bip01 r forearm", 14, -0.01f, -0.13f, 0.468f },
	{ "bip01 l hand", 15, 0.03f, 0.15f, 0.363f }, { "bip01 r hand", 16, 0.03f, -0.15f, 0.363f }, { "bip01 l finger", 17, 0.03f, 0.15f, 0.33f } };
enum { PELVIS = 0, L_THIGH = 1, R_THIGH, L_CALF = 4, L_FOOT = 8, R_FOOT = 11, NECK = 9, HEAD = 12, L_UPPER = 13, L_FORE = 15, L_HAND = 17,
	R_HAND = 18, FINGER = 19 };
static struct model_node nodes[ROOT_NODES];
static struct model_marker_instance palms[2] = { { L_HAND, { { 0.045f, 0.009f, 0.001f } } }, { R_HAND, { { 0.045f, 0.009f, -0.001f } } } };
static struct model_marker markers[2] = { { "left hand", { 1, &palms[0] } }, { "right hand", { 1, &palms[1] } } };
static real_matrix4x3 game[ROOT_NODES], drawn[ROOT_NODES];
static struct vr_body_target target;

static void make_model(void)
{
	int i, k;
	for (i = 0; i < ROOT_NODES; i++)
	{
		strcpy(nodes[i].name, nodes_of[i].name);
		nodes[i].parent_node_index = nodes_of[i].parent;
		nodes[i].default_translation.x = nodes_of[i].x; nodes[i].default_translation.y = nodes_of[i].y;
		nodes[i].default_translation.z = nodes_of[i].z;
		if (nodes_of[i].parent >= 0)
		{
			real const *parent = &nodes_of[nodes_of[i].parent].x;
			for (k = 0; k < 3; k++) nodes[i].default_translation.n[k] -= parent[k];
		}
	}
	model_of.nodes.count = ROOT_NODES; model_of.nodes.address = nodes;
	model_of.markers.count = 2; model_of.markers.address = markers;
}
static void set(real_vector3d *v, real i, real j, real k) { v->i = i; v->j = j; v->k = k; }
static void at(real_point3d *p, real x, real y, real z) { p->x = x; p->y = y; p->z = z; }
static real apart(real_point3d const *a, real_point3d const *b) { return (real)sqrt(distance_squared3d(a, b)); }
static void turn(real_vector3d *v, real yaw)
{ real i = v->i, j = v->j; v->i = i * (real)cos(yaw) - j * (real)sin(yaw); v->j = i * (real)sin(yaw) + j * (real)cos(yaw); }
static void turn_point(real_point3d *p, real yaw)
{ turn((real_vector3d *)p, yaw); p->x += 5.0f; p->y -= 3.0f; p->z += 1.0f; }

/* the player standing at (5, -3, 1), facing `yaw`, hands before them, the
game's pose the model's own */
static void stand(real yaw)
{
	int i, k;
	for (i = 0; i < ROOT_NODES; i++)
	{
		matrix4x3_identity(&game[i]);
		at(&game[i].position, nodes_of[i].x, nodes_of[i].y, nodes_of[i].z);
		turn_point(&game[i].position, yaw);
		for (k = 0; k < 3; k++) turn((real_vector3d *)game[i].n[k], yaw);
	}
	memset(&target, 0, sizeof(target));
	target.size = 1.0f;
	at(&target.origin, 5.0f, -3.0f, 1.0f);
	at(&target.eyes, 0.018f, 0.0f, 0.645f);
	set(&target.head_forward, 1, 0, 0); set(&target.head_up, 0, 0, 1);
	set(&target.forward, 1, 0, 0);
	for (i = 0; i < 2; i++)
	{
		target.hands[i] = TRUE;
		at(&target.grips[i], 0.17f, i ? -0.07f : 0.07f, 0.5f);
		set(&target.grip_forwards[i], 1, 0, 0); set(&target.grip_ups[i], 0, 0, 1);
	}
}
/* (the target as set in the player's own axes, into the world's) */
static struct vr_body_model const *pose(real yaw)
{
	struct vr_body_model const *model = vr_body_model_get(7, ROOT_NODES);
	int i;
	CHECK(model != NULL, "the model's bones found");
	turn_point(&target.eyes, yaw); turn(&target.head_forward, yaw); turn(&target.head_up, yaw); turn(&target.forward, yaw);
	turn_point(&target.neck, yaw);
	target.legs_forward = target.forward;
	for (i = 0; i < 2; i++)
	{ turn_point(&target.grips[i], yaw); turn(&target.grip_forwards[i], yaw); turn(&target.grip_ups[i], yaw); }
	CHECK(vr_body_pose(model, &target, game, drawn), "posed");
	return model;
}
/* what holds of every pose */
static int whole_step;
static void whole(struct vr_body_model const *model, char const *what, boolean reached)
{
	static short const limbs[][2] = { { 1, 4 }, { 4, 8 }, { 2, 5 }, { 5, 11 }, { 13, 15 }, { 15, 17 }, { 14, 16 }, { 16, 18 }, { 0, 3 }, { 3, 6 } };
	real_vector3d eyes; real_point3d head; int i, k;

	for (i = 0; i < (int)(sizeof(limbs) / sizeof(limbs[0])); i++)
	{
		real is = apart(&drawn[limbs[i][0]].position, &drawn[limbs[i][1]].position);
		real was = apart(&game[limbs[i][0]].position, &game[limbs[i][1]].position) * target.size;
		CHECK(fabsf(is - was) < 2e-4f, "%s: the bone %d-%d is %f long, not %f", what, limbs[i][0], limbs[i][1], is, was);
	}
	for (i = 0; i < ROOT_NODES; i++)
	{
		real_matrix4x3 const *m = &drawn[i]; real_vector3d left;
		CHECK(fabsf(m->scale - target.size) < 1e-5f, "%s: node %d %f big", what, i, m->scale);
		cross_product3d(&m->up, &m->forward, &left);
		for (k = 0; k < 3; k++)
			CHECK(fabsf(left.n[k] - m->left.n[k]) < 1e-3f, "%s: node %d's axes not square", what, i);
	}
	/* the head's place from the eyes, in its own axes */
	head = drawn[HEAD].position;
	vector_from_points3d(&target.eyes, &head, &eyes);
	CHECK(fabsf(dot_product3d(&eyes, &target.head_up) + 0.036f * target.size) < 1e-4f &&
		fabsf(dot_product3d(&eyes, &target.head_forward) + 0.026f * target.size) < 1e-4f, "%s: the head not under the eyes", what);
	for (i = 0; i < 2 && reached; i++)
	{
		real_matrix4x3 palm;
		if (!target.hands[i]) continue;
		vr_body_palm(model, (short)i, drawn, &palm);
		CHECK(apart(&palm.position, &target.grips[i]) < 1e-4f, "%s %d: hand %d is %f from the player's (from the shoulder %f)", what, whole_step, i,
			apart(&palm.position, &target.grips[i]), apart(&target.grips[i], &drawn[i ? 14 : L_UPPER].position));
		CHECK(dot_product3d(&palm.forward, &target.grip_forwards[i]) > 0.9999f && dot_product3d(&palm.up, &target.grip_ups[i]) > 0.9999f,
			"%s: hand %d holds along the player's way", what, i);
		{
			/* (the hand too small to see: its fingers are drawn in its place) */
			short node = model->arms[i][_vr_body_end];
			real scale = drawn[node].scale;

			drawn[node].scale = 0.001f;
			vr_body_palm(model, (short)i, drawn, &palm);
			drawn[node].scale = scale;
			CHECK(apart(&palm.position, &target.grips[i]) < 1e-4f, "%s: hidden hand %d holds %f off", what, i,
				apart(&palm.position, &target.grips[i]));
		}
	}
}
static void feet_kept(char const *what)
{
	CHECK(apart(&drawn[L_FOOT].position, &game[L_FOOT].position) < 1e-4f && apart(&drawn[R_FOOT].position, &game[R_FOOT].position) < 1e-4f,
		"%s: the feet moved %f and %f", what, apart(&drawn[L_FOOT].position, &game[L_FOOT].position),
		apart(&drawn[R_FOOT].position, &game[R_FOOT].position));
}
/* how far a node is ahead of another, the way the body faces */
static real ahead(short node, short other)
{ real_vector3d v; vector_from_points3d(&drawn[other].position, &drawn[node].position, &v); return dot_product3d(&v, &target.forward); }

int main(int count, char **arguments)
{
	char const *case_name = count > 1 ? arguments[1] : "";
	struct vr_body_model const *model;
	int step;

	make_model();
	CASE("stand") {
		for (step = 0; step < 12; step++)
		{
			real yaw = step * 0.5235988f;
			stand(yaw); model = pose(yaw); whole(model, "stand", TRUE); feet_kept("stand");
			CHECK(apart(&drawn[PELVIS].position, &game[PELVIS].position) < 0.02f, "the hips are %f from the game's",
				apart(&drawn[PELVIS].position, &game[PELVIS].position));
		}
	} else CASE("hands") {
		/* one up, one down behind, across, spread, turned over */
		static real const places[][3] = { { 0.05f, 0.1f, 0.8f }, { -0.08f, 0.14f, 0.36f }, { 0.15f, -0.08f, 0.5f }, { 0.02f, 0.31f, 0.56f } };
		for (step = 0; step < 4; whole_step = ++step)
		{
			real_vector3d down;
			stand(1.0f);
			at(&target.grips[0], places[step][0], places[step][1], places[step][2]);
			at(&target.grips[1], places[3 - step][0], -places[3 - step][1], places[3 - step][2]);
			if (step == 1) { set(&target.grip_forwards[0], 0, 0, -1); set(&target.grip_ups[0], 1, 0, 0); }
			model = pose(1.0f); whole(model, "hands", TRUE); feet_kept("hands");
			vector_from_points3d(&drawn[L_UPPER].position, &drawn[L_FORE].position, &down);
			CHECK(step == 0 || down.k < 0.02f, "the left elbow is up: %f", down.k);
			CHECK(apart(&drawn[FINGER].position, &drawn[L_HAND].position) > 0.03f &&
				apart(&drawn[FINGER].position, &drawn[L_HAND].position) < 0.04f, "the finger left behind its hand");
		}
	} else CASE("far") {
		real_vector3d reach;
		stand(0.0f); at(&target.grips[0], 0.0f, 2.0f, 0.57f); model = pose(0.0f); whole(model, "far", FALSE);
		vector_from_points3d(&drawn[L_UPPER].position, &drawn[L_HAND].position, &reach);
		CHECK(magnitude3d(&reach) > 0.21f && reach.j / magnitude3d(&reach) > 0.99f, "a hand beyond the arm is reached for, the arm straight");
		CHECK(drawn[L_UPPER].position.y - target.origin.y > 0.11f && drawn[L_UPPER].position.y - target.origin.y < 0.125f,
			"the shoulder goes a little after it: %f", drawn[L_UPPER].position.y - target.origin.y);
	} else CASE("lost") {
		stand(0.0f); target.hands[0] = FALSE; model = pose(0.0f); whole(model, "lost", TRUE);
		CHECK(drawn[L_HAND].position.z - 1.0f < 0.4f && drawn[L_HAND].position.y + 3.0f > 0.08f, "an unknown hand hangs at its side");
	} else CASE("crouch") {
		static real const down[] = { 0.05f, 0.15f, 0.25f, 0.35f, 0.45f };
		for (step = 0; step < 5; step++)
		{
			stand(2.0f); target.eyes.z -= down[step]; target.grips[0].z -= down[step]; target.grips[1].z -= down[step];
			model = pose(2.0f); whole(model, "crouch", TRUE);
			CHECK(step == 4 || apart(&drawn[L_FOOT].position, &game[L_FOOT].position) < 1e-4f, "%d: the feet stay on the ground", step);
			CHECK(drawn[PELVIS].position.z - target.origin.z > 0.09f, "%d: the hips in the ground: %f", step,
				drawn[PELVIS].position.z - target.origin.z);
			CHECK(step == 4 || (ahead(L_CALF, L_FOOT) > (step < 3 ? 0.02f : -0.03f) && ahead(L_CALF, L_THIGH) > 0.02f), "%d: the knee ahead (%f, %f)", step,
				ahead(L_CALF, L_FOOT), ahead(L_CALF, L_THIGH));
			CHECK(ahead(PELVIS, L_FOOT) < 0.0f, "%d: the hips go back: %f", step, ahead(PELVIS, L_FOOT));
		}
	} else CASE("lean") {
		stand(0.0f); target.eyes.y += 0.09f; target.eyes.x += 0.05f; target.eyes.z -= 0.03f; model = pose(0.0f); whole(model, "lean", TRUE);
		feet_kept("lean");
		CHECK(drawn[PELVIS].position.y - target.origin.y < 0.05f && drawn[NECK].position.y - target.origin.y > 0.08f, "the back leans, the hips half as far");
	} else CASE("hop") {
		stand(0.0f); target.eyes.z += 0.12f; target.grips[0].z += 0.12f; target.grips[1].z += 0.12f; model = pose(0.0f); whole(model, "hop", TRUE);
		CHECK(drawn[L_FOOT].position.z - game[L_FOOT].position.z > 0.1f, "the feet leave the ground: %f", drawn[L_FOOT].position.z - game[L_FOOT].position.z);
	} else CASE("size") {
		stand(0.5f); target.size = 0.9f; target.eyes.z = 0.58f; target.grips[0].z = target.grips[1].z = 0.44f; model = pose(0.5f);
		whole(model, "size", TRUE);
		CHECK(fabsf(drawn[L_FOOT].position.z - 1.0f - 0.067f * 0.9f) < 1e-4f, "a shorter body's feet on the ground");
		CHECK(ahead(L_CALF, L_FOOT) < 0.05f, "a shorter player does not crouch: the knee %f ahead", ahead(L_CALF, L_FOOT));
	} else CASE("legs") {
		/* the hips turned a third of a right angle by the pose: squared */
		real_vector3d facing;
		stand(0.0f);
		for (step = 0; step < ROOT_NODES; step++)
		{ at(&game[step].position, nodes_of[step].x, nodes_of[step].y, nodes_of[step].z); turn_point(&game[step].position, -0.5f); }
		set(&facing, 1, 0, 0);
		model = vr_body_model_get(7, ROOT_NODES);
		CHECK(fabsf(vr_body_stance(model, game, &facing) - 0.5f) < 1e-3f, "the stance: %f", vr_body_stance(model, game, &facing));
		target.legs_turn = vr_body_stance(model, game, &facing); model = pose(0.0f); whole(model, "legs", TRUE);
		CHECK(fabsf(ahead(L_FOOT, R_FOOT)) < 1e-3f, "the feet square: %f", ahead(L_FOOT, R_FOOT));
		turn(&facing, 2.0f);
		CHECK(vr_body_stance(model, game, &facing) == 0.0f, "further than a stance, none");
	} else CASE("steps") {
		/* a foot that bears goes back under the body, its heel rising about its ball: shorter steps, and the ball goes back that much less */
		real_point3d ball[2], origin; real_vector3d axis; int i;
		model = vr_body_model_get(7, ROOT_NODES);
		for (i = 0; i < 2; i++)
		{
			real pitch = i * 0.6f;
			real_matrix4x3 *foot = &game[L_FOOT];
			stand(0.0f);
			set(&foot->forward, (real)-sin(pitch), 0, (real)-cos(pitch)); set(&foot->left, (real)cos(pitch), 0, (real)-sin(pitch)); set(&foot->up, 0, -1, 0);
			at(&ball[0], target.origin.x + 0.1f - i * 0.08f, target.origin.y + 0.05f, target.origin.z + 0.01f);
			point_from_line3d(&ball[0], &foot->forward, -0.065f, &foot->position); point_from_line3d(&foot->position, &foot->left, -0.054f, &foot->position);
			target.step_less = 0.4f; set(&target.step_way, 1, 0, 0);
			target.legs_forward = target.forward;
			at(&target.eyes, target.origin.x + 0.018f, target.origin.y, target.origin.z + 0.645f);
			CHECK(vr_body_pose(model, &target, game, drawn), "posed");
			foot = &drawn[L_FOOT];
			point_from_line3d(&foot->position, &foot->forward, 0.065f, &ball[0]); point_from_line3d(&ball[0], &foot->left, 0.054f, &ball[0]);
			CHECK(fabsf(ball[0].x - target.origin.x - 0.6f * (0.1f - i * 0.08f)) < 1e-4f && fabsf(ball[0].y - target.origin.y - 0.05f) < 1e-4f &&
				fabsf(ball[0].z - target.origin.z - 0.006f) < 1e-4f, "the ball %d at %f %f %f", i, ball[0].x - target.origin.x, ball[0].y - target.origin.y, ball[0].z - target.origin.z);
			CHECK(dot_product3d(&drawn[L_FOOT].forward, &game[L_FOOT].forward) > 0.9999f, "the foot turned as it was");
			/* that ball, told before the body is posed, for vr_feet.c; and the foot held off it, as far whatever the body's size */
			{
				real_point3d soles[2][2], held; int size;
				for (size = 0; size < 2; size++)
				{
					target.size = size ? 0.85f : 1.0f; target.eyes.z = target.origin.z + 0.6f * target.size; set(&target.foot_shift[0], 0, 0, 0);
					vr_body_soles(model, &target, game, soles);
					if (!size) CHECK(apart(&soles[0][1], &ball[0]) < 1e-4f && fabsf(apart(&soles[0][0], &soles[0][1]) - 0.084f) < 1e-3f, "the sole");
					CHECK(vr_body_pose(model, &target, game, drawn), "posed"); held = drawn[L_FOOT].position;
					set(&target.foot_shift[0], -0.01f, -0.005f, 0); CHECK(vr_body_pose(model, &target, game, drawn), "posed");
					CHECK(fabsf(drawn[L_FOOT].position.x - held.x + 0.01f) < 1e-4f && fabsf(drawn[L_FOOT].position.y - held.y + 0.005f) < 1e-4f,
						"held %f %f", drawn[L_FOOT].position.x - held.x, drawn[L_FOOT].position.y - held.y);
				}
				target.size = 1.0f; set(&target.foot_shift[0], 0, 0, 0);
			}
		}
	} else CASE("neck") {
		stand(0.0f); target.neck_given = TRUE; at(&target.neck, -0.06f, 0.0f, 0.57f); model = pose(0.0f); whole(model, "neck", TRUE); feet_kept("neck");
		CHECK(apart(&drawn[NECK].position, &target.neck) < 1e-3f, "the neck where it is given: %f", apart(&drawn[NECK].position, &target.neck));
		CHECK(fabsf(ahead(PELVIS, NECK)) < 0.03f, "the back upright under it: %f", ahead(PELVIS, NECK));
	} else CASE("astride") {
		/* the hips and the feet where they are given, each knee its way, whatever the body's size and wherever the head leans */
		static real const sizes[2] = { 1.0f, 0.85f };
		for (step = 0; step < 4; step++)
		{
			int i;
			stand(0.0f); target.size = sizes[step & 1];
			at(&target.eyes, step > 1 ? 0.09f : 0.018f, 0.0f, 0.6f);
			at(&target.grips[0], 0.17f, 0.07f, 0.45f); at(&target.grips[1], 0.17f, -0.07f, 0.45f);
			target.astride = TRUE; at(&target.hips, -0.03f, 0.02f, 0.36f);
			at(&target.feet[0], 0.04f, 0.13f, 0.17f); at(&target.feet[1], 0.05f, -0.12f, 0.18f);
			turn_point(&target.hips, 0.0f); turn_point(&target.feet[0], 0.0f); turn_point(&target.feet[1], 0.0f);
			set(&target.knees[0], 1.0f, 0.6f, 0.3f); set(&target.knees[1], 1.0f, -0.6f, 0.3f);
			model = pose(0.0f); whole(model, "astride", TRUE);
			/* (as high as the back is long) */
			CHECK(fabsf(drawn[PELVIS].position.x - target.hips.x) < 1e-4f && fabsf(drawn[PELVIS].position.y - target.hips.y) < 1e-4f &&
				fabsf(drawn[PELVIS].position.z - target.hips.z) < 0.09f, "%d: the hips %f %f %f off", step, drawn[PELVIS].position.x - target.hips.x,
				drawn[PELVIS].position.y - target.hips.y, drawn[PELVIS].position.z - target.hips.z);
			for (i = 0; i < 2; i++)
			{
				real_vector3d knee;
				CHECK(apart(&drawn[i ? R_FOOT : L_FOOT].position, &target.feet[i]) < 1e-3f, "%d: foot %d %f off", step, i,
					apart(&drawn[i ? R_FOOT : L_FOOT].position, &target.feet[i]));
				vector_from_points3d(&target.hips, &drawn[L_CALF + i].position, &knee);
				CHECK(dot_product3d(&knee, &target.knees[i]) > 0.05f && (i ? -knee.j : knee.j) > 0.03f, "%d: knee %d at %f %f %f", step, i,
					knee.i, knee.j, knee.k);
			}
		}
	} else CASE("bones") {
		CHECK(vr_body_model_get(7, ROOT_NODES) != NULL && vr_body_model_get(7, ROOT_NODES)->palms[1].position.x == 0.045f, "the palms");
		strcpy(nodes[L_HAND].name, "tail");
		CHECK(vr_body_model_get(8, ROOT_NODES) == NULL && vr_body_model_get(7, ROOT_NODES) != NULL, "a model without a hand has none");
		CHECK(vr_body_model_get(8, ROOT_NODES) == NULL, "nor asked again");
		vr_body_reset();
		CHECK(vr_body_model_get(7, ROOT_NODES) == NULL, "a new map's found anew");
		make_model(); vr_body_reset(); nodes[3].parent_node_index = 6;
		CHECK(vr_body_model_get(7, ROOT_NODES) == NULL, "a parent after its node");
		make_model(); vr_body_reset(); nodes[L_FORE].parent_node_index = 0;
		CHECK(vr_body_model_get(7, ROOT_NODES) == NULL, "three bones that are no arm");
	} else CASE("wild") {
		/* whatever a machine sends: no nodes but numbers */
		stand(0.0f); set(&target.head_forward, 0, 0, 0); model = vr_body_model_get(7, ROOT_NODES);
		target.legs_forward = target.forward;
		CHECK(!vr_body_pose(model, &target, game, drawn), "a head with no way: the game's pose");
		for (step = 0; step < 4000; step++)
		{
			int i, k;
			stand(0.0f);
			for (k = 0; k < 3; k++)
			{
				target.eyes.n[k] += (rand() % 201 - 100) * 0.005f;
				target.head_forward.n[k] = (real)(rand() % 21 - 10); target.head_up.n[k] = (real)(rand() % 21 - 10);
				for (i = 0; i < 2; i++)
				{
					target.grips[i].n[k] = target.eyes.n[k] + (rand() % 201 - 100) * 0.004f;
					target.grip_forwards[i].n[k] = (real)(rand() % 21 - 10); target.grip_ups[i].n[k] = (real)(rand() % 21 - 10);
				}
			}
			target.legs_forward = target.forward;
			turn_point(&target.eyes, 0.0f);
			for (i = 0; i < 2; i++) turn_point(&target.grips[i], 0.0f);
			if (!vr_body_pose(model, &target, game, drawn)) continue;
			for (i = 0; i < ROOT_NODES; i++)
				for (k = 0; k < 13; k++)
					CHECK(((real *)&drawn[i])[k] > -100.0f && ((real *)&drawn[i])[k] < 100.0f, "try %d: node %d's %d", step, i, k);
		}
	} else return 2;
	return 0;
}
