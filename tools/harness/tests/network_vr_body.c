#include "harness.h"
#include <math.h>
/* Whose body is posed as its player stands, and by what
(port/linux/game/network_vr_body.c): this machine's player's from the pose
of this very frame, another's from the pose their machine sent; the weapon at
the hand that holds it, none in bare hands; the legs squared with the body.
(vr_body.c's posing is stood in for: each node moved by the eyes' place, the
hands where they hold.) */
typedef unsigned short word;
typedef struct real_matrix4x3 { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
#define VALID_INDEX(index, count) ((index) >= 0 && (index) < (count))
#define PIN(v, a, b) ((v) < (a) ? (a) : (v) > (b) ? (b) : (v))
#define csmemset memset
#define csmemcpy memcpy
#define SET_FLAG(flags, bit, on) ((flags) = (on) ? (flags) | FLAG(bit) : (flags) & ~FLAG(bit))
enum { _object_type_biped, _object_type_vehicle, _object_type_weapon };
enum { _object_dead_bit = 2, MAXIMUM_TRACKED_PLAYERS = 16, MAXIMUM_WEAPONS_PER_UNIT = 4, NODES = 4, HAND_L = 1, HAND_R = 2 };
struct object_fields { short type; long parent_object_index; short parent_node_index; unsigned long damage_flags; real_point3d position; real_vector3d forward;
	struct { long size; } node_matrices; };
struct object_datum { long definition_index; struct object_fields object; };
struct unit_datum { long definition_index; struct object_fields object; struct { long player_index; short current_weapon_index; long weapon_object_indices[4]; } unit; };
struct object_definition { struct { struct { long index; } model; } object; };
struct biped_definition { struct { struct { long index; } model; } object; struct { real standing_camera_height; } biped; };
static struct object_definition object_definition_of = { { { 3 } } };
static struct biped_definition biped_definition_of = { { { 3 } }, { 0.62f } };
#define object_definition_get(index) (&object_definition_of)
#define biped_definition_get(index) (&biped_definition_of)
/* 0: this machine's player, 1: another's, 2: the first's weapon, 3: the
other's, 4: a flat player, 5: a vehicle */
enum { OWN, OTHER, OWN_WEAPON, OTHER_WEAPON, FLAT, VEHICLE, OBJECTS };
static struct unit_datum objects[OBJECTS];
static real_matrix4x3 nodes_of[OBJECTS][NODES];
static struct object_datum *object_try_and_get(long index) { return index == NONE ? NULL : (struct object_datum *)&objects[index]; }
static void *object_header_block_get(long index, void const *block) { (void)block; return nodes_of[index]; }
static long tick = 100;
static long game_time_get(void) { return tick; }
static real fraction = 1.0f;
static real render_interpolation_fraction(void) { return fraction; }
static boolean poses_kept;
static boolean network_vr_poses_kept(void) { return poses_kept; }
static real dot_product3d(real_vector3d const *a, real_vector3d const *b) { return a->i*b->i + a->j*b->j + a->k*b->k; }
static real normalize3d(real_vector3d *v)
{ real length = (real)sqrt(dot_product3d(v, v)); if (length < 1e-4f) return 0.0f; v->i /= length; v->j /= length; v->k /= length; return length; }
static real_point3d *point_from_line3d(real_point3d const *p, real_vector3d const *v, real t, real_point3d *result)
{ result->x = p->x + v->i*t; result->y = p->y + v->j*t; result->z = p->z + v->k*t; return result; }
static real_vector3d *vector3d_from_angle(real_vector3d *v, real angle) { v->i = (real)cos(angle); v->j = (real)sin(angle); v->k = 0.0f; return v; }
/* (nodes that only move) */
static void matrix4x3_multiply(real_matrix4x3 const *a, real_matrix4x3 const *b, real_matrix4x3 *result)
{
	real_matrix4x3 m = *b;
	m.scale = a->scale * b->scale;
	m.position.x = a->position.x + a->scale * b->position.x; m.position.y = a->position.y + a->scale * b->position.y;
	m.position.z = a->position.z + a->scale * b->position.z;
	*result = m;
}
static void matrix4x3_inverse(real_matrix4x3 const *a, real_matrix4x3 *result)
{
	real_matrix4x3 m = *a;
	m.scale = 1.0f / a->scale;
	m.position.x = -a->position.x * m.scale; m.position.y = -a->position.y * m.scale; m.position.z = -a->position.z * m.scale;
	*result = m;
}
#include "network_vr_pose.h"
#include "vr_body.h"
static struct network_vr_pose sent;
static boolean sent_valid;
static struct network_vr_pose const *network_vr_pose_get(long player) { return player == 1 && sent_valid ? &sent : NULL; }

static struct vr_body_model model_of;
static struct vr_body_target posed_by;
static int posed_count;
static real stance_of;
struct vr_body_model const *vr_body_model_get(long model_index, short node_count) { return model_index == 3 && node_count == NODES ? &model_of : NULL; }
real vr_body_angle(real angle) { return (real)atan2(sin(angle), cos(angle)); }
real vr_body_stance(struct vr_body_model const *model, real_matrix4x3 const *nodes, real_vector3d const *facing) { return stance_of; }
boolean vr_body_pose(struct vr_body_model const *model, struct vr_body_target const *target, real_matrix4x3 const *game, real_matrix4x3 *nodes)
{
	posed_by = *target; posed_count++;
	nodes[0].position = target->eyes; nodes[0].scale = target->size;
	nodes[HAND_L].position = target->grips[0]; nodes[HAND_R].position = target->grips[1];
	nodes[HAND_L].scale = nodes[HAND_R].scale = target->size;
	return TRUE;
}
static void vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *v) { v->i = b->x - a->x; v->j = b->y - a->y; v->k = b->z - a->z; }
static void cross_product3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *c)
{ c->i = a->j * b->k - a->k * b->j; c->j = a->k * b->i - a->i * b->k; c->k = a->i * b->j - a->j * b->i; }
void vr_body_palm(struct vr_body_model const *model, short side, real_matrix4x3 const *nodes, real_matrix4x3 *palm)
{ *palm = nodes[side ? HAND_R : HAND_L]; }
void vr_body_soles(struct vr_body_model const *model, struct vr_body_target const *target, real_matrix4x3 const *game, real_point3d soles[2][2])
{ memset(soles, 0, sizeof(real_point3d) * 4); }
#include "vr_feet.h"
/* (each foot held a hand's breadth on, over ground that is still) */
static int feet_of = NONE; static boolean feet_go;
void vr_feet_hold(short player, long unit_index, long now, real part, real_point3d const *origin, real_point3d soles[2][NUMBER_OF_VR_SOLE_ENDS],
	boolean goes, real_vector3d shift[2])
{ feet_of = player; feet_go = goes; memset(shift, 0, sizeof(real_vector3d) * 2); shift[1].i = 0.03f; }
real_matrix4x3 *render_interpolation_object_node_matrices(long object_index);
#include "vr_gait.h"
static struct vr_gait_steps steps_of;
/* the helmet off the head of this machine's player (vr_helmet_view.c) */
static int bare, bare_others;
void vr_helmet_bare(long unit_index, short head, real_matrix4x3 *nodes)
{ if (unit_index != OWN) bare_others++; else if (bare) nodes[head].scale *= 0.5f; }
void vr_gait_drawn(long unit_index, struct vr_gait_steps *steps) { *steps = steps_of; }
/* (a weapon's origin on its root) */
static int origins;
void dual_wield_origin(long index, real_matrix4x3 const *root, real_matrix4x3 *origin)
{ *origin = *root; origin->position.x -= 0.05f; origins++; }
#include "network_vr_body.h"
/* (astride a vehicle that goes to the left: vr_board.c) */
static boolean rides;
static long rides_not = NONE;
static int vr_board_legs(long unit_index, float hips[3], float feet[2][3], float knees[2][3], float forward[3])
{
	if (!rides || unit_index == rides_not) return 0;
	hips[0] = 1; hips[1] = 2; hips[2] = 3; feet[1][0] = 4; feet[1][2] = 5; knees[0][1] = 6; forward[0] = 0; forward[1] = 2; forward[2] = 7;
	return 1;
}
static boolean fingers_shown;
#define network_vr_hand_shown(pose, side, place) (fingers_shown && (pose)->fingers[side].free)
#include "under_test.inc"
static long frame = 5;
real_matrix4x3 *render_interpolation_object_node_matrices(long object_index)
{ return network_vr_body_node_matrices(object_index, nodes_of[object_index], frame); }

