#include "harness.h"
#include <math.h>
/* The weapon in a headset's other hand drawn at that hand, along the way it
points, and its shots from its muzzle there (port/linux/game/dual_wield.c),
wherever the game's pose, the hand it is attached to and the body as drawn
have it. */
typedef struct real_matrix4x3
{ real scale; union { real n[3][3]; struct { real_vector3d forward, left, up; }; }; real_point3d position; } real_matrix4x3;
typedef struct { real yaw; } real_quaternion;
typedef struct { real_quaternion rotation; real_point3d translation; real scale; } real_orientation;
enum { UNIT = 5, WEAPON = 6, DUAL_WIELD_DRAWN = 4, DUAL_WIELD_NODES = 32 };
struct tag_block { long count; void *address; };
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&((type *)(block)->address)[index])
struct model_node { real_quaternion default_rotation; real_point3d default_translation; };
static struct model_node root_node;
static struct model { struct tag_block nodes; } gun = { { 1, &root_node } };
static struct object_definition { struct { struct { long index; } model; } object; } definition_of = { { { 3 } } };
#define object_definition_get(index) (&definition_of)
#define model_definition_get(index) (&gun)
struct object_datum { long definition_index; struct { struct { long size; } node_matrices; } object; };
static struct object_datum unit, weapon;
static real_matrix4x3 body[3], ticked[2], grip_of;
struct object_marker { real_matrix4x3 matrix; };
static real_matrix4x3 muzzle_at;
static short object_get_marker_by_name(long index, char const *name, struct object_marker *marker, short most) { marker->matrix = muzzle_at; return 1; }
#define object_get_node_matrix(index, node) (&ticked[node])
static boolean first_person, posed;
static boolean vr_render_other_hand_muzzle(long index, real_point3d *origin, real_vector3d *forward) { return first_person; }
static struct object_datum *object_get(long index) { return index == UNIT ? &unit : &weapon; }
static void *object_header_block_get(long index, void const *block) { (void)block; CHECK(index == WEAPON, "the weapon's own"); return ticked; }
static long dual_wield_holder(long index) { return index == WEAPON ? UNIT : NONE; }
static struct { long object_index, frame; short node_count; real_matrix4x3 nodes[DUAL_WIELD_NODES]; } dual_wield_drawn[DUAL_WIELD_DRAWN];
static boolean gripped = TRUE;
static int vr_render_off_hand_grip(long index, struct real_matrix4x3 *grip) { *grip = grip_of; return gripped && index == UNIT; }
static boolean dual_wield_posed_grip(long index, real_matrix4x3 *grip) { *grip = grip_of; return posed; }
static real_vector3d const *row(real_matrix4x3 const *m, int k) { return k == 0 ? &m->forward : k == 1 ? &m->left : &m->up; }
static real_matrix4x3 *matrix4x3_multiply(real_matrix4x3 const *a, real_matrix4x3 const *b, real_matrix4x3 *result)
{
	real_matrix4x3 m; int i, k, j;
	m.scale = a->scale * b->scale;
	for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) for (m.n[i][k] = 0, j = 0; j < 3; j++) m.n[i][k] += b->n[i][j] * a->n[j][k];
	m.position.x = a->position.x + a->scale * (b->position.x * a->n[0][0] + b->position.y * a->n[1][0] + b->position.z * a->n[2][0]);
	m.position.y = a->position.y + a->scale * (b->position.x * a->n[0][1] + b->position.y * a->n[1][1] + b->position.z * a->n[2][1]);
	m.position.z = a->position.z + a->scale * (b->position.x * a->n[0][2] + b->position.y * a->n[1][2] + b->position.z * a->n[2][2]);
	*result = m; return result;
}
static void matrix4x3_inverse(real_matrix4x3 const *a, real_matrix4x3 *result)
{
	real_matrix4x3 m, at = *a; int i, k;
	m.scale = 1.0f / a->scale;
	for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) m.n[i][k] = a->n[k][i];
	memset(&m.position, 0, sizeof(m.position));
	at.position.x = -at.position.x; at.position.y = -at.position.y; at.position.z = -at.position.z;
	{ real_matrix4x3 point = m, turned = m; point.position = at.position; matrix4x3_multiply(&turned, &point, &point); m.position = point.position; }
	*result = m;
}
static void matrix4x3_from_point_and_vectors(real_matrix4x3 *m, real_point3d const *p, real_vector3d const *f, real_vector3d const *u)
{
	m->scale = 1.0f; m->forward = *f; m->up = *u; m->position = *p;
	m->left.i = u->j * f->k - u->k * f->j; m->left.j = u->k * f->i - u->i * f->k; m->left.k = u->i * f->j - u->j * f->i;
}
static void matrix4x3_transform_point(real_matrix4x3 const *m, real_point3d const *p, real_point3d *result)
{ real_matrix4x3 at = *m; at.position = *p; matrix4x3_multiply(m, &at, &at); *result = at.position; }
static void matrix4x3_from_orientation(real_matrix4x3 *m, real_orientation const *o)
{
	real_vector3d f = { 0 }, u = { 0 };
	f.i = cosf(o->rotation.yaw); f.j = sinf(o->rotation.yaw); u.k = 1;
	matrix4x3_from_point_and_vectors(m, &o->translation, &f, &u); m->scale = o->scale;
}
#include "under_test.inc"

