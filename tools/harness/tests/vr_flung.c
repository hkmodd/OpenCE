/* the bodies in the air of a fist (port/linux/game/vr_flung.c): what they run into, whoever sent them. Unit 0 is a player's,
1 to 4 foes, 5 a friend; each stands at x its number, sizes 0. */
#include "harness.h"
#include <math.h>
#include <stdarg.h>
typedef union { struct { real x, y, z; }; real n[3]; } flung_point;
typedef union { struct { real i, j, k; }; real n[3]; } flung_vector;
#define real_point3d flung_point
#define real_vector3d flung_vector
#define NUMBEROF(a) (sizeof(a) / sizeof(*(a)))
#define csmemset memset
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
enum { _object_type_biped, _object_type_vehicle };
enum { _object_dead_bit };
enum { _object_at_rest_bit };
enum { _biped_airborne_bit };
enum { _unit_is_special_bit };
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define PIN(x, low, high) ((x) < (low) ? (low) : (x) > (high) ? (high) : (x))
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
enum { _damage_area_of_effect_bit };
#define _object_mask_biped 1
struct object_header { short type; unsigned long flags; long parent_object_index; unsigned short damage_flags; short owner_team_index; long location;
	real_vector3d translational_velocity; real_point3d bounding_sphere_center; };
struct object_datum { long definition_index; struct object_header object; };
struct unit_datum { long definition_index; struct object_header object; struct { long player_index; } unit; struct { unsigned long flags; } biped; };
#define biped_datum unit_datum
#define THINGS 40
static struct unit_datum things[THINGS];
static int gone[THINGS], left;
static long now;
static long game_time_get(void) { return now; }
static void *object_try_and_get(long index) { return index >= 0 && index < THINGS && !gone[index] ? &things[index] : NULL; }
static void *there(long index) { void *object = object_try_and_get(index); CHECK(object, "object %ld asked for, and gone", index); return object; }
#define object_get(i) ((struct object_datum *)there(i))
#define object_try_and_get(i) ((struct object_datum *)object_try_and_get(i))
#define unit_try_and_get(i) ((struct unit_datum *)object_try_and_get(i))
#define player_try_and_get(i) (!left && (i) == 7)
static struct { struct { real acceleration_scale; } object; struct { unsigned long flags; } unit; } definition = { { 1.0f }, { 0 } };
#define biped_definition_get(i) ((void)(i), &definition)
#define biped_get(i) ((struct unit_datum *)there(i))
#define object_definition_get(i) ((void)(i), &definition)
#define game_team_is_enemy(a, b) ((a) != (b))
static real magnitude3d(real_vector3d const *v) { return sqrtf(v->i * v->i + v->j * v->j + v->k * v->k); }
static real dot_product3d(real_vector3d const *a, real_vector3d const *b) { return a->i * b->i + a->j * b->j + a->k * b->k; }
static real normalize3d(real_vector3d *v) { real l = magnitude3d(v); if (l > 0.0f) { v->i /= l; v->j /= l; v->k /= l; } return l; }
static void scale_vector3d(real_vector3d const *a, real c, real_vector3d *r) { r->i = c * a->i; r->j = c * a->j; r->k = c * a->k; }
static void vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *r) { r->i = b->x - a->x; r->j = b->y - a->y; r->k = b->z - a->z; }
struct damage_data { long definition, flags, location, owner_object_index, owner_player_index; short owner_team_index; real_point3d origin, epicenter; real_vector3d direction; real multiplier; };
static void damage_data_new(struct damage_data *damage, long index) { memset(damage, 0, sizeof(*damage)); damage->definition = index; }
static int hurts[THINGS], dealing;
static struct damage_data last;
static void network_damage_vr_dealing(boolean on) { dealing = on; }
static void object_cause_damage(struct damage_data *damage, long object, short a, short b, short c, void *d)
{
	(void)a; (void)b; (void)c; (void)d;
	CHECK(dealing, "no machine reports it");
	hurts[object]++; last = *damage;
}
static int turns;
static void biped_accelerate(long object, real_vector3d const *by)
{
	real half = things[object].object.damage_flags ? 1.0f : 0.5f;

	things[object].object.translational_velocity.i += half * by->i;
	things[object].object.translational_velocity.k += half * by->k;
	things[object].biped.flags |= FLAG(_biped_airborne_bit);
	turns++;
}
static short objects_in_sphere(long a, long b, long *location, real_point3d const *at, real radius, long *found, short most)
{
	short count = 0, index;

	(void)a; (void)b; (void)location;
	for (index = 0; index < THINGS && count < most; index++)
		if (!gone[index] && fabsf(things[index].object.bounding_sphere_center.x - at->x) <= radius) found[count++] = index;
	return count;
}
void platform_log(char const *format, ...) { (void)format; }
#include "flung.inc"
#include "under_test.inc"

