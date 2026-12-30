/* the hands of a player who dies and lives again, and the weapons in them (vr_places_update, port/linux/game/vr_view.c,
with the places themselves, vr_places.c) */
#include "harness.h"
#include <string.h>

#ifndef TEST_FLAG
#define TEST_FLAG(flags, bit) (((flags) & (1UL << (bit))) != 0)
#endif
#define csmemcpy memcpy
#define csmemcmp memcmp
#define TICKS_PER_SECOND 30
enum { _object_dead_bit = 2, MAXIMUM_WEAPONS_PER_UNIT = 4 };
enum { VR_HAND_LEFT, VR_HAND_RIGHT, VR_HAND_COUNT };
enum { VR_ROLE_MAIN, VR_ROLE_OFF };
enum { VR_SHOULDER_DRAW, VR_SHOULDER_PUT, VR_SHOULDER_EXCHANGE, VR_SHOULDER_DROP };
struct unit_datum
{
    struct { long parent_object_index; unsigned long damage_flags; } object;
    struct { long player_index; short current_weapon_index, desired_weapon_index; } unit;
};
struct player_control { short desired_weapon_index; };
struct vr_frame { int controllers; struct { int tracked; } hand[2]; };

#include "places.inc"

static struct
{
    long unit_index, places_unit, flight_weapon, grab_target[2], pull_target[2];
    boolean hand_aiming, bare, places_rode;
    int main_hand, places_logged_current;
    short places_forced, places_logged[VR_PLACE_COUNT];
    unsigned long shoulder_grabs, off_releases, off_exchanges, weapon_switches, passes, grab_requests;
    struct vr_places weapon_places;
} vr_view;

static struct unit_datum unit;
static struct player_control control;
static struct vr_frame seen;
static long inventory[MAXIMUM_WEAPONS_PER_UNIT], now_tick;
static boolean there;
/* what the input counts, and says of the last */
static unsigned long grabs, releases, exchanges, switches, requests;
static int grab_side, grab_kind, held, off_held, request_hand;
/* what came of it */
static int fallen, asked;

static struct unit_datum *unit_try_and_get(long index) { (void)index; return there ? &unit : NULL; }
static struct vr_frame const *vr_frame_get(void) { return &seen; }
static struct player_control *player_control_get(short index) { (void)index; return &control; }
static void player_control_set_desired_weapon(long index, short slot)
{ (void)index; control.desired_weapon_index = slot; unit.unit.current_weapon_index = slot; }
static long unit_inventory_get_weapon(long index, short slot) { (void)index; return inventory[slot]; }
static short unit_inventory_get_must_be_readied_weapon(long index) { (void)index; return NONE; }
static long game_time_get(void) { return now_tick; }
static short dual_wield_slot(long index) { (void)index; return NONE; }
static boolean dual_wield_begin(long index, short slot) { (void)index; (void)slot; return FALSE; }
static void dual_wield_end(long index) { (void)index; }
static void dual_wield_set_controls(long index, float trigger, boolean reload) { (void)index; (void)trigger; (void)reload; }
static unsigned long vr_input_shoulder_grabs(int *side, int *kind) { *side = grab_side; *kind = grab_kind; return grabs; }
static unsigned long vr_input_off_released(int *side, float velocity[3]) { *side = NONE; memset(velocity, 0, 12); return releases; }
static unsigned long vr_input_off_exchanges(int *side) { *side = NONE; return exchanges; }
static unsigned long vr_input_weapon_switches(void) { return switches; }
static unsigned long vr_input_passes(void) { return 0; }
static unsigned long vr_input_grab_request(int *hand, int *pulled) { *hand = request_hand; *pulled = 0; return requests; }
static int vr_input_shoulder_hand(void) { return VR_HAND_RIGHT; }
static int vr_input_left_handed(void) { return 0; }
static int vr_input_holding(void) { return held; }
static void vr_input_hand_takes(int hand) { (void)hand; held = 1; }
static void vr_input_hands_bare(void) { held = 0; }
static int vr_input_off_take(void) { off_held = 1; return 1; }
static int vr_input_off_holding(int *side, float *trigger, unsigned long *transfers)
{ *side = NONE; *trigger = 0; *transfers = 0; return off_held; }
static int vr_input_reload(int role) { (void)role; return 0; }
static void vr_haptic(int hand, float strong, float seconds) { (void)hand; (void)strong; (void)seconds; }
static void platform_log(char const *format, ...) { (void)format; }
static void network_vr_grab(long player, long weapon, short hand, boolean from_afar, short laid)
{ (void)player; (void)weapon; (void)hand; (void)from_afar; (void)laid; asked++; }
static void vr_flight_begin(long weapon, short hand) { (void)weapon; (void)hand; }
static void vr_flight(struct vr_places *places, struct unit_datum *of, long now) { (void)places; (void)of; (void)now; }
/* (the host takes it out of the inventory) */
static void vr_drop(struct unit_datum const *of) { fallen++; inventory[of->unit.current_weapon_index] = NONE; }
static void vr_let_fall(struct unit_datum const *of, short slot, float const local[3], int hand)
{ (void)of; (void)local; (void)hand; fallen++; inventory[slot] = NONE; }

