#include <math.h>
#include <string.h>
#include "harness.h"
/* What a headset's player's hand touches, and the way each weapon strikes
(port/linux/game/vr_melee.c, whole). The world is balls and a wall; a metre
is VR_UNITS_PER_METRE world units, the eyes are at the origin, looking along
x. The animations are a wrist's places. */
#define METRE 0.32808399f
enum { VR_TOUCH_NONE, VR_TOUCH_ANY, VR_TOUCH_FOE };
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef PIN
#define PIN(n, low, high) ((n) < (low) ? (low) : (n) > (high) ? (high) : (n))
#endif
#define csmemset memset
#define MAXIMUM_NODES_PER_ANIMATION 64
enum { _collision_result_none, _collision_result_structure, _collision_result_object };
enum { _object_type_biped, _object_type_vehicle, _object_type_weapon, _object_type_scenery, _object_type_machine };
enum { _object_dead_bit = 2, _machine_opened_by_melee_attack_bit = 3, _animation_base = 0 };
enum { _collision_test_objects_weapons_bit = 10, _collision_test_objects_all_types_flags = 0x7ff00,
	_collision_test_for_projectiles_flags = 0x1000E9 };
typedef struct { real scale; real_point3d position; } real_matrix4x3;
struct model { int unused; };
struct animation { short type, frame_count, node_count, private_key_frame_index; real_point3d wrist[8]; };
struct animation_graph { struct { long count; } nodes; };
struct collision_result { short type; real t; real_point3d point; long object_index; byte flags; };
struct object_datum { struct { short type, owner_team_index; unsigned short damage_flags; long parent_object_index; } object; };
struct machine_datum { struct { unsigned short flags; } machine; };
/* the world */
static struct ball { boolean here; real_point3d at; real radius; struct object_datum object; struct machine_datum machine; } balls[4];
static real wall;
static boolean glass;
static struct object_datum player;
#define PLAYER 100
static struct object_datum *object_get(long index){return index == PLAYER ? &player : &balls[index].object;}
static struct object_datum *object_try_and_get(long index){return index == PLAYER || balls[index].here ? object_get(index) : NULL;}
static struct machine_datum *machine_get(long index){return &balls[index].machine;}
static void object_get_origin(long index, real_point3d *origin){*origin = balls[index].at;}
static boolean game_team_is_enemy(short a, short b){return a != b;}
static boolean infection_melee_rider_target(long attacker, long target){(void)attacker;(void)target;return FALSE;}
/* (on ball 0, a foe's vehicle, or none; that opened: vr_board.c) */
static boolean boarded, opened;
static boolean vr_board_target(long unit_index, long index){return boarded && unit_index == PLAYER && index == 1;}
static boolean vr_board_meets(long unit_index, real_point3d const *from, real_vector3d const *ray, struct collision_result *collision)
{(void)from;(void)ray;return opened && unit_index == PLAYER && collision->object_index == 0;}
static real dot_product3d(real_vector3d const *a, real_vector3d const *b){return a->i * b->i + a->j * b->j + a->k * b->k;}
static void vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *vector)
{ vector->i = b->x - a->x; vector->j = b->y - a->y; vector->k = b->z - a->z; }
static void point_from_line3d(real_point3d const *p, real_vector3d const *v, real t, real_point3d *out)
{ out->x = p->x + v->i * t; out->y = p->y + v->j * t; out->z = p->z + v->k * t; }
static real normalize3d(real_vector3d *v)
{
	real length = (real)sqrt(dot_product3d(v, v));
	if (length < 0.0001f)
		return 0.0f;
	v->i /= length; v->j /= length; v->k /= length;
	return length;
}
static real distance3d(real_point3d const *a, real_point3d const *b)
{ real_vector3d v; vector_from_points3d(a, b, &v); return (real)sqrt(dot_product3d(&v, &v)); }
static void cross_product3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *out)
{
	real_vector3d r;
	r.i = a->j * b->k - a->k * b->j; r.j = a->k * b->i - a->i * b->k; r.k = a->i * b->j - a->j * b->i;
	*out = r;
}
static real_vector3d *perpendicular3d(real_vector3d const *v, real_vector3d *out)
{
	real_vector3d other = { 0.0f, 0.0f, 1.0f };
	if (fabsf(v->k) > 0.9f) { other.i = 1.0f; other.k = 0.0f; }
	cross_product3d(v, &other, out);
	return out;
}
static boolean collision_test_vector(unsigned long flags, real_point3d const *from, real_vector3d const *ray, long ignore,
	struct collision_result *collision)
{
	real best = 2.0f;
	short index;

