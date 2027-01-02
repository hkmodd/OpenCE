/* the energy sword's side of the game (port/linux/game/vr_sword.c): what ends its cuts, its lunge and its hum, and which
blows it turns. A world of one player (unit 1, sword 10), one foe (unit 2, sword 20) and a vehicle (3). */
#include "harness.h"
#include <math.h>
#include <string.h>

typedef union { struct { real x, y, z; }; real n[3]; } sword_point;
typedef union { struct { real i, j, k; }; real n[3]; } sword_vector;
#define real_point3d sword_point
#define real_vector3d sword_vector
typedef struct { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
typedef struct { real x, y; } real_point2d;

#include "lunge.inc"
#include "blade.inc"
#include "view.inc"

enum { VR_HAND_LEFT, VR_HAND_RIGHT, VR_HAND_COUNT };
#define VR_SWORD_CUTS 16
#define VR_SWORD_METRE (1.0f / 3.048f)
#define VR_SWORD_BAR 0.016f
#define VR_SWORD_FAST 8.0f
#define VR_SWORD_ROOM 0.12f
#define VR_SWORD_THERE 0.7f
#define VR_FLUNG_BLADE 0.03f
#define VR_SWORD_RIPE 2
#define csmemset memset
#define TICKS_PER_SECOND 30
#define VR_SWORD_GLANCES 2.5f
#define REAL_MAX 1e30f
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define NUMBEROF(a) (sizeof(a) / sizeof(*(a)))
enum { _object_type_biped, _object_type_vehicle };
enum { _object_dead_bit };
enum { _biped_airborne_bit };
enum { _biped_physics_in_dead_bit, _biped_physics_in_airborne_bit };
#define VR_SWORD_SOFTLY 0.9f
#define VR_SWORD_LIGHTS "startcharge"
#define VR_SWORD_GOES_OUT "deplete"
#define VR_SWORD_SHIVER 0.006f
#define VR_SWORD_SHIVERS 31.0f
#define PIN(x, low, high) ((x) < (low) ? (low) : (x) > (high) ? (high) : (x))
static real global_gravity = 0.0036f;
#define vr_hook_unhurt(biped) ((void)(biped), 0.1f)

struct object_datum
{
	long definition_index;
	struct
	{
		int type;
		long parent_object_index;
		unsigned long damage_flags;
		real_point3d position, bounding_sphere_center;
		real bounding_sphere_radius;
		short owner_team_index;
		struct { long size; } node_matrices;
	} object;
	struct { short current_weapon_index; long weapon_object_indices[4]; } unit;
	struct { unsigned long flags; } biped;
};
#define unit_datum object_datum
struct object_definition { struct { real acceleration_scale; } object; struct { real collision_radius; } biped; };
struct damage_effect_definition { real cutoff_radius; };
struct collision_result { short material_type; real_point3d point; };
struct biped_physics
{
	long biped_index;
	unsigned long in_flags;
	real_point3d position;
	real_vector3d forward, velocity, movement_desired;
	real width, movement_penalty, acceleration_maximum, airborne_acceleration_maximum;
};

#include "state.inc"

static struct object_datum objects[32];
static boolean there[32], paused, hum_off, flying;
static long now;
static int swept, dealt, across = 1;
static real_matrix4x3 node[2];
static struct object_definition definition = { { 1.0f }, { 0.1f } };
static struct damage_effect_definition effect = { 0.3f };

static struct object_datum *object_try_and_get(long index) { return index != NONE && there[index] ? &objects[index] : NULL; }
static struct object_datum *object_get(long index)
{
	CHECK(index != NONE && there[index], "object %ld asked for, and gone", index);
	return &objects[index];
}
#define unit_try_and_get object_try_and_get
#define biped_get object_get
#define object_definition_get(index) ((void)(index), &definition)
#define biped_definition_get(index) ((void)(index), &definition)
#define damage_effect_definition_get(index) ((void)(index), &effect)
static long object_get_ultimate_parent(long index)
{
	while (object_get(index)->object.parent_object_index != NONE)
		index = object_get(index)->object.parent_object_index;
	return index;
}
#define object_header_block_get(index, block) ((void)(index), node)
#define platform_log(...) ((void)0)
#define vr_haptic(hand, strength, seconds) ((void)(hand))
#define config_boolean(name) TRUE
#define network_game_distributed_client() FALSE
#define game_team_is_enemy(a, b) ((a) != (b))
#define energy_sword_stays(index) ((index) >= 10)
#define energy_sword_blade(index) (vr_swords.hands[VR_HAND_RIGHT].dark ? 0.0f : 1.0f)
static int lit, went_out;
static void vr_sword_sound(char const *name, real_point3d const *at, real loud)
{
	lit += strstr(name, "startcharge") != NULL;
	went_out += strstr(name, "deplete") != NULL;
	(void)at, (void)loud;
}
static void vr_sword_sparks(real_point3d const *at, real_vector3d const *way, real much) { (void)at, (void)way, (void)much; }
static void vr_sword_heard(boolean off) { hum_off = off; }
static boolean game_time_get_paused(void) { return paused; }
static long game_time_get(void) { return now; }
static int vr_hook_flying(void) { return flying; }
static int vr_board_riding(void) { return 0; }
static void biped_accelerate(long index, real_vector3d const *by) { (void)index, (void)by; }
static real deep;
static int asks;
#define network_vr_blow_asks() asks
static void vr_sword_deals(long unit_index, struct vr_sword_cut const *cut) { (void)unit_index; dealt++; deep = cut->share; }
static void vr_sword_lunge_arrives(struct object_datum const *target) { (void)target; }
static real vr_sword_floor(struct biped_physics const *physics, real_vector3d const *way, real most)
{
	(void)way;
	return TEST_FLAG(objects[physics->biped_index].biped.flags, _biped_airborne_bit) ? 0.0f : most;
}
static void vr_sword_lunge_frame(struct vr_sword_view const *view, struct vr_sword *sword, int hand)
{
	if (vr_lunge_asked(&sword->asks, view->hands[hand].place, view->hands[hand].trigger, 1.0f, 5.0f, view->seconds))
	{
		vr_lunge_given(&sword->asks);
		vr_lunge_begin(&vr_swords.lunge.going, 0.0f);
		vr_swords.lunge.hand = hand;
		vr_swords.lunge.weapon_index = sword->weapon_index;
		vr_swords.lunge.unit_index = 1;
		vr_swords.lunge.target_index = 2;
	}
}
static void vr_sword_sweeps(struct vr_sword_view const *view, struct vr_sword *sword, int hand, real_matrix4x3 const *handle)
{
	(void)view, (void)hand;
	swept++;
	if (vr_swords.cut_count < VR_SWORD_CUTS)
	{
		vr_swords.cuts[vr_swords.cut_count].share = 1.0f;
		vr_swords.cuts[vr_swords.cut_count].time = now;
		vr_swords.cuts[vr_swords.cut_count++].object_index = 2;
	}
	sword->was = *handle;
	sword->was_valid = TRUE;
}
void vr_blade_reset(struct vr_blade *blade) { memset(blade, 0, sizeof(*blade)); }
void vr_blade_move(struct vr_blade *blade, float const place[3], float const way[3], float seconds)
{
	(void)blade, (void)place, (void)way, (void)seconds;
}
int vr_blade_across(float const from[3], float const to[3], float const hand[3], float const point[3], float at[3])
{
	(void)from, (void)to, (void)hand, (void)point;
	memset(at, 0, 3 * sizeof(*at));
	return across;
}
static real dot_product3d(real_vector3d const *a, real_vector3d const *b) { return a->i * b->i + a->j * b->j + a->k * b->k; }
static void cross_product3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *o)
{
	o->i = a->j * b->k - a->k * b->j, o->j = a->k * b->i - a->i * b->k, o->k = a->i * b->j - a->j * b->i;
}
static void vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *o)
{
	o->i = b->x - a->x, o->j = b->y - a->y, o->k = b->z - a->z;
}
static real normalize3d(real_vector3d *v)
{
	real is = sqrtf(dot_product3d(v, v));

	if (is > 0.0f)
		v->i /= is, v->j /= is, v->k /= is;
	return is;
}
static real distance3d(real_point3d const *a, real_point3d const *b)
{
	real_vector3d apart;

	vector_from_points3d(a, b, &apart);
	return normalize3d(&apart);
}
static real distance2d(real_point2d const *a, real_point2d const *b) { return sqrtf((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y)); }
static void scale_vector3d(real_vector3d const *v, real by, real_vector3d *o) { o->i = v->i * by, o->j = v->j * by, o->k = v->k * by; }
static void point_from_line3d(real_point3d const *p, real_vector3d const *d, real t, real_point3d *o)
{
	o->x = p->x + d->i * t, o->y = p->y + d->j * t, o->z = p->z + d->k * t;
}
static void matrix4x3_inverse(real_matrix4x3 const *a, real_matrix4x3 *o) { *o = *a; }
static void matrix4x3_multiply(real_matrix4x3 const *a, real_matrix4x3 const *b, real_matrix4x3 *o) { (void)b; *o = *a; }
static real const vr_sword_edges[2][3][3] = { { { 0.1f, 0, 0 }, { 0.8f, 0, 0 } } };