static void place(real_point3d *p, real x, real y, real z) { p->x = x; p->y = y; p->z = z; }
static void set(real_vector3d *v, real i, real j, real k) { v->i = i; v->j = j; v->k = k; }
static boolean is(real_point3d const *p, real x, real y, real z) { return fabsf(p->x - x) < 1e-4f && fabsf(p->y - y) < 1e-4f && fabsf(p->z - z) < 1e-4f; }
static void begin(void)
{
	int i, k;
	model_of.arms[0][2] = HAND_L; model_of.arms[1][2] = HAND_R;
	for (i = 0; i < OBJECTS; i++)
	{
		objects[i].object.type = i == VEHICLE ? _object_type_vehicle : i == OWN_WEAPON || i == OTHER_WEAPON ? _object_type_weapon : _object_type_biped;
		objects[i].object.parent_object_index = i == OWN_WEAPON ? OWN : i == OTHER_WEAPON ? OTHER : NONE;
		objects[i].object.parent_node_index = HAND_R;
		objects[i].object.node_matrices.size = NODES * sizeof(real_matrix4x3);
		set(&objects[i].object.forward, 1, 0, 0);
		objects[i].unit.player_index = i == OWN ? 0 : i == OTHER ? 1 : i == FLAT ? 2 : NONE;
		for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT; k++) objects[i].unit.weapon_object_indices[k] = NONE;
		objects[i].unit.current_weapon_index = i == OWN || i == OTHER ? 1 : NONE;
		objects[i].unit.weapon_object_indices[1] = i == OWN ? OWN_WEAPON : i == OTHER ? OTHER_WEAPON : NONE;
		place(&objects[i].object.position, 10.0f * i, 0, 0);
		for (k = 0; k < NODES; k++) { memset(&nodes_of[i][k], 0, sizeof(nodes_of[i][k])); nodes_of[i][k].scale = 1.0f; place(&nodes_of[i][k].position, 10.0f * i, 0.1f * k, 0.4f); }
	}
	/* (each weapon a little ahead of its hand) */
	for (k = 0; k < NODES; k++)
	{
		place(&nodes_of[OWN_WEAPON][k].position, 0.05f, 0.2f, 0.4f);
		place(&nodes_of[OTHER_WEAPON][k].position, 10.05f, 0.2f, 0.4f);
	}
	memset(&sent, 0, sizeof(sent));
	set(&sent.head, 0.02f, 0, 0.62f); set(&sent.head_forward, 1, 0, 0); set(&sent.head_up, 0, 0, 1);
	set(&sent.hands[0], 0.2f, 0.1f, 0.5f); set(&sent.hands[1], 0.2f, -0.1f, 0.5f);
	SET_FLAG(sent.flags, _network_vr_pose_left_hand_bit, TRUE); SET_FLAG(sent.flags, _network_vr_pose_right_hand_bit, TRUE);
}