	if (ignore != PLAYER)
		exit(3);
	memset(collision, 0, sizeof(*collision));
	collision->object_index = NONE;
	if (wall > 0.0f && from->x < wall && from->x + ray->i > wall)
	{
		best = (wall - from->x) / ray->i;
		collision->type = _collision_result_structure;
		collision->flags = glass ? 1 << 3 : 0;
	}
	for (index = 0; index < 4; index++)
	{
		real_vector3d to;
		real a = dot_product3d(ray, ray), b, c, d, t;

		/* (no type named: every type, as the game has it) */
		if (!balls[index].here || (balls[index].object.object.type == _object_type_weapon &&
			(flags & _collision_test_objects_all_types_flags) && !TEST_FLAG(flags, _collision_test_objects_weapons_bit)))
		{
			continue;
		}
		vector_from_points3d(from, &balls[index].at, &to);
		b = dot_product3d(ray, &to);
		c = dot_product3d(&to, &to) - balls[index].radius * balls[index].radius;
		d = b * b - a * c;
		if (d < 0.0f)
			continue;
		t = (b - (real)sqrt(d)) / a;
		if (t < 0.0f || t > 1.0f || t > best)
			continue;
		best = t;
		collision->type = _collision_result_object;
		collision->object_index = index;
	}
	collision->t = best;
	point_from_line3d(from, ray, best, &collision->point);
	return best <= 1.0f;
}
static boolean arms = TRUE;
static int posed;
static short vr_arms_weapon_hand(struct animation_graph *graph, struct model *hands, short count, short *parents)
{ (void)graph; (void)hands; (void)count; parents[0] = NONE; return arms ? 1 : NONE; }
static void vr_arms_animated(struct animation *animation, short frame, short const *parents, short count,
	real_matrix4x3 *matrices)
{ (void)parents; (void)count; posed++; matrices[1].position = animation->wrist[frame]; }
#include "under_test.inc"

static int close_enough(float a, float b){return fabsf(a - b) < 0.01f;}
static real_point3d at(real x, real y, real z){real_point3d p; p.x = x * METRE; p.y = y * METRE; p.z = z * METRE; return p;}
static void ball(short index, short type, short team, real x, real y, real z, real radius)
{
	memset(&balls[index], 0, sizeof(balls[index]));
	balls[index].here = TRUE;
	balls[index].at = at(x, y, z);
	balls[index].radius = radius * METRE;
	balls[index].object.object.type = type;
	balls[index].object.object.owner_team_index = team;
	balls[index].object.object.parent_object_index = NONE;
}
/* the body's head: at the eyes, but where a case moves it */
static real_point3d head;
static struct vr_melee_touch touched(struct vr_melee_hand const *hand)
{
	real_point3d eyes = { 0.0f, 0.0f, 0.0f };
	struct vr_melee_touch touch;

	vr_melee_touch(PLAYER, &eyes, &head, hand, METRE, &touch);
	return touch;
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	struct vr_melee_hand fist, rifle;
	struct vr_melee_touch touch;
	real_point3d point;