#include "under_test.inc"

static struct vr_sword_view view;
static struct biped_physics physics;

static void world(void)
{
	int index;

	for (index = 0; index < 32; index++)
	{
		there[index] = index == 1 || index == 2 || index == 3 || index == 10 || index == 20;
		objects[index].object.parent_object_index = NONE;
		objects[index].object.type = _object_type_biped;
		objects[index].object.bounding_sphere_radius = 0.3f;
		objects[index].object.owner_team_index = (short)index;
		objects[index].object.node_matrices.size = 2 * sizeof(real_matrix4x3);
		objects[index].unit.current_weapon_index = NONE;
	}
	objects[3].object.type = _object_type_vehicle;
	objects[10].object.parent_object_index = 1;
	objects[20].object.parent_object_index = 2;
	objects[2].unit.current_weapon_index = 0;
	objects[2].unit.weapon_object_indices[0] = 20;
	objects[2].object.position.x = objects[2].object.bounding_sphere_center.x = 1.2f;
	view.unit_index = 1;
	view.seconds = 1.0f / 90.0f;
	view.hands[VR_HAND_LEFT].weapon_index = NONE;
	view.hands[VR_HAND_RIGHT].weapon_index = 10;
	view.hands[VR_HAND_RIGHT].valid = TRUE;
	view.hands[VR_HAND_RIGHT].along.i = view.hands[VR_HAND_RIGHT].up.k = 1.0f;
	physics.biped_index = 1;
	physics.width = 0.1f;
	physics.forward.i = 1.0f;
	physics.velocity.i = 0.1f;
	vr_swords.hands[0].weapon_index = vr_swords.hands[1].weapon_index = NONE;
	now = 100;
	vr_sword_frame(&view);
	CHECK(vr_swords.hands[VR_HAND_RIGHT].weapon_index == 10 && swept == 1 && !hum_off, "it cuts and hums in the hand");
	vr_sword_tick(1);
	CHECK(dealt == 1, "and the tick deals it");
}