static void frame_of(real_matrix4x3 *m, real yaw, real roll, real x, real y, real z)
{
	real_vector3d f, u;
	real_point3d p;
	f.i = cosf(yaw); f.j = sinf(yaw); f.k = 0; u.i = sinf(yaw) * sinf(roll); u.j = -cosf(yaw) * sinf(roll); u.k = cosf(roll);
	p.x = x; p.y = y; p.z = z;
	matrix4x3_from_point_and_vectors(m, &p, &f, &u);
}
static void same(real_matrix4x3 const *a, real_matrix4x3 const *b, char const *what)
{
	int i, k;
	for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) CHECK(fabsf(a->n[i][k] - b->n[i][k]) < 1e-4f, "%s: axis %d", what, i);
	CHECK(fabsf(a->position.x - b->position.x) < 1e-4f && fabsf(a->position.y - b->position.y) < 1e-4f && fabsf(a->position.z - b->position.z) < 1e-4f,
		"%s: at %f %f %f, not %f %f %f", what, a->position.x, a->position.y, a->position.z, b->position.x, b->position.y, b->position.z);
}

int main(int count, char **arguments)
{
	char const *case_name = count > 1 ? arguments[1] : "";
	real_matrix4x3 rest, local, origin, expected[2], blended[2], *nodes;

	weapon.object.node_matrices.size = sizeof(ticked);
	/* its root a little ahead of its origin and turned from it; its origin where the game's pose had the hand */
	root_node.default_translation.x = 0.056f; root_node.default_translation.z = 0.037f; root_node.default_rotation.yaw = 0.2f;
	frame_of(&rest, 0.2f, 0, 0.056f, 0, 0.037f); frame_of(&origin, 0.3f, 1.2f, 10.1f, 5.0f, 0.4f);
	frame_of(&grip_of, -0.5f, 0.1f, 10.25f, 5.3f, 0.5f); frame_of(&local, 0, 0, 0.1f, 0, 0.02f);
	matrix4x3_multiply(&origin, &rest, &ticked[0]); matrix4x3_multiply(&ticked[0], &local, &ticked[1]);
	matrix4x3_multiply(&grip_of, &rest, &expected[0]); matrix4x3_multiply(&expected[0], &local, &expected[1]);
	CASE("posed") {
		nodes = dual_wield_node_matrices(WEAPON, NULL, 1);
		same(&nodes[0], &expected[0], "the weapon's origin at the grip, along it"); same(&nodes[1], &expected[1], "all of it");
		CHECK(dual_wield_node_matrices(WEAPON, NULL, 1) == nodes, "once a frame");
	} else CASE("shot") {
		real_point3d from = { 0 }; real_vector3d along = { 0 };
		CHECK(!dual_wield_projectile_ray(UNIT, &from, &along), "not a weapon in an other hand");
		muzzle_at = ticked[1];
		CHECK(dual_wield_projectile_ray(WEAPON, &from, &along), "a shot");
		origin = expected[1]; origin.position = from; same(&origin, &expected[1], "from its muzzle at the hand");
		CHECK(along.i == grip_of.forward.i && along.j == grip_of.forward.j, "along where it points");
		gripped = FALSE; CHECK(!dual_wield_projectile_ray(WEAPON, &from, &along), "no hand, the game's");
		posed = TRUE; CHECK(dual_wield_projectile_ray(WEAPON, &from, &along), "another player's as their pose says");
		definition_of.object.model.index = NONE; CHECK(dual_wield_projectile_ray(WEAPON, &from, &along), "one with no model");
	} else CASE("moved") {
		/* its nodes already moved with the drawn body's hand */
		frame_of(&blended[0], 2.0f, 0.4f, 10.3f, 5.1f, 0.3f); matrix4x3_multiply(&blended[0], &local, &blended[1]);
		nodes = dual_wield_node_matrices(WEAPON, blended, 1);
		same(&nodes[0], &expected[0], "from wherever it was drawn"); same(&nodes[1], &expected[1], "all of it");
	} else CASE("others") {
		CHECK(dual_wield_node_matrices(UNIT, body, 1) == body, "nothing else's");
		gripped = FALSE; CHECK(dual_wield_node_matrices(WEAPON, blended, 1) == blended, "another player's where their body holds it");
	} else return 2;
	return 0;
}
