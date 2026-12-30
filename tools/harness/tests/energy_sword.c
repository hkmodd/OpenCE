/* the energy sword as a player's weapon (port/linux/game/energy_sword.c) */
#include "harness.h"
#include <string.h>

typedef float real;
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE (-1)
#define PIN(v, low, high) ((v) < (low) ? (low) : (v) > (high) ? (high) : (v))
#define TICKS_PER_SECOND 30
#define ENERGY_SWORD_OUT 0.22f
#define ENERGY_SWORD_IN 0.35f
#define ENERGY_SWORD_LABEL "fb"
#define ENERGY_SWORD_HELD_AS "hp"

struct energy_sword { boolean out; real since, from; };
struct unit_datum { struct { long player_index; } unit; };

static struct unit_datum player = { { 3 } }, elite = { { NONE } };
static boolean rules, headset, local, posed;

static int harness_stricmp(char const *a, char const *b) { return strcmp(a, b); }
#define _stricmp harness_stricmp
static struct unit_datum const *unit_try_and_get(long index) { return index == 1 ? &player : index == 2 ? &elite : NULL; }
static boolean energy_sword_rules(void) { return rules; }
static boolean energy_sword_is(long index) { return index == 9; }
static boolean distributed_player_is_local(long index) { return local; }
static int vr_active(void) { return headset; }
static void const *network_vr_pose_get(long index) { return posed ? &player : NULL; }

#include "under_test.inc"

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";

    CASE("label")
    {
        CHECK(!energy_sword_label(1, "fb"), "without the rules a player's body does not hold it");
        rules = TRUE;
        CHECK(energy_sword_label(1, "fb") && !strcmp(energy_sword_label(1, "fb"), "hp"), "by them it does");
        CHECK(!energy_sword_label(1, "hp"), "asked once: what it is held as has no other");
        CHECK(!energy_sword_label(1, "rl") && !energy_sword_label(1, NULL), "nor has another weapon");
        CHECK(!energy_sword_label(2, "fb"), "an Elite holds it its own way");
        CHECK(!energy_sword_label(7, "fb"), "no unit, none");
    }
    CASE("refused")
    {
        rules = TRUE;
        local = TRUE;
        CHECK(energy_sword_refused(1, 9), "a player with no headset takes none");
        CHECK(!energy_sword_refused(1, 8), "but any other weapon");
        headset = TRUE;
        CHECK(!energy_sword_refused(1, 9), "one with a headset takes it");
        local = FALSE;
        CHECK(energy_sword_refused(1, 9), "another machine's with no pose of its hands does not");
        posed = TRUE;
        CHECK(!energy_sword_refused(1, 9), "with one it does");
    }
    CASE("blade")
    {
        struct energy_sword sword = { TRUE, 100, 0 };

        CHECK(energy_sword_out_at(&sword, 100) == 0, "it begins in the handle");
        CHECK(energy_sword_out_at(&sword, 103) > 0.4f && energy_sword_out_at(&sword, 103) < 0.5f, "it comes out");
        CHECK(energy_sword_out_at(&sword, 107) == 1, "and is out after 0.22 seconds");
        CHECK(energy_sword_out_at(&sword, 40) == 1, "a clock set back leaves it out");
        sword.out = FALSE;
        sword.from = 1;
        CHECK(energy_sword_out_at(&sword, 105) > 0.4f && energy_sword_out_at(&sword, 105) < 0.6f, "it goes in");
        CHECK(energy_sword_out_at(&sword, 111) == 0, "all of it");
        CHECK(energy_sword_out_at(&sword, 40) == 0, "and stays so with the clock set back");
    }
    return 0;
}