#define METRE (1.0f / (3.048f * 30.0f))
static void world(void)
{
	short index;

	memset(things, 0, sizeof(things)); memset(gone, 0, sizeof(gone)); memset(hurts, 0, sizeof(hurts));
	for (index = 0; index < THINGS; index++)
	{
		things[index].object.parent_object_index = NONE;
		things[index].object.owner_team_index = index == 0 || index == 5 ? 1 : 2;
		things[index].object.bounding_sphere_center.x = index;
		things[index].unit.player_index = index ? NONE : 7;
	}
	left = 0; now = 1000;
	vr_flung_reset();
}
static void punch(real speed, long object)
{
	real_vector3d way = { { speed, 0, 0 } };

	vr_flung_by_fist(0, object, 77, &way, TRUE);
}
static void tick(void) { now++; vr_flung_tick(); }
#define SPEED(index) (magnitude3d(&things[index].object.translational_velocity) / METRE)
#define STOPS(index) (things[index].object.translational_velocity.i = things[index].object.translational_velocity.k = 0.0f)

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	real passed;
	int index;

	world();
	CASE("reckons") {
		CHECK(vr_flung_bowls(3.0f, &passed) == 0 && passed == 0, "a body that rolls bowls no one over");
		CHECK(vr_flung_bowls(12.0f, &passed) > 1 && passed > 0.5f && passed < 1, "one in the air does, with a part of its speed");
		CHECK(vr_flung_crashes(12.0f, 9.0f) == 0, "the ground's rub is no wall");
		CHECK(vr_flung_crashes(9.0f, 12.0f) == 0, "nor a fall that gains");
		CHECK(vr_flung_crashes(12.0f, 1.0f) > 1, "a wall is");
	}
	CASE("flies") {
		punch(7.0f, 1);
		CHECK(SPEED(1) > 6.0f, "it goes: %f", SPEED(1));
		tick();
		CHECK(!hurts[1] && !hurts[2], "nothing in its way yet");
		things[1].object.bounding_sphere_center.x = 1.6f;
		tick();
		CHECK(hurts[2] == 1 && SPEED(2) > 1.0f && last.owner_object_index == 0 && last.owner_player_index == 7 && last.definition == 77,
			"it bowls over the next, by its player's blow");
		tick();
		CHECK(hurts[2] == 1, "once");
		STOPS(1);
		tick();
		CHECK(hurts[1] == 1, "and a wall hurts it");
		tick();
		CHECK(hurts[1] == 1, "once");
	}
	CASE("weights") {
		/* the maps' own numbers: a grunt, a jackal, a flood come, an elite half, a hunter and the unmoved none */
		CHECK(vr_flung_share_of(0.9f) == 1 && vr_flung_share_of(1.0f) == 1 && vr_flung_share_of(1.2f) == 1, "the light");
		CHECK(fabsf(vr_flung_share_of(0.6f) - 0.5f) < 0.01f, "an elite: %f", vr_flung_share_of(0.6f));
		CHECK(vr_flung_share_of(0.5f) == 0 && vr_flung_share_of(0.0f) == 0, "a hunter, and what nothing moves");
		definition.object.acceleration_scale = 0.9f;
		CHECK(vr_flung_share(1) == 1 && vr_flung_share(0) == 0, "no player");
		things[1].object.parent_object_index = 3;
		CHECK(vr_flung_share(1) == 0, "none in a seat");
		things[1].object.parent_object_index = NONE; definition.unit.flags = FLAG(_unit_is_special_bit);
		CHECK(vr_flung_share(1) == 0, "none that the game does not move");
		definition.unit.flags = 0;
		CHECK(vr_flung_comes_at(1) > 12.0f && vr_flung_comes_at(0.5f) < 12.0f, "how fast");
	}
	CASE("drawn") {
		/* a grunt 20 m off comes to the chest in under two seconds, and stops before it */
		real_point3d chest = { { 0, 0, 0.35f } };
		real fastest = 0.0f, was, steepest = 0.0f;
		int there = 0;

		definition.object.acceleration_scale = 0.9f; turns = 0;
		things[1].object.bounding_sphere_center.x = 6.5f;
		for (index = 0; index < 60 && !there; index++)
		{
			was = things[1].object.translational_velocity.i;
			there = vr_flung_draws(1, &chest, 1.0f);
			if (was - things[1].object.translational_velocity.i > steepest)
				steepest = was - things[1].object.translational_velocity.i;
			things[1].object.bounding_sphere_center.x += things[1].object.translational_velocity.i;
			things[1].object.bounding_sphere_center.z += things[1].object.translational_velocity.k;
			if (SPEED(1) > fastest) fastest = SPEED(1);
		}
		CHECK(there && index > 30 && index < 60, "there, after %d ticks", index);
		CHECK(fastest > 12.0f && fastest < 17.0f && steepest < 4.5f * METRE, "%f m/s, by %f", fastest, steepest / METRE);
		CHECK(things[1].object.bounding_sphere_center.x > 0.3f && things[1].object.bounding_sphere_center.x < 0.56f &&
			SPEED(1) < 4.0f, "before the chest, slow: %f, %f", things[1].object.bounding_sphere_center.x, SPEED(1));
		CHECK(turns == 1, "turned to it once (%d)", turns);
		CHECK(vr_flung_draws(0, &chest, 1.0f) && SPEED(0) == 0, "a player is not");
		gone[1] = 1;
		CHECK(vr_flung_draws(1, &chest, 1.0f), "nor what is gone");
	}
	CASE("spared") {
		/* no friend, no player, none in a seat, none behind */
		punch(7.0f, 4); things[4].object.bounding_sphere_center.x = 4.6f; tick();
		CHECK(!hurts[5], "a friend");
		world(); punch(7.0f, 1); things[2].unit.player_index = 7; things[1].object.bounding_sphere_center.x = 1.6f; tick();
		CHECK(!hurts[2], "a player");
		world(); punch(7.0f, 3); things[3].object.bounding_sphere_center.x = 2.4f; tick();
		CHECK(!hurts[2], "who is behind it");
		world(); punch(7.0f, 1); things[1].object.parent_object_index = 5; STOPS(1); tick();
		things[1].object.parent_object_index = NONE; tick();
		CHECK(!hurts[1], "nor what sat down");
	}
	CASE("gone") {
		/* whose blow it was died, or left the game, or got in a seat: it goes on, on the clock of the game */
		punch(7.0f, 1); gone[0] = left = 1; STOPS(1); tick();
		CHECK(hurts[1] == 1 && last.owner_object_index == NONE && last.owner_player_index == NONE && last.owner_team_index == 1,
			"a wall hurts it, by nobody's blow of their side");
		world(); punch(7.0f, 1); things[0].object.parent_object_index = 5;
		for (index = 0; index < 200; index++) { things[1].object.bounding_sphere_center.x = 50; tick(); }
		STOPS(1); tick();
		CHECK(!hurts[1], "and is in the air no more, long after");
		world(); punch(7.0f, 1); punch(7.0f, 2); things[1].object.bounding_sphere_center.x = 1.6f; tick();
		CHECK(!hurts[2], "one in the air bowls over no other");
	}
	CASE("reverted") {
		punch(7.0f, 1); tick(); STOPS(1); now = 500; vr_flung_tick();
		CHECK(!hurts[1], "back at a saved game it stands: no wall");
		world(); punch(7.0f, 1); vr_flung_reset(); STOPS(1); tick();
		CHECK(!hurts[1], "nor at a checkpoint in the same tick");
	}
	CASE("full") {
		/* more than there are places for: the oldest is let go, and a blow that takes its own body's place is safe */
		punch(7.0f, 1); tick();
		for (index = 6; index < 6 + VR_FLUNG_BODIES; index++) { things[index].object.bounding_sphere_center.x = 100.0f * index; punch(7.0f, index); }
		STOPS(1); tick();
		CHECK(!hurts[1], "the first is watched no more");
		for (index = 6; index < 6 + VR_FLUNG_BODIES; index++) STOPS(index);
		tick();
		for (index = 6; index < 6 + VR_FLUNG_BODIES; index++) CHECK(hurts[index] == 1, "each of the others is: %d", index);
		/* all as old, and the first runs into one: that one has its place from then on */
		world();
		for (index = 6; index < 6 + VR_FLUNG_BODIES; index++) { things[index].object.bounding_sphere_center.x = 100.0f * index; punch(7.0f, index); }
		things[2].object.bounding_sphere_center.x = 600.4f; tick();
		CHECK(hurts[2] == 1 && SPEED(2) > 1.0f, "bowled over");
		STOPS(6); STOPS(7); tick();
		CHECK(!hurts[6] && hurts[7] == 1, "in the stead of who ran into it: %d %d", hurts[6], hurts[7]);
	}
	CASE("twice") {
		/* struck again in the air, with a place come free before its own */
		punch(7.0f, 1); punch(7.0f, 2); gone[1] = 1; tick(); punch(7.0f, 2);
		STOPS(2); tick();
		CHECK(hurts[2] == 1, "one wall, one blow: %d", hurts[2]);
		world(); punch(7.0f, 1); punch(7.0f, 2); gone[1] = 1; tick(); punch(-7.0f, 2); tick();
		CHECK(!hurts[2], "a blow the other way is no wall");
	}
	CASE("blade") {
		real_vector3d way = { { 1, 0, 0 } };
		things[1].object.damage_flags = FLAG(_object_dead_bit);
		vr_flung_by_blade(1, &way);
		CHECK(fabsf(SPEED(1) - 2.5f) < 0.01f, "a blade's push: %f", SPEED(1));
		things[1].object.damage_flags = 0; things[1].object.translational_velocity.i = 20.0f * METRE; vr_flung_by_blade(1, &way);
		STOPS(1); tick();
		CHECK(!hurts[1], "and is not watched");
		things[2].unit.player_index = 7; vr_flung_by_blade(2, &way);
		CHECK(SPEED(2) == 0.0f, "no player is sent");
	}
	return 0;
}
