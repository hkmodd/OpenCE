#include <string.h>
#include "harness.h"
/* A headset's player's grenade thrown with the arm (source/units/units.c's
unit_throw_grenade_by_hand, as it is): in the hand and out of it in one call,
the kind that was held, and when a unit cannot. */
#include "states.inc"
enum { _unit_grenade_throw_idle, _unit_grenade_throw_wind_up, _unit_grenade_throw_in_hand, _unit_grenade_throw_ending };
struct unit_datum { struct { struct { byte state; } animation; short parent_seat_index; char current_grenade_index;
	short grenade_throw_state; } unit; };
struct tag_block { long count; void *address; };
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&((type *)(block)->address)[index])
struct game_globals_grenade { struct { long index; } throwing_effect; };
static struct game_globals_grenade kinds[2] = { { { NONE } }, { { 77 } } };
static struct { struct tag_block grenades; } globals = { { 2, kinds } };
#define scenario_get_game_globals() (&globals)
static struct unit_datum unit_data;
static long weapon = 5;
static boolean weapon_prevents, kept = TRUE, hand_full;
static short kept_type;
static int in_hand, released, effects, held_type;
static boolean released_premature;
#define unit_get(index) ((void)(index), &unit_data)
static long unit_get_current_weapon_index(long unit_index) { (void)unit_index; return weapon; }
static boolean weapon_prevents_grenade_throwing(long weapon_index) { (void)weapon_index; return weapon_prevents; }
static boolean network_vr_throw_type(long unit_index, short *type) { (void)unit_index; *type = kept_type; return kept; }
static void unit_throw_grenade_move_to_hand(long unit_index)
{
	(void)unit_index;
	in_hand++;
	held_type = unit_data.unit.current_grenade_index;
	unit_data.unit.grenade_throw_state = hand_full ? _unit_grenade_throw_ending : _unit_grenade_throw_in_hand;
}
static void unit_throw_grenade_release(long unit_index, boolean premature)
{
	(void)unit_index;
	released++;
	released_premature = premature;
	unit_data.unit.grenade_throw_state = _unit_grenade_throw_ending;
}
#define effect_new_from_object(effect, a, b, c, d, e, f, g) ((void)(effect), effects++)
#include "under_test.inc"

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";

	unit_data.unit.parent_seat_index = NONE;
	unit_data.unit.animation.state = 0;
	CASE("throws") {
		kept_type = 1;
		unit_data.unit.current_grenade_index = 0;
		unit_throw_grenade_by_hand(3);
		CHECK(in_hand == 1 && released == 1 && !released_premature, "in the hand and gone in one tick (%d, %d)", in_hand, released);
		CHECK(held_type == 1 && unit_data.unit.current_grenade_index == 0, "the kind held, the choice kept (%d)", held_type);
		CHECK(effects == 1, "its throwing effect");
		CHECK(unit_data.unit.animation.state == 0, "no animation of the game's");
		weapon = NONE;
		kept_type = 0;
		unit_throw_grenade_by_hand(3);
		CHECK(released == 2 && effects == 1, "with no weapon, and a kind with no effect");
		hand_full = TRUE;
		unit_throw_grenade_by_hand(3);
		CHECK(in_hand == 3 && released == 2, "no grenade made: none let go");
	} else CASE("cannot") {
		static byte const states[] = { _unit_state_dying_airborne, _unit_state_dying, _unit_state_entering_seat,
			_unit_state_exiting_seat, _unit_state_throw_grenade };
		short index;

		for (index = 0; index < (short)sizeof(states); index++)
		{
			unit_data.unit.animation.state = states[index];
			unit_throw_grenade_by_hand(3);
			CHECK(!in_hand, "in state %d", states[index]);
		}
		unit_data.unit.animation.state = 0;
		unit_data.unit.parent_seat_index = 1;
		unit_throw_grenade_by_hand(3);
		CHECK(!in_hand, "in a seat");
		unit_data.unit.parent_seat_index = NONE;
		weapon_prevents = TRUE;
		unit_throw_grenade_by_hand(3);
		CHECK(!in_hand, "with a flag");
		weapon_prevents = FALSE;
		kept = FALSE;
		unit_throw_grenade_by_hand(3);
		CHECK(!in_hand, "none of its kind left");
		kept = TRUE;
		unit_throw_grenade_by_hand(3);
		CHECK(in_hand == 1, "else it throws");
	}
	else return 2;
	return 0;
}