/* the trigger and a stroke: a lunge at the foe */
static void lunge(void)
{
	view.hands[VR_HAND_RIGHT].trigger = 1.0f;
	vr_swords.hands[VR_HAND_RIGHT].asks.spent = 0;
	vr_sword_frame(&view);
	view.hands[VR_HAND_RIGHT].trigger = 0.0f;
	vr_sword_biped_prepare(&physics);
	CHECK(vr_swords.lunge.going.on && physics.movement_desired.i > 0.0f && physics.acceleration_maximum == REAL_MAX, "a lunge");
	physics.movement_desired.i = physics.acceleration_maximum = physics.airborne_acceleration_maximum = 0.0f;
}

int main(int argc, char **argv)
{
	char const *case_name = argc > 1 ? argv[1] : "";
	int frame;

	world();
	CASE("pause")
	{
		paused = TRUE;
		view.hands[VR_HAND_RIGHT].trigger = 1.0f;
		for (frame = 0; frame < 90; frame++)
		{
			vr_swords.hands[VR_HAND_RIGHT].asks.spent = 0;
			vr_sword_frame(&view);
		}
		CHECK(swept == 1 && !vr_swords.cut_count && !vr_swords.lunge.going.on, "the arm of a paused game cuts nobody");
		CHECK(hum_off && vr_swords.hands[VR_HAND_RIGHT].node_count == 2, "silent, and still in the hand");
		CHECK(!vr_swords.hands[VR_HAND_RIGHT].was_valid, "what it went over in the pause is no stroke after it");
		CHECK(vr_swords.hands[VR_HAND_RIGHT].asks.spent, "nor what the hand asked");
		paused = FALSE;
		view.hands[VR_HAND_RIGHT].trigger = 0.0f;
		vr_sword_frame(&view);
		CHECK(swept == 2 && vr_swords.hands[VR_HAND_RIGHT].was_valid && !hum_off, "it cuts again");
	}
	CASE("kept")
	{
		/* the hand not seen: neither while it is kept nor over the leap back a stroke */
		view.hands[VR_HAND_RIGHT].kept = TRUE;
		vr_sword_frame(&view);
		CHECK(swept == 1 && !vr_swords.hands[VR_HAND_RIGHT].was_valid, "a hand out of sight cuts nobody");
		CHECK(vr_swords.hands[VR_HAND_RIGHT].node_count == 2 && !hum_off, "the sword is in it, and hums");
		view.hands[VR_HAND_RIGHT].kept = FALSE;
		vr_sword_frame(&view);
		CHECK(swept == 2, "seen again it cuts");
	}
	CASE("reverted")
	{
		lunge();
		vr_sword_frame(&view);
		CHECK(vr_swords.cut_count == 2, "cuts wait for the tick");
		now = 40;
		vr_sword_tick(1);
		CHECK(dealt == 1 && !vr_swords.lunge.going.on, "back at a saved game neither they nor the lunge go on");
		vr_sword_frame(&view);
		now = 41;
		vr_sword_tick(1);
		CHECK(dealt == 2, "those after it do");
	}
	CASE("one-wound")
	{
		/* a stroke that gains as it goes in: its parts wait for each other */
		static struct collision_result met;
		static real_vector3d way = { { 1.0f, 0.0f, 0.0f } };

		dealt = 0;
		vr_sword_cuts_body(VR_HAND_RIGHT, 2, &met, 0.17f, &way);
		vr_sword_tick(1);
		vr_sword_cuts_body(VR_HAND_RIGHT, 2, &met, 0.24f, &way);
		vr_sword_tick(1);
		vr_sword_tick(1);
		CHECK(!dealt, "a light touch of a stroke that goes on is no wound yet");
		vr_sword_cuts_body(VR_HAND_RIGHT, 2, &met, 0.59f, &way);
		vr_sword_tick(1);
		CHECK(dealt == 1 && deep == 1.0f, "a whole blow, at once and once (%d, %.6f)", dealt, deep);
		vr_sword_tick(1);
		CHECK(dealt == 1, "and nothing is left of it");
		/* a light one that ends: dealt too, as light as it was */
		vr_sword_cuts_body(VR_HAND_RIGHT, 2, &met, 0.3f, &way);
		for (frame = 0; frame < 6; frame++)
			vr_sword_tick(1);
		CHECK(dealt == 2 && deep == 0.3f, "a scratch is a scratch (%d, %.2f)", dealt, deep);
		/* each hand's and each foe's is its own */
		vr_sword_cuts_body(VR_HAND_RIGHT, 2, &met, 0.3f, &way);
		vr_sword_cuts_body(VR_HAND_LEFT, 2, &met, 0.3f, &way);
		vr_sword_cuts_body(VR_HAND_RIGHT, 1, &met, 0.3f, &way);
		CHECK(vr_swords.cut_count == 3, "two hands and two foes: three wounds");
		vr_sword_checkpoint();
		CHECK(!vr_swords.cut_count, "back at a saved game none waits");
		/* its player got in a seat, or died, before it was dealt: no tick of
		theirs for a while, and then no wound out of the past */
		vr_sword_cuts_body(VR_HAND_RIGHT, 2, &met, 0.3f, &way);
		now += 900;
		for (frame = 0; frame < 6; frame++, now++)
			vr_sword_tick(1);
		CHECK(dealt == 2 && !vr_swords.cut_count, "a minute later it is none (%d)", dealt);
		/* a guest opens the hand: the host is told while they have the sword */
		vr_sword_cuts_body(VR_HAND_RIGHT, 2, &met, 0.3f, &way);
		vr_sword_lets_go(1);
		CHECK(dealt == 2 && vr_swords.cut_count == 1, "at home it waits as ever");
		asks = 1;
		vr_sword_lets_go(1);
		CHECK(dealt == 3 && !vr_swords.cut_count, "told at once (%d)", dealt);
	}
	CASE("unseen")
	{
		lunge();
		vr_sword_unseen();
		CHECK(hum_off && !vr_swords.cut_count && !vr_swords.lunge.going.on, "a film on its screen: silent and still");
		CHECK(!vr_sword_turns(2, 1, 0, &objects[1].object.bounding_sphere_center), "and it turns no blow");
	}
	CASE("seat")
	{
		lunge();
		view.unit_index = NONE;
		vr_sword_frame(&view);
		view.unit_index = 1;
		vr_sword_frame(&view);
		vr_sword_biped_prepare(&physics);
		CHECK(physics.movement_desired.i == 0.0f && physics.acceleration_maximum == 0.0f, "out of the seat it does not go on");
	}
	CASE("carried")
	{
		lunge();
		/* (its place is now by the vehicle's node) */
		objects[2].object.parent_object_index = 3;
		objects[2].object.position.x = 0.0f;
		objects[2].object.position.y = -40.0f;
		vr_sword_biped_prepare(&physics);
		CHECK(!vr_swords.lunge.going.on && physics.movement_desired.j == 0.0f && physics.movement_desired.i == 0.0f,
			"a foe in a seat is gone after no more");
	}
	CASE("dark")
	{
		struct vr_sword *sword = &vr_swords.hands[VR_HAND_RIGHT];
		real level;

		/* a tap puts it out: heard, and it cuts nobody; a press lights it */
		CHECK(lit == 1 && !went_out, "lit as it is taken");
		for (frame = 0; frame < 30; frame++)
			vr_sword_frame(&view);
		for (frame = 0; frame < 40; frame++)
		{
			view.hands[VR_HAND_RIGHT].trigger = frame < 10 ? 1.0f : 0.0f;
			sword->asks.spent = 1;
			vr_sword_frame(&view);
		}
		CHECK(sword->dark && went_out == 1 && vr_sword_dark(10) && !vr_sword_dark(20), "put out (%d)", went_out);
		swept = 0;
		vr_sword_frame(&view);
		CHECK(!swept && !sword->was_valid, "a handle cuts nobody");
		view.hands[VR_HAND_RIGHT].trigger = 1.0f;
		vr_sword_frame(&view);
		CHECK(!sword->dark && lit == 2, "lit again");
		/* held on it shivers, and the handle does not */
		for (frame = 0, level = 0.0f; frame < 60; frame++)
		{
			sword->asks.spent = 1;
			vr_sword_frame(&view);
			CHECK(sword->nodes[0].forward.i == 1.0f, "the handle still");
			level = MAX(level, sqrtf(1.0f - sword->nodes[1].forward.i * sword->nodes[1].forward.i));
		}
		CHECK(sword->press.charge == 1.0f && level > 0.004f && level < 0.02f, "the blade shivers: %f", level);
		/* put away lit, it is heard to go out; put away dark, not again */
		view.hands[VR_HAND_RIGHT].weapon_index = NONE;
		vr_sword_frame(&view);
		CHECK(went_out == 2, "put away");
		view.hands[VR_HAND_RIGHT].weapon_index = 10;
		vr_sword_frame(&view);
		CHECK(!sword->dark && lit == 3, "and taken again, lit");
		sword->dark = TRUE; sword->lit = FALSE;
		view.hands[VR_HAND_RIGHT].weapon_index = NONE;
		vr_sword_frame(&view);
		CHECK(went_out == 2, "one that is out goes out no more");
	}
	CASE("leaps")
	{
		int tick;
		real was;

		/* no foe: where they look, 6.5 m, along the ground, and it stops there */
		lunge();
		vr_swords.lunge.target_index = NONE;
		vr_swords.lunge.to.x = VR_LUNGE_LEAPS * VR_SWORD_METRE;
		for (tick = 0; tick < 40 && vr_swords.lunge.going.on; tick++)
		{
			vr_sword_biped_prepare(&physics);
			physics.position.x += physics.movement_desired.i;
			physics.velocity = physics.movement_desired;
		}
		CHECK(!vr_swords.lunge.going.on && fabsf(physics.position.x / VR_SWORD_METRE - 6.5f) < 0.3f && tick < 20,
			"%f m in %d ticks", physics.position.x / VR_SWORD_METRE, tick);
		CHECK(physics.movement_desired.i == 0.0f, "and stands");
		/* out of a jump: through the air, a little up, and it flies on */
		memset(&physics.velocity, 0, sizeof(physics.velocity));
		memset(&physics.position, 0, sizeof(physics.position));
		physics.velocity.i = 0.1f;
		lunge();
		vr_swords.lunge.target_index = NONE;
		vr_swords.lunge.flies = TRUE;
		vr_swords.lunge.to.x = 6.3f * VR_SWORD_METRE, vr_swords.lunge.to.z = 1.6f * VR_SWORD_METRE - physics.width;
		objects[1].biped.flags = FLAG(_biped_airborne_bit);
		physics.in_flags = FLAG(_biped_physics_in_airborne_bit);
		for (tick = 0; tick < 40 && vr_swords.lunge.going.on; tick++)
		{
			vr_sword_biped_prepare(&physics);
			if (!vr_swords.lunge.going.on)
				break;
			physics.velocity.i = physics.movement_desired.i;
			physics.velocity.k -= global_gravity;
			physics.position.x += physics.velocity.i;
			physics.position.z += physics.velocity.k;
		}
		was = sqrtf(physics.velocity.i * physics.velocity.i + physics.velocity.k * physics.velocity.k) * 30 / VR_SWORD_METRE;
		CHECK(physics.position.z / VR_SWORD_METRE > 1.0f && physics.position.x / VR_SWORD_METRE > 5.5f, "up and ahead: %f, %f",
			physics.position.x / VR_SWORD_METRE, physics.position.z / VR_SWORD_METRE);
		CHECK(was > 5.0f && was < 15.0f, "it flies on at %f m/s", was);
		/* a wall on its way, slid along: it is not thrown off sideways */
		memset(&physics.velocity, 0, sizeof(physics.velocity));
		memset(&physics.position, 0, sizeof(physics.position));
		physics.velocity.i = 0.1f;
		lunge();
		vr_swords.lunge.target_index = NONE;
		vr_swords.lunge.flies = TRUE;
		vr_swords.lunge.to.x = 6.3f * VR_SWORD_METRE, vr_swords.lunge.to.z = 0.5f;
		for (tick = 0; tick < 40 && vr_swords.lunge.going.on; tick++)
		{
			physics.velocity.i = tick < 6 ? 0.1f : 0.0f;
			physics.velocity.j = tick < 6 ? 0.0f : 0.09f;
			vr_sword_biped_prepare(&physics);
		}
		was = sqrtf(physics.velocity.i * physics.velocity.i + physics.velocity.j * physics.velocity.j) * 30 / VR_SWORD_METRE;
		CHECK(!vr_swords.lunge.going.on && tick < 12 && was > 2.0f && was < 2.6f, "off the wall at %f m/s in %d ticks", was, tick);
		memset(&physics.velocity, 0, sizeof(physics.velocity));
		/* down at a foe from a ledge: no faster than it lands unhurt */
		memset(&physics.velocity, 0, sizeof(physics.velocity));
		memset(&physics.position, 0, sizeof(physics.position));
		physics.velocity.i = 0.1f;
		lunge();
		vr_swords.lunge.flies = TRUE;
		physics.position.z = 2.5f;
		for (tick = 0, was = 0.0f; tick < 40 && vr_swords.lunge.going.on; tick++)
		{
			vr_sword_biped_prepare(&physics);
			if (!vr_swords.lunge.going.on)
				break;
			physics.velocity.i = physics.movement_desired.i;
			physics.velocity.k -= global_gravity;
			was = MIN(was, physics.velocity.k);
			physics.position.x += physics.velocity.i;
			physics.position.z += physics.velocity.k;
		}
		CHECK(was < -0.05f && was > -0.0905f, "down at %f a tick", was);
	}
	CASE("falls")
	{
		lunge();
		objects[1].biped.flags = FLAG(_biped_airborne_bit);
		vr_sword_biped_prepare(&physics);
		CHECK(!vr_swords.lunge.going.on, "no floor, no lunge");
		CHECK(physics.airborne_acceleration_maximum == 0.0f, "and who fell is not stopped in the air");
	}
	CASE("turns")
	{
		real_point3d blow = objects[1].object.bounding_sphere_center;

		blow.x += 0.5f;
		CHECK(vr_sword_turns(2, NONE, 0, &blow), "a blow that reaches the player");
		blow.x += 0.2f;
		CHECK(!vr_sword_turns(2, NONE, 0, &blow), "one too far off");
		CHECK(vr_sword_turns(2, 1, 0, &blow), "one at the player");
		CHECK(!vr_sword_turns(2, 3, 0, &objects[1].object.bounding_sphere_center), "one at another");
		across = 0;
		CHECK(!vr_sword_turns(2, 1, 0, &blow), "the blade not across it");
		across = 1;
		there[10] = FALSE;
		CHECK(!vr_sword_turns(2, 1, 0, &blow), "a sword that is gone");
	}
	return 0;
}
