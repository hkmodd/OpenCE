#include <math.h>
#include <string.h>
#include "harness.h"
/* What a weapon does between its shots, felt in the hand (port/linux/game/vr_hum.c, whole). */
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#ifndef PIN
#define PIN(n, low, high) MIN(MAX(n, low), high)
#endif
#ifndef TICKS_PER_SECOND
#define TICKS_PER_SECOND 30
#endif
struct tag_block { long count; void *address; };
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&((type *)(block)->address)[index])
#include "states.inc"
struct weapon_trigger { short state; short state_timer; };
struct weapon_trigger_definition { real charging_time; };
struct weapon_datum { long definition_index; struct { unsigned long flags; real heat; struct weapon_trigger triggers[2]; } weapon; };
struct weapon_definition { struct { real heat_overheated_threshold; struct tag_block triggers; } weapon; };
static struct weapon_datum gun;
static struct weapon_trigger_definition trigger = { 0.6f };
static struct weapon_definition gun_definition = { { 0.8f, { 1, &trigger } } };
static long now;
static struct weapon_datum *weapon_try_and_get(long index) { return index == 5 ? &gun : NULL; }
#define weapon_definition_get(index) ((void)(index), &gun_definition)
static long game_time_get(void) { return now; }
#include "under_test.inc"

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	real motors[2], last;

	CASE("charge") {
		short tick;
		int beats = 0;

		vr_weapon_hum(5, motors);
		CHECK(motors[0] == 0.0f && motors[1] == 0.0f, "at rest: nothing");
		vr_weapon_hum(NONE, motors);
		CHECK(motors[1] == 0.0f, "no weapon");
		gun.weapon.triggers[0].state = _trigger_charging;
		for (tick = 18, last = 0.0f; tick >= 0; tick--)
		{
			gun.weapon.triggers[0].state_timer = tick;
			vr_weapon_hum(5, motors);
			CHECK(motors[1] > last && motors[1] <= 0.351f && motors[0] == 0.0f, "it climbs (%d: %f)", tick, motors[1]);
			last = motors[1];
		}
		gun.weapon.triggers[0].state = _trigger_charged;
		for (now = 0, last = -1.0f; now < 60; now++)
		{
			vr_weapon_hum(5, motors);
			CHECK(motors[1] >= 0.2f && motors[0] < 0.5f, "held: there all along");
			beats += last >= 0.0f && fabsf(motors[1] - last) > 0.05f;
			last = motors[1];
		}
		CHECK(beats >= 20 && beats <= 40, "and trembles (%d turns in two seconds)", beats);
		trigger.charging_time = 0.0f;
		gun.weapon.triggers[0].state = _trigger_charging;
		vr_weapon_hum(5, motors);
		CHECK(motors[1] == 0.0f, "a tag with no charging time");
		gun_definition.weapon.triggers.count = 0;
		gun.weapon.triggers[0].state = _trigger_charged;
		vr_weapon_hum(5, motors);
		CHECK(motors[1] == 0.0f, "a tag with no trigger");
	} else CASE("heat") {
		real sum, sum_last = 1e9f;
		int step;

		gun.weapon.heat = 0.3f;
		vr_weapon_hum(5, motors);
		CHECK(motors[1] == 0.0f, "warm: nothing");
		gun.weapon.heat = 0.7f;
		vr_weapon_hum(5, motors);
		CHECK(motors[1] > 0.05f && motors[1] < 0.2f, "hot: a little (%f)", motors[1]);
		/* overheated: it hisses, and dies away as it cools */
		gun.weapon.flags = 1;
		for (step = 0; step < 8; step++)
		{
			gun.weapon.heat = 1.0f - 0.1f * (real)step;
			for (sum = 0.0f, last = -1.0f; now < 10 * step + 10; now++)
			{
				vr_weapon_hum(5, motors);
				CHECK(motors[1] != last && motors[1] <= 0.401f, "a hiss");
				last = motors[1];
				sum += motors[1];
			}
			CHECK(sum <= sum_last && sum > 0.0f, "less as it cools (%d: %f)", step, sum);
			sum_last = sum;
		}
		gun_definition.weapon.heat_overheated_threshold = 0.0f;
		vr_weapon_hum(5, motors);
		CHECK(motors[1] == 0.0f, "a tag with no threshold: %f", motors[1]);
	}
	else return 2;
	return 0;
}