int main(int count, char **arguments)
{
	char const *case_name = count > 1 ? arguments[1] : "";
	real_vector3d ahead;
	real_matrix4x3 const *nodes;

	begin(); set(&ahead, 1, 0, 0);
	CASE("own") {
		struct network_vr_pose pose = sent;
		real_point3d neck = { 0, 0, 0 };
		CHECK(!network_vr_bodies(), "no headset's body: nothing posed");
		CHECK(render_interpolation_object_node_matrices(OWN) == nodes_of[OWN], "this machine's player's as the game's");
		network_vr_body_own_set(OWN, &pose, &ahead, 0.558f, 0.01f);
		CHECK(network_vr_bodies(), "a headset's player's body with no network");
		bare = 1;
		CHECK(fabsf(render_interpolation_object_node_matrices(OWN)[0].scale - 0.45f) < 1e-4f, "its helmet off: a smaller head");
		bare = 0; posed_count = 0; network_vr_body_own_set(OWN, &pose, &ahead, 0.558f, 0.01f);
		nodes = render_interpolation_object_node_matrices(OWN);
		CHECK(is(&nodes[0].position, 0.02f, 0, 0.62f) && fabsf(nodes[0].scale - 0.9f) < 1e-4f, "the head at the eyes, as tall as the player");
		nodes = render_interpolation_object_node_matrices(OWN_WEAPON);
		CHECK(is(&nodes[0].position, 0.25f, -0.1f, 0.5f) && fabsf(nodes[0].scale - 1.0f) < 1e-4f, "the weapon at its hand, its own size: %f %f %f",
			nodes[0].position.x, nodes[0].position.y, nodes[0].position.z);
		CHECK(posed_count == 1, "posed once a frame: %d", posed_count);
		/* the same frame's pose found anew when the headset's moves */
		pose.head.k = 0.5f; network_vr_body_own_set(OWN, &pose, &ahead, 0.558f, 0.01f);
		CHECK(network_vr_body_own_legs(OWN, &neck) == NULL, "no legs before the body");
		CHECK(is(&render_interpolation_object_node_matrices(OWN)[0].position, 0.02f, 0, 0.5f), "the pose of this frame, not the last");
		place(&neck, 1, 2, 3);
		CHECK(network_vr_body_own_legs(OWN, &neck) != NULL && posed_by.neck_given && is(&posed_by.neck, 1, 2, 3) &&
			is(&posed_by.eyes, 0.02f, 0, 0.5f), "the legs under the neck given");
		CHECK(network_vr_body_own_legs(OTHER, &neck) == NULL, "nobody else's");
		CHECK(render_interpolation_object_node_matrices(FLAT) == nodes_of[FLAT] && render_interpolation_object_node_matrices(VEHICLE) == nodes_of[VEHICLE],
			"a flat player's and a vehicle's the game's");
		objects[OWN].object.parent_object_index = VEHICLE;
		CHECK(render_interpolation_object_node_matrices(OWN) == nodes_of[OWN], "in a seat the game's");
		objects[OWN].object.parent_object_index = NONE; SET_FLAG(objects[OWN].object.damage_flags, _object_dead_bit, TRUE);
		CHECK(render_interpolation_object_node_matrices(OWN) == nodes_of[OWN], "dead the game's");
		SET_FLAG(objects[OWN].object.damage_flags, _object_dead_bit, FALSE);
		network_vr_body_own_set(NONE, NULL, NULL, 0, 0);
		CHECK(!network_vr_bodies() && render_interpolation_object_node_matrices(OWN) == nodes_of[OWN], "the headset off: the game's");
	} else CASE("held") {
		struct network_vr_pose pose = sent;
		SET_FLAG(pose.flags, _network_vr_pose_left_handed_bit, TRUE);
		network_vr_body_own_set(OWN, &pose, &ahead, 0.62f, 0.01f);
		nodes = render_interpolation_object_node_matrices(OWN_WEAPON);
		CHECK(is(&nodes[0].position, 0.25f, 0.1f, 0.5f), "a left-handed player's weapon in the left hand: %f", nodes[0].position.y);
		CHECK(!network_vr_body_bare(OWN) && !network_vr_body_hides(OWN_WEAPON), "a weapon in the hand");
		CHECK(!origins, "from the hand that has it");
		/* (the one in the other hand: the hand came away from it in the game's pose, and it lies 0.05 ahead of its origin) */
		objects[OWN_WEAPON].object.parent_node_index = HAND_L; network_vr_body_own_set(OWN, &pose, &ahead, 0.62f, 0.01f);
		nodes = render_interpolation_object_node_matrices(OWN_WEAPON);
		CHECK(is(&nodes[0].position, 0.25f, -0.1f, 0.5f), "their other hand's weapon in the right: %f", nodes[0].position.y);
		SET_FLAG(pose.flags, _network_vr_pose_left_handed_bit, FALSE); network_vr_body_own_set(OWN, &pose, &ahead, 0.62f, 0.01f);
		nodes = render_interpolation_object_node_matrices(OWN_WEAPON);
		CHECK(is(&nodes[0].position, 0.25f, 0.1f, 0.5f), "a right-handed player's in the left: %f", nodes[0].position.y);
		SET_FLAG(pose.flags, _network_vr_pose_left_handed_bit, TRUE); objects[OWN_WEAPON].object.parent_node_index = HAND_R;
		SET_FLAG(pose.flags, _network_vr_pose_bare_bit, TRUE);
		CHECK(!network_vr_body_bare(OWN), "until this frame's pose says so");
		network_vr_body_own_set(OWN, &pose, &ahead, 0.62f, 0.01f);
		nodes = render_interpolation_object_node_matrices(OWN_WEAPON);
		CHECK(nodes[0].scale < 0.01f && nodes[3].scale < 0.01f && is(&nodes[3].position, 0.2f, 0.1f, 0.5f), "bare hands hold no weapon");
		CHECK(render_interpolation_object_node_matrices(OWN)[HAND_L].scale > 0.9f, "but are drawn");
		CHECK(network_vr_body_bare(OWN) && network_vr_body_hides(OWN_WEAPON), "bare, and its glow hidden");
		CHECK(!network_vr_body_bare(OTHER) && !network_vr_body_hides(OTHER_WEAPON) && !network_vr_body_bare(FLAT) && !network_vr_body_hides(VEHICLE) &&
			!network_vr_body_bare(NONE), "nobody else's");
		objects[OWN].object.parent_object_index = VEHICLE;
		CHECK(!network_vr_body_bare(OWN), "nor in a seat");
		objects[OWN].object.parent_object_index = NONE;
		objects[OWN].unit.current_weapon_index = 0;
		CHECK(!network_vr_body_hides(OWN_WEAPON), "another weapon of theirs");
		objects[OWN].unit.current_weapon_index = NONE; network_vr_body_own_set(OWN, &pose, &ahead, 0.62f, 0.01f);
		CHECK(render_interpolation_object_node_matrices(OWN_WEAPON)[0].scale > 0.9f, "nor hide what is not that weapon");
		sent_valid = poses_kept = TRUE; SET_FLAG(sent.flags, _network_vr_pose_bare_bit, TRUE);
		CHECK(render_interpolation_object_node_matrices(OTHER_WEAPON)[0].scale < 0.01f, "nor another player's bare hands");
		CHECK(network_vr_body_bare(OTHER) && network_vr_body_hides(OTHER_WEAPON), "theirs as the wire says");
	} else CASE("other") {
		int i;
		sent_valid = poses_kept = TRUE; stance_of = 0.4f;
		nodes = render_interpolation_object_node_matrices(OTHER);
		CHECK(is(&nodes[0].position, 10.02f, 0, 0.62f), "another's body from the pose sent");
		CHECK(!bare_others, "whose head keeps its helmet");
		CHECK(posed_by.legs_turn == 0.0f && fabsf(atan2f(posed_by.legs_forward.j, posed_by.legs_forward.i) + 0.4f) < 1e-3f,
			"its legs where the game's animation has them, its stance its own");
		CHECK(fabsf(posed_by.forward.i - 1.0f) < 1e-4f, "its body as the game has it face");
		/* the head turned a right angle to the left, then looking at the feet */
		set(&sent.head_forward, 0, 1, 0); frame++; render_interpolation_object_node_matrices(OTHER);
		CHECK(fabsf(atan2f(posed_by.forward.j, posed_by.forward.i) - (1.5708f - NETWORK_VR_BODY_NECK_TURN)) < 1e-3f, "turned after its head: %f",
			atan2f(posed_by.forward.j, posed_by.forward.i));
		set(&sent.head_forward, 0, 0, -1); set(&sent.head_up, 0, 1, 0); frame++; render_interpolation_object_node_matrices(OTHER);
		CHECK(fabsf(atan2f(posed_by.forward.j, posed_by.forward.i) - (1.5708f - NETWORK_VR_BODY_NECK_TURN)) < 1e-3f, "looking down, the head's top is ahead");
		/* a shorter player: their height learnt; a crouch is none */
		set(&sent.head, 0, 0, 0.55f);
		for (i = 0; i < 1500; i++) { tick++; frame++; render_interpolation_object_node_matrices(OTHER); }
		CHECK(fabsf(posed_by.size * 0.62f - 0.55f) < 0.002f, "their height learnt: %f", posed_by.size * 0.62f);
		set(&sent.head, 0, 0, 0.35f);
		for (i = 0; i < 1500; i++) { tick++; frame++; render_interpolation_object_node_matrices(OTHER); }
		CHECK(fabsf(posed_by.size * 0.62f - 0.55f) < 0.002f, "a crouch is no height: %f", posed_by.size * 0.62f);
		set(&sent.head, 0, 0, 0.62f);
		for (i = 0; i < 40; i++) { tick++; frame++; render_interpolation_object_node_matrices(OTHER); }
		CHECK(posed_by.size > 0.99f, "a taller head is one at once: %f", posed_by.size);
		sent_valid = FALSE; frame++;
		CHECK(render_interpolation_object_node_matrices(OTHER) == nodes_of[OTHER] && render_interpolation_object_node_matrices(OTHER_WEAPON) == nodes_of[OTHER_WEAPON],
			"no pose: the game's");
	} else CASE("forearm") {
		real_matrix4x3 forearm;
		CHECK(!network_vr_body_forearm(OTHER, 0, &forearm), "no pose, no forearm");
		sent_valid = poses_kept = TRUE;
		model_of.arms[0][1] = 0; place(&nodes_of[OTHER][HAND_L].position, 0, 0, 0);
		set(&nodes_of[OTHER][HAND_L].up, 0.6f, 0, 0.8f);
		nodes = render_interpolation_object_node_matrices(OTHER);
		CHECK(network_vr_body_forearm(OTHER, 0, &forearm) && forearm.position.x == nodes[HAND_L].position.x &&
			forearm.position.z == nodes[HAND_L].position.z, "at the wrist");
		CHECK(fabsf(dot_product3d(&forearm.forward, &forearm.up)) < 1e-5f && fabsf(dot_product3d(&forearm.up, &forearm.up) - 1.0f) < 1e-5f &&
			dot_product3d(&forearm.up, &nodes[HAND_L].up) > 0.1f && forearm.forward.k < 0.0f, "square, ahead from the elbow, up to the thumb: %f %f %f",
			forearm.up.i, forearm.up.j, forearm.up.k);
		CHECK(forearm.scale == posed_by.size, "as large as the body");
		SET_FLAG(sent.flags, _network_vr_pose_left_hand_bit, FALSE); CHECK(!network_vr_body_forearm(OTHER, 0, &forearm), "no hand, none");
		CHECK(!network_vr_body_forearm(FLAT, 0, &forearm) && !network_vr_body_forearm(NONE, 0, &forearm), "nor a flat player's");
	} else CASE("fingers") {
		sent_valid = poses_kept = fingers_shown = TRUE; sent.fingers[0].free = TRUE;
		nodes = render_interpolation_object_node_matrices(OTHER);
		CHECK(nodes[HAND_L].scale < 0.01f && nodes[HAND_R].scale > 0.9f, "the hand drawn with its fingers is not the body's too");
		/* (another view, from afar, in the same frame) */
		fingers_shown = FALSE;
		CHECK(network_vr_body_hand_hidden(OTHER, 0) && !network_vr_body_hand_hidden(OTHER, 1), "as the frame's body was posed, in every view");
		CHECK(!network_vr_body_hand_hidden(FLAT, 0) && !network_vr_body_hand_hidden(NONE, 0), "no flat player's");
		fingers_shown = FALSE; frame++; nodes = render_interpolation_object_node_matrices(OTHER);
		CHECK(nodes[HAND_L].scale > 0.9f && !network_vr_body_hand_hidden(OTHER, 0), "the body's from afar");
		{
			struct network_vr_pose pose = sent;
			fingers_shown = TRUE; network_vr_body_own_set(OWN, &pose, &ahead, 0.62f, 0.01f);
			CHECK(render_interpolation_object_node_matrices(OWN)[HAND_L].scale > 0.9f, "this machine's player's own stay");
		}
	} else CASE("turn") {
		struct network_vr_pose pose = sent;
		int i;
		stance_of = 0.5f; vector3d_from_angle(&objects[OWN].object.forward, 1.0f); vector3d_from_angle(&ahead, 1.2f);
		network_vr_body_own_set(OWN, &pose, &ahead, 0.62f, 0.01f); render_interpolation_object_node_matrices(OWN);
		CHECK(fabsf(posed_by.legs_turn - 0.7f) < 1e-3f, "the legs squared with the body: %f", posed_by.legs_turn);
		/* the unit turns in a tick: the legs as it is drawn, between the two */
		tick++; vector3d_from_angle(&objects[OWN].object.forward, 1.4f); fraction = 0.25f;
		network_vr_body_own_set(OWN, &pose, &ahead, 0.62f, 0.01f); render_interpolation_object_node_matrices(OWN);
		CHECK(fabsf(posed_by.legs_turn - (1.2f - 1.1f + 0.5f)) < 1e-3f, "between the ticks: %f", posed_by.legs_turn);
		/* a stride's sway is not the stance */
		fraction = 1.0f; stance_of = 0.9f;
		network_vr_body_own_set(OWN, &pose, &ahead, 0.62f, 0.01f); render_interpolation_object_node_matrices(OWN);
		CHECK(fabsf(posed_by.legs_turn - (1.2f - 1.4f + 0.51f)) < 1e-3f, "a sway of the hips: %f", posed_by.legs_turn);
		for (i = 0; i < 300; i++) { network_vr_body_own_set(OWN, &pose, &ahead, 0.62f, 0.01f); render_interpolation_object_node_matrices(OWN); }
		CHECK(fabsf(posed_by.legs_turn - (1.2f - 1.4f + 0.9f)) < 1e-2f, "a stance is: %f", posed_by.legs_turn);
	} else CASE("astride") {
		/* on a foe's vehicle: the hips, the feet and the knees where it has them, the rest of the legs its way, no step; another's who is on one too */
		struct network_vr_pose pose = sent;
		rides = TRUE; steps_of.less = 0.3f; stance_of = 0.5f;
		network_vr_body_own_set(OWN, &pose, &ahead, 0.62f, 0.01f); render_interpolation_object_node_matrices(OWN);
		CHECK(posed_by.astride && is(&posed_by.hips, 1, 2, 3) && is(&posed_by.feet[1], 4, 0, 5) && posed_by.knees[0].j == 6.0f, "on it");
		CHECK(posed_by.legs_forward.j == 1.0f && posed_by.legs_forward.k == 0.0f && fabsf(posed_by.legs_turn - 2.0708f) < 1e-3f,
			"its way, level: %f %f", posed_by.legs_forward.j, posed_by.legs_turn);
		CHECK(posed_by.step_less == 0.0f, "no step");
		sent_valid = poses_kept = TRUE; render_interpolation_object_node_matrices(OTHER);
		CHECK(posed_by.astride && is(&posed_by.hips, 1, 2, 3), "another who rides");
		rides_not = OTHER; frame++; render_interpolation_object_node_matrices(OTHER); CHECK(!posed_by.astride, "one who does not stands");
		rides_not = NONE;
		rides = FALSE; frame++; network_vr_body_own_set(OWN, &pose, &ahead, 0.62f, 0.01f); render_interpolation_object_node_matrices(OWN);
		CHECK(!posed_by.astride, "off it");
	} else CASE("steps") {
		/* walking to the left of the way he faces: the legs turned there, no stance taken off, the steps shorter */
		struct network_vr_pose pose = sent;
		real size = 0; real_vector3d way;
		stance_of = 0.5f; steps_of.turn = 0.7f; steps_of.moving = 1.0f; steps_of.less = 0.3f; set(&steps_of.way, 0, 1, 0);
		CHECK(!network_vr_body_way(OWN, &way, &size), "no headset, no way");
		vector3d_from_angle(&ahead, 0.2f); network_vr_body_own_set(OWN, &pose, &ahead, 0.558f, 0.01f);
		CHECK(network_vr_body_way(OWN, &way, &size) && size == 1.0f && fabsf(way.j - sinf(0.2f)) < 1e-4f, "the way his body faces, not the unit's: %f", way.j);
		render_interpolation_object_node_matrices(OWN);
		CHECK(fabsf(posed_by.legs_turn - 0.9f) < 1e-3f && fabsf(atan2f(posed_by.legs_forward.j, posed_by.legs_forward.i) - 0.9f) < 1e-3f, "%f", posed_by.legs_turn);
		CHECK(posed_by.step_less == 0.3f && posed_by.step_way.j == 1.0f, "shorter steps, along the way gone");
		CHECK(feet_of == 0 && feet_go && posed_by.foot_shift[1].i == 0.03f, "his foot held where it bears");
		steps_of.rides = TRUE; frame++; render_interpolation_object_node_matrices(OWN); CHECK(!feet_go, "not over a deck that goes");
		steps_of.rides = FALSE; steps_of.moving = 0.0f; frame++; render_interpolation_object_node_matrices(OWN); CHECK(!feet_go, "nor standing");
		steps_of.moving = 0.01f; frame++; render_interpolation_object_node_matrices(OWN); CHECK(!feet_go, "nor stopped, what is left of a walk dying away");
		steps_of.moving = 1.0f;
		CHECK(network_vr_body_way(OWN, &way, &size) && fabsf(size - 0.9f) < 1e-3f, "as large as he was drawn: %f", size);
		sent_valid = poses_kept = TRUE; render_interpolation_object_node_matrices(OTHER);
		CHECK(fabsf(posed_by.legs_turn - 0.7f) < 1e-3f && posed_by.step_less == 0.3f, "another's too");
		CHECK(network_vr_body_way(OTHER, &way, &size) && way.i == 1.0f && !network_vr_body_way(FLAT, &way, &size), "a pad's player has none");
	} else return 2;
	return 0;
}