#include "view.inc"

static void frames(int count)
{
    while (count--)
    {
        vr_places_update(0);
        now_tick++;
    }
}
/* the hand that holds the weapon opened, away from the shoulders */
static void opened(void)
{
    grabs++; grab_kind = VR_SHOULDER_DROP; grab_side = NONE; held = 0;
}
static void alive(void)
{
    memset(&vr_view, 0, sizeof(vr_view));
    memset(&unit, 0, sizeof(unit));
    there = 1;
    unit.object.parent_object_index = NONE;
    vr_view.unit_index = 5; vr_view.places_unit = NONE; vr_view.flight_weapon = NONE;
    vr_view.hand_aiming = 1; vr_view.main_hand = VR_HAND_RIGHT;
    vr_view.grab_target[0] = vr_view.grab_target[1] = 90;
    seen.controllers = seen.hand[0].tracked = seen.hand[1].tracked = 1;
    inventory[0] = 100; inventory[1] = 101; inventory[2] = inventory[3] = NONE;
    frames(3);
    CHECK(vr_view.weapon_places.slot[VR_HAND_RIGHT] == 0 && held && !vr_view.bare, "a weapon in the hand");
}
/* dead, as the game has it: the unit still the player's, no more, or none */
static void dies(int how)
{
    if (how == 0)
        unit.object.damage_flags = 1UL << _object_dead_bit;
    else if (how == 1)
        unit.unit.player_index = NONE;
    else
        there = 0;
}
/* the saved game taken: the same unit, with what it had */
static void again(void)
{
    there = 1;
    unit.object.damage_flags = 0;
    unit.unit.player_index = 0;
    now_tick -= 200;
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    int how;

    CASE("opened")
    {
        for (how = 0; how < 3; how++)
        {
            alive();
            dies(how);
            frames(2);
            opened();
            frames(30);
            again();
            frames(5);
            CHECK(!fallen, "%d: what a dead player's hand let go of falls in no life after", how);
            CHECK(vr_view.weapon_places.slot[VR_HAND_RIGHT] == 0 && held && !vr_view.bare, "%d: it is in the hand", how);
            CHECK(vr_view.weapon_places.slot[VR_PLACE_SHOULDER(VR_HAND_RIGHT)] == 1 ||
                vr_view.weapon_places.slot[VR_PLACE_SHOULDER(VR_HAND_LEFT)] == 1, "%d: the other at a shoulder", how);
            /* and a living one's falls */
            opened();
            frames(1);
            CHECK(fallen == 1, "%d: a living player's falls", how);
            fallen = 0;
        }
    }
    CASE("others")
    {
        /* the switch button, the other hand and a grip by a weapon on the ground */
        for (how = 0; how < 3; how++)
        {
            alive();
            dies(how);
            switches++; releases++; exchanges++; requests++; request_hand = VR_HAND_LEFT;
            frames(30);
            again();
            frames(5);
            CHECK(!fallen && !asked, "%d: nothing falls nor is asked for", how);
            CHECK(vr_view.weapon_places.slot[VR_HAND_RIGHT] == 0, "%d: the same weapon in the hand", how);
        }
    }
    CASE("unseen")
    {
        /* (a living player's hand not seen for a moment: what it did is done as it is seen) */
        alive();
        vr_view.hand_aiming = 0;
        opened();
        frames(5);
        CHECK(!fallen, "not yet");
        vr_view.hand_aiming = 1;
        frames(1);
        CHECK(fallen == 1, "the hand seen, it falls");
    }
    return 0;
}