	player.object.owner_team_index = 1;
	memset(&fist, 0, sizeof(fist));
	fist.grip = at(0.5f, -0.2f, -0.2f);
	/* a rifle across the chest: its muzzle to the left, its butt to the right */
	rifle = fist;
	rifle.grip = at(0.45f, -0.2f, -0.2f);
	rifle.armed = TRUE;
	rifle.muzzle = at(0.45f, 0.5f, -0.2f);
	rifle.barrel.i = 0.0f; rifle.barrel.j = 1.0f; rifle.barrel.k = 0.0f;
	CASE("fist") {
		ball(0, _object_type_biped, 2, 0.9f, -0.35f, -0.35f, 0.25f);
		touch = touched(&fist);
		CHECK(touch.kind == VR_TOUCH_FOE && touch.object_index == 0 && touch.along == 0.0f, "a foe at the fist (%d)", touch.kind);
		balls[0].at = at(1.4f, -0.55f, -0.55f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "one out of its reach");
		balls[0].at = at(0.7f, 0.9f, 0.0f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "one beside, not where the fist is");
		/* the hand nearly at the eyes sees nothing */
		fist.grip = at(0.02f, 0.0f, 0.0f);
		balls[0].at = at(0.4f, 0.0f, 0.0f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "a hand at the face");
	}
	else CASE("thrust") {
		/* a foe a metre past the fist, a little to the side: a fist that goes out reaches them, one that rests, or goes up, does not */
		ball(0, _object_type_biped, 2, 1.75f, -0.45f, -0.2f, 0.3f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "by the touch alone, too far");
		fist.thrust.i = 3.0f;
		touch = touched(&fist);
		CHECK(touch.kind == VR_TOUCH_FOE && touch.object_index == 0, "on its way (%d)", touch.kind);
		fist.thrust.i = 1.0f;
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "a slow hand is no punch");
		fist.thrust.i = 0.0f; fist.thrust.k = 3.0f;
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "nor up, for one ahead");
		fist.thrust.k = 0.0f; fist.thrust.i = 3.0f;
		balls[0].object.object.owner_team_index = 1;
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "no friend");
		balls[0].object.object.owner_team_index = 2;
		balls[0].at = at(2.3f, -0.45f, -0.2f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "nor one a metre and a half past it");
		balls[0].at = at(1.75f, -0.45f, -0.2f);
		fist.armed = TRUE; fist.muzzle = fist.grip; fist.muzzle.x += 0.24f * METRE; fist.barrel.i = 1.0f;
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "a weapon reaches as far as it is long");
	}
	else CASE("weapon") {
		/* the muzzle's end touches, wherever it points */
		ball(0, _object_type_biped, 2, 0.75f, 0.75f, -0.3f, 0.2f);
		touch = touched(&rifle);
		CHECK(touch.kind == VR_TOUCH_FOE && touch.along > 0.5f, "by the muzzle (%d, %.2f)", touch.kind, touch.along);
		balls[0].at = at(0.7f, -0.75f, -0.3f);
		touch = touched(&rifle);
		CHECK(touch.kind == VR_TOUCH_FOE && touch.along < -0.1f, "by the butt (%d, %.2f)", touch.kind, touch.along);
		/* where it aims, out of its touch, nothing */
		balls[0].at = at(0.45f, 1.9f, -0.2f);
		CHECK(touched(&rifle).kind == VR_TOUCH_NONE, "a foe it aims at, untouched");
		/* a pistol has no butt */
		rifle.muzzle = at(0.45f, 0.0f, -0.2f);
		balls[0].at = at(0.7f, -0.75f, -0.3f);
		CHECK(touched(&rifle).kind == VR_TOUCH_NONE, "a short weapon has no butt");
	}
	else CASE("boarded") {
		/* a foe at a vehicle's controls: the vehicle is touched, but by who rides it, the foe */
		ball(0, _object_type_vehicle, 2, 3.0f, 0.0f, 0.0f, 0.2f);
		ball(1, _object_type_biped, 2, 0.9f, -0.35f, -0.35f, 0.25f);
		balls[1].object.object.parent_object_index = 0;
		CHECK(touched(&fist).object_index == 0, "from the ground, his vehicle");
		boarded = TRUE;
		touch = touched(&fist);
		CHECK(touch.kind == VR_TOUCH_FOE && touch.object_index == 1, "on it, the foe himself (%d, %ld)", touch.kind, touch.object_index);
		/* its hull, before him: it takes the blow till it is open, and then none */
		balls[1].here = FALSE; balls[0].at = at(0.9f, -0.35f, -0.35f); balls[0].radius = 0.25f * METRE;
		CHECK(touched(&fist).object_index == 0, "its shut hull");
		opened = TRUE;
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "the opened one takes no blow");
	}
	else CASE("reach") {
		/* 2.6 metres of arm (a tracking gone wrong, a giant): no farther than the game's melee */
		fist.grip = at(2.6f, 0.0f, 0.0f);
		ball(0, _object_type_biped, 2, 2.6f, 0.0f, 0.0f, 0.2f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "beyond the game's reach");
		balls[0].at = at(2.3f, 0.0f, 0.0f);
		CHECK(touched(&fist).kind == VR_TOUCH_FOE, "within it");
	}
	else CASE("short") {
		struct vr_melee_hand pistol = fist;

		/* a pistol held out: a foe 40 cm past its muzzle is struck, one 60 past it not; a friend, a body
		or a vehicle by touch alone; a rifle, longer, no further than it did */
		pistol.armed = TRUE;
		pistol.grip = at(0.5f, 0.0f, 0.0f);
		pistol.muzzle = at(0.74f, 0.0f, 0.0f);
		pistol.barrel.i = 1.0f;
		ball(0, _object_type_biped, 2, 1.34f, 0.0f, 0.0f, 0.2f);
		CHECK(touched(&pistol).kind == VR_TOUCH_FOE, "a foe 40 cm off a pistol");
		balls[0].at = at(1.54f, 0.0f, 0.0f);
		CHECK(touched(&pistol).kind == VR_TOUCH_NONE, "60 cm off");
		balls[0].at = at(1.34f, 0.0f, 0.0f);
		balls[0].object.object.owner_team_index = 1;
		CHECK(touched(&pistol).kind == VR_TOUCH_NONE, "a friend 40 cm off");
		balls[0].at = at(1.2f, 0.0f, 0.0f);
		CHECK(touched(&pistol).kind == VR_TOUCH_ANY, "a friend touched");
		balls[0].object.object.owner_team_index = 2;
		pistol.muzzle = at(1.08f, 0.0f, 0.0f);
		balls[0].at = at(1.68f, 0.0f, 0.0f);
		CHECK(touched(&pistol).kind == VR_TOUCH_NONE, "40 cm off a rifle");
	}
	else CASE("asleep") {
		struct vr_melee_hand pistol = fist;

		/* a foe curled up at the feet, the pistol brought down on it: 1.2 m off the eyes, 50 degrees down */
		pistol.armed = TRUE;
		pistol.grip = at(0.42f, 0.0f, -0.48f);
		pistol.muzzle = at(0.58f, 0.0f, -0.66f);
		pistol.barrel.i = 0.66f; pistol.barrel.k = -0.75f;
		ball(0, _object_type_biped, 2, 1.05f, 0.0f, -1.25f, 0.2f);
		CHECK(touched(&pistol).kind == VR_TOUCH_FOE, "asleep at the feet");
		balls[0].object.object.damage_flags = 1 << _object_dead_bit;
		CHECK(touched(&pistol).kind == VR_TOUCH_NONE, "a body there");
		balls[0].object.object.damage_flags = 0;
		balls[0].at = at(1.63f, 0.0f, 0.0f);
		pistol.grip = at(0.64f, 0.0f, 0.0f);
		pistol.muzzle = at(0.88f, 0.0f, 0.0f);
		CHECK(touched(&pistol).kind == VR_TOUCH_NONE, "as far off, on their feet");
	}
	else CASE("wall") {
		ball(0, _object_type_biped, 2, 0.8f, -0.3f, -0.3f, 0.2f);
		wall = 0.3f * METRE;
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "a foe behind a wall, the hand through it");
		glass = TRUE;
		touch = touched(&fist);
		CHECK(touch.kind == VR_TOUCH_ANY && touch.object_index == NONE, "glass that breaks");
		vr_melee_place(&touch, &point);
		CHECK(fabsf(point.x - wall) < 0.001f, "its place in the world (%.3f)", point.x);
	}
	else CASE("blow") {
		/* the game's blow leaves the body's head, not the eyes: what it does not land on is not touched */
		ball(0, _object_type_biped, 2, 0.8f, -0.3f, -0.3f, 0.2f);
		head = at(-0.3f, 0.2f, 0.0f);
		CHECK(touched(&fist).kind == VR_TOUCH_FOE, "the head a little behind the eyes");
		head = at(-2.2f, 0.0f, 0.0f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "too far behind for the blow");
		/* another, between the head and the foe, out of the eyes' lines */
		head = at(0.8f, 1.2f, -0.3f);
		CHECK(touched(&fist).kind == VR_TOUCH_FOE, "the head beside the foe");
		ball(1, _object_type_biped, 1, 0.8f, 0.6f, -0.3f, 0.25f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "a friend between the head and the foe");
		balls[1].here = FALSE;
		/* glass that the hand breaks, the head already past it */
		balls[0].here = FALSE;
		wall = 0.3f * METRE;
		glass = TRUE;
		head = at(0.0f, 0.0f, 0.0f);
		CHECK(touched(&fist).kind == VR_TOUCH_ANY, "glass before the head");
		head = at(0.31f, -0.1f, -0.1f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "the head past it already");
		head = at(0.25f, -0.12f, -0.12f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "too near the head for a way");
	}
	else CASE("what") {
		ball(0, _object_type_biped, 1, 0.8f, -0.3f, -0.3f, 0.2f);
		CHECK(touched(&fist).kind == VR_TOUCH_ANY, "a friend is no foe");
		balls[0].object.object.owner_team_index = 2;
		balls[0].object.object.damage_flags = 1 << _object_dead_bit;
		CHECK(touched(&fist).kind == VR_TOUCH_ANY, "nor is a body");
		ball(0, _object_type_vehicle, 2, 0.8f, -0.3f, -0.3f, 0.2f);
		CHECK(touched(&fist).kind == VR_TOUCH_ANY, "a vehicle");
		ball(0, _object_type_scenery, 2, 0.8f, -0.3f, -0.3f, 0.2f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "a tree is not struck");
		ball(0, _object_type_weapon, 2, 0.8f, -0.3f, -0.3f, 0.2f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "nor a weapon that lies there");
		/* a foe's weapon held before the body: the hand goes to the body, the place touched its own */
		ball(1, _object_type_biped, 2, 0.95f, -0.35f, -0.35f, 0.2f);
		balls[0].at = at(0.6f, -0.24f, -0.24f);
		balls[0].object.object.parent_object_index = 1;
		touch = touched(&fist);
		CHECK(touch.kind == VR_TOUCH_FOE && touch.object_index == 1 && touch.point.x > 0.7f * METRE,
			"past the weapon in a foe's hands, the foe (%ld, %.2f)", touch.object_index, touch.point.x / METRE);
		/* who rides: the vehicle */
		ball(0, _object_type_biped, 2, 0.8f, -0.3f, -0.3f, 0.2f);
		ball(1, _object_type_vehicle, 2, 9.0f, 0.0f, 0.0f, 0.2f);
		balls[0].object.object.parent_object_index = 1;
		touch = touched(&fist);
		CHECK(touch.kind == VR_TOUCH_ANY && touch.object_index == 1, "a rider is the vehicle (%ld)", touch.object_index);
		ball(0, _object_type_machine, 2, 0.8f, -0.3f, -0.3f, 0.2f);
		CHECK(touched(&fist).kind == VR_TOUCH_NONE, "a door no blow opens");
		balls[0].machine.machine.flags = 1 << _machine_opened_by_melee_attack_bit;
		CHECK(touched(&fist).kind == VR_TOUCH_ANY, "one that a blow opens");
	}
	else CASE("foe-first") {
		/* a friend at the grip, a foe at the muzzle */
		ball(0, _object_type_biped, 1, 0.7f, -0.3f, -0.3f, 0.15f);
		ball(1, _object_type_biped, 2, 0.75f, 0.75f, -0.3f, 0.2f);
		touch = touched(&rifle);
		CHECK(touch.kind == VR_TOUCH_FOE && touch.object_index == 1, "the foe (%ld)", touch.object_index);
	}
	else CASE("moved") {
		ball(0, _object_type_biped, 2, 0.8f, -0.3f, -0.3f, 0.2f);
		touch = touched(&fist);
		vr_melee_place(&touch, &point);
		CHECK(fabsf(point.y - touch.point.y) < 0.001f && point.x > 0.5f * METRE, "the place touched");
		balls[0].at.y += 0.5f;
		{
			real_point3d later;

			vr_melee_place(&touch, &later);
			CHECK(fabsf(later.y - point.y - 0.5f) < 0.001f, "goes with it (%.3f)", later.y - point.y);
			balls[0].here = FALSE;
			vr_melee_place(&touch, &later);
			CHECK(fabsf(later.y - point.y) < 0.001f, "gone: where it was touched (%.3f)", later.y - point.y);
		}
	}
	else CASE("way") {
		struct animation_graph graph = { { 2 } }, bare = { { 2 } };
		struct animation slap = { _animation_base, 8, 2, 5, { { 0.0f } } };
		float way[3];

		/* over the last three frames it comes down from the right (y -) and
		above to the left; before them it winds up the other way */
		slap.wrist[0].z = -1.0f;
		slap.wrist[2].x = 0.1f; slap.wrist[2].y = -0.3f; slap.wrist[2].z = 0.4f;
		slap.wrist[5].x = 0.1f; slap.wrist[5].y = 0.0f; slap.wrist[5].z = 0.0f;
		vr_melee_way(0, &graph, NULL, &slap, FALSE, way);
		CHECK(close_enough(way[0], -0.6f) && close_enough(way[1], -0.8f) && close_enough(way[2], 0.0f),
			"down and to the left (%.2f %.2f %.2f)", way[0], way[1], way[2]);
		vr_melee_way(0, &graph, NULL, &slap, TRUE, way);
		CHECK(close_enough(way[0], 0.6f) && close_enough(way[1], -0.8f), "a left hand's, mirrored (%.2f)", way[0]);
		CHECK(posed == 2, "the animation looked in once (%d)", posed);
		/* a jab, and what has none: ahead */
		slap.wrist[5].x = 0.7f; slap.wrist[5].y = -0.3f; slap.wrist[5].z = 0.4f;
		vr_melee_reset();
		vr_melee_way(0, &graph, NULL, &slap, FALSE, way);
		CHECK(close_enough(way[2], -1.0f) && close_enough(way[0], 0.0f), "a jab (%.2f)", way[2]);
		vr_melee_way(1, NULL, NULL, NULL, FALSE, way);
		CHECK(close_enough(way[2], -1.0f), "a fist");
		slap.private_key_frame_index = 0;
		vr_melee_way(1, &bare, NULL, &slap, FALSE, way);
		CHECK(close_enough(way[2], -1.0f), "no blow in it");
		arms = FALSE;
		slap.private_key_frame_index = 5;
		slap.wrist[5].x = -0.7f;
		vr_melee_reset();
		vr_melee_way(1, &bare, NULL, &slap, FALSE, way);
		CHECK(close_enough(way[2], -1.0f), "no arm in it");
	}
	else return 2;
	return 0;
}
