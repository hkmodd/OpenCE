/* the shield felt in the hands (port/linux/src/vr_shield_felt.c) */
#include "harness.h"

#include "under_test.inc"

#define FRAME (1.0f / 90.0f)

static struct vr_shield_felt felt;
static struct vr_shield_pulse pulses[4096];
static int count;

/* `seconds` of it from `from` to `to`, in the game's ticks seen at 90 frames a second */
static void goes(float from, float to, float seconds)
{
    int frames = (int)(seconds / FRAME + 0.5f), index;

    count = 0;
    for (index = 1; index <= frames; index++)
        count += vr_shield_felt_update(&felt, 7, from + (to - from) * (float)(index / 3) / (float)(frames / 3), FRAME, &pulses[count]);
}

static void whole(float shield)
{
    vr_shield_felt_reset(&felt);
    goes(shield, shield, 1.0f);
    CHECK(count == 0, "a shield that stays is not felt (%d)", count);
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    int index;

    CASE("breaks") {
        whole(1.0f);
        goes(1.0f, 0.4f, 0.1f);
        CHECK(count == 0, "less of it: only the hit is felt");
        goes(0.4f, 0.0f, 0.1f);
        CHECK(count == 1 && pulses[0].low && pulses[0].amplitude > 0.8f && pulses[0].seconds > 0.15f, "it breaks: one low blow (%d)", count);
        goes(0.0f, 0.0f, 4.5f);
        CHECK(count == 4, "down: a beat a second (%d)", count);
        for (index = 0; index < count; index++)
            CHECK(pulses[index].low && pulses[index].amplitude < 0.2f, "faint");
        return 0;
    }
    CASE("returns") {
        whole(1.0f);
        goes(1.0f, 0.0f, 0.1f);
        goes(0.0f, 0.0f, 2.5f);
        goes(0.0f, 1.0f, 2.0f);
        CHECK(count >= 17 && count <= 22, "ten shivers a second (%d)", count);
        for (index = 1; index < count; index++)
            CHECK(pulses[index].amplitude > pulses[index - 1].amplitude, "each stronger (%d)", index);
        CHECK(pulses[0].amplitude < 0.1f && !pulses[0].low, "from next to nothing");
        CHECK(pulses[count - 1].amplitude == 0.5f && pulses[count - 2].amplitude < 0.23f, "and a tick when whole");
        goes(1.0f, 1.0f, 3.0f);
        CHECK(count == 0, "then nothing (%d)", count);
        return 0;
    }
    CASE("stops") {
        whole(1.0f);
        goes(1.0f, 0.0f, 0.1f);
        goes(0.0f, 0.5f, 1.0f);
        goes(0.5f, 0.5f, 3.0f);
        CHECK(count <= 2, "one that stops rising is quiet, and beats no more (%d)", count);
        goes(0.5f, 0.0f, 0.1f);
        CHECK(count == 1 && pulses[0].low, "and breaks again");
        return 0;
    }
    CASE("over") {
        whole(1.0f);
        goes(1.0f, 3.0f, 2.0f);
        CHECK(count > 15 && pulses[count - 1].amplitude == 0.5f && pulses[count - 2].amplitude > 0.35f, "the overshield, to its tick (%d)", count);
        goes(3.0f, 1.2f, 40.0f);
        CHECK(count == 0, "its ebb is not felt (%d)", count);
        goes(1.2f, 0.98f, 1.0f);
        goes(0.98f, 1.0f, 0.1f);
        CHECK(count >= 1 && pulses[count - 1].amplitude == 0.5f, "whole again");
        return 0;
    }
    CASE("another") {
        struct vr_shield_pulse pulse;

        whole(1.0f);
        CHECK(!vr_shield_felt_update(&felt, 8, 0.0f, FRAME, &pulse), "another's, with none: no break");
        for (index = 0; index < 300; index++)
            CHECK(!vr_shield_felt_update(&felt, 8, 0.0f, FRAME, &pulse), "one that never had a shield does not beat");
        CHECK(!vr_shield_felt_update(&felt, 7, 1.0f, FRAME, &pulse), "born again: nothing to tell");
        CHECK(!vr_shield_felt_update(&felt, -1, 0.0f, FRAME, &pulse), "a film, a death: no break");
        CHECK(!vr_shield_felt_update(&felt, -1, 0.0f, FRAME, &pulse), "nor while it lasts");
        CHECK(!vr_shield_felt_update(&felt, 7, 0.3f, FRAME, &pulse), "nor after it");
        return 0;
    }
    return 2;
}
