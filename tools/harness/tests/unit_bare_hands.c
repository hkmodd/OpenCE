#include "harness.h"
#include <string.h>
/* The animations a headset's player's unit is posed with, its hands bared
and armed again (source/units/units.c), its weapon the unit's all the while */
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&((type *)(block)->address)[index])
struct tag_block { long count; void *address; };
struct animation_graph_weapon_type { char label[32]; };
struct animation_graph_weapon_class { struct tag_block weapon_types; };
struct animation_graph_unit_seat { struct tag_block weapon_classes; };
struct animation_graph { struct tag_block unit_seats; };
struct unit_definition { struct { struct { long index; } animation_graph; } object; };
struct unit_datum
{
	long definition_index;
	struct
	{
		long player_index;
		short current_weapon_index;
		struct { short seat_index, weapon_index, weapon_type_index; } animation;
	} unit;
};
static struct animation_graph_weapon_type rifles[] = {{"ar"}, {"sr"}}, none[] = {{""}};
static struct animation_graph_weapon_class classes[] = {{{2, rifles}}, {{1, none}}};
static struct animation_graph_unit_seat seat = {{2, classes}};
static struct animation_graph graph = {{1, &seat}};
static struct unit_definition definition;
static struct unit_datum unit;
static boolean headsets, bare;
static char const *label = "sr";
static struct unit_datum *unit_get(long index) { return &unit; }
static struct unit_definition *unit_definition_get(long index) { return &definition; }
static struct animation_graph *animation_graph_definition_get(long index) { return &graph; }
static long unit_inventory_get_weapon(long unit_index, short index) { return index == NONE ? NONE : 9; }
static char const *weapon_get_label(long index) { return label; }
static boolean network_vr_bodies(void) { return headsets; }
static boolean network_vr_body_bare(long index) { return headsets && bare; }
#include "under_test.inc"

int main(int count, char **arguments)
{
	char const *case_name = count > 1 ? arguments[1] : "";
	unit.unit.animation.weapon_type_index = 1;
	CASE("flat") {
		bare = TRUE;
		CHECK(!strcmp(unit_get_current_weapon_label(0), "sr") && !unit_hands_changed(0), "no headset: the weapon's");
		unit.unit.current_weapon_index = NONE;
		CHECK(!strcmp(unit_get_current_weapon_label(0), "unarmed"), "no weapon: none's");
		CHECK(!unit_hands_changed(0), "and nothing of the game's order changes");
	} else CASE("bared") {
		headsets = TRUE;
		CHECK(!unit_hands_changed(0), "a rifle, posed for one");
		bare = TRUE;
		CHECK(!strcmp(unit_get_current_weapon_label(0), "unarmed") && unit_hands_changed(0), "bared: to be posed so");
		CHECK(unit.unit.current_weapon_index == 0, "the weapon still the unit's");
		unit.unit.animation.weapon_index = 1; unit.unit.animation.weapon_type_index = 0;
		CHECK(!unit_hands_changed(0), "and once");
		bare = FALSE;
		CHECK(!strcmp(unit_get_current_weapon_label(0), "sr") && unit_hands_changed(0), "taken again");
		/* the headset taken off with the hands bare: posed for the weapon once more */
		unit.unit.animation.weapon_index = 0; unit.unit.animation.weapon_type_index = 1; bare = TRUE;
		CHECK(unit_hands_changed(0), "bared again");
		unit.unit.animation.weapon_index = 1; unit.unit.animation.weapon_type_index = 0; headsets = FALSE;
		CHECK(unit_hands_changed(0) && unit_hands_changed(0), "no headset any more: armed again, till it is");
		unit.unit.animation.weapon_index = 0; unit.unit.animation.weapon_type_index = 1;
		CHECK(!unit_hands_changed(0), "it is");
		unit.unit.animation.weapon_index = 1; unit.unit.animation.weapon_type_index = 0;
		CHECK(!unit_hands_changed(0), "then the game's alone");
		headsets = TRUE; bare = FALSE;
		unit.unit.player_index = NONE;
		CHECK(!unit_hands_changed(0), "not the enemies'");
	} else CASE("unlabelled") {
		headsets = TRUE; label = "";
		unit.unit.animation.weapon_index = 1; unit.unit.animation.weapon_type_index = 0;
		CHECK(!unit_hands_changed(0), "a map's weapon of no label is held as none, not posed anew each tick");
	} else return 2;
	return 0;
}
