/* a blade in the hand (port/linux/src/vr_blade.c) */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

static struct vr_blade blade;
/* where the hand is and where the blade points (radians to the left) */
static float at[3], turned;

/* so long at these speeds (the hand's, metres a second; the wrist's, radians
a second): the hardest cut at `reach` */
static float move(float x, float z, float turn, float seconds, float rate, float reach)
{
    float t, most = 0;

    for (t = 0; t < seconds; t += 1.0f / rate)
    {
        float along[3], cut;

        at[0] += x / rate;
        at[2] += z / rate;
        turned += turn / rate;
        along[0] = -sinf(turned);
        along[1] = 0;
        along[2] = -cosf(turned);
        vr_blade_move(&blade, at, along, 1.0f / rate);
        cut = vr_blade_cut(&blade, reach);
        if (cut > most)
            most = cut;
    }
    return most;
}

int main(int argc, char **argv)
{
    static float const rates[] = { 72, 90, 120 };
    char const *case_name = argc > 1 ? argv[1] : "";
    int n;

    vr_blade_reset(&blade);
    CASE("strokes")
    {
        for (n = 0; n < 3; n++)
        {
            CHECK(move(3, 0, -8, 0.15f, rates[n], 0.6f) == 1, "a slash is a whole blow at %.0f Hz", rates[n]);
            move(0, 0, 0, 0.3f, rates[n], 0.6f);
            turned = 0;
            vr_blade_reset(&blade);
            CHECK(move(0, -3, 0, 0.15f, rates[n], 1.0f) == 1, "and a thrust");
            move(0, 0, 0, 0.3f, rates[n], 0.6f);
            CHECK(move(0, 3, 0, 0.15f, rates[n], 1.0f) == 0, "drawing it back is none");
        }
    }
    CASE("touches")
    {
        CHECK(move(0, 0, 0, 0.5f, 90, 1.0f) == 0, "at rest, nothing");
        CHECK(move(1.0f, 0, 0, 0.5f, 90, 1.0f) == 0, "nor an arm that swings as one walks");
        CHECK(move(0, -1.0f, 0, 0.5f, 90, 1.0f) == 0, "nor one pushed ahead so");
        CHECK(move(0.3f, 0, -1.5f, 0.5f, 90, 1.0f) == 0, "nor one turned to look at");
    }
    CASE("wrist")
    {
        float flick = move(0, 0, -20, 0.1f, 90, 1.0f);

        CHECK(flick > 0.1f && flick < 0.5f, "a flick of the wrist is a part of a blow (%f)", flick);
        turned = 0;
        vr_blade_reset(&blade);
        CHECK(move(2, 0, -5, 0.15f, 90, 0.2f) < 0.5f && move(2, 0, -5, 0.15f, 90, 1.0f) == 1, "the point cuts harder than by the fist");
    }
    CASE("lost")
    {
        move(0, 0, 0, 0.3f, 90, 0.6f);
        at[0] += 1.0f;
        CHECK(move(0, 0, 0, 0.012f, 90, 0.6f) == 0, "a hand that the tracking finds elsewhere strikes nothing");
    }
    CASE("pass")
    {
        CHECK(vr_blade_wounds(&blade, 5, 0, 0) == 0, "a touch is no wound");
        CHECK(vr_blade_wounds(&blade, 5, 0.4f, 0) == 0.4f, "the first of a pass");
        CHECK(vr_blade_wounds(&blade, 5, 0.45f, 0) == 0, "hardly harder: the same one");
        CHECK(fabsf(vr_blade_wounds(&blade, 5, 1, 0) - 0.6f) < 0.001f, "faster in it: what is missing of a whole one");
        CHECK(vr_blade_wounds(&blade, 5, 1, 0) == 0, "and no more");
        CHECK(vr_blade_wounds(&blade, 6, 1, 0) == 1, "another body has its own");
        move(0, 0, 0, 0.1f, 90, 0.6f);
        CHECK(vr_blade_wounds(&blade, 5, 1, 0) == 0, "still in it");
        move(0, 0, 0, 0.2f, 90, 0.6f);
        CHECK(vr_blade_wounds(&blade, 5, 1, 0) == 1, "out of it and in again: a second");
    }
    CASE("whole")
    {
        CHECK(vr_blade_wounds(&blade, 5, 0.9f, 1) == 0, "another's client: no part of a blow");
        CHECK(vr_blade_wounds(&blade, 5, 1, 1) == 1, "a whole one alone, and all of it");
    }
    CASE("many")
    {
        for (n = 0; n < 40; n++)
        {
            CHECK(vr_blade_wounds(&blade, 100 + n, 1, 0) == 1, "more bodies than are kept (%d)", n);
            move(0, 0, 0, 0.001f, 90, 0.6f);
        }
        CHECK(vr_blade_wounds(&blade, 139, 1, 0) == 0, "the last is still known");
        CHECK(vr_blade_wounds(&blade, 134, 1, 0) == 0, "and those before it");
    }
    CASE("heard")
    {
        move(0, 0, 0, 1, 90, 0.6f);
        CHECK(blade.heard < 0.01f && blade.still > 0.9f, "at rest it is still (%f)", blade.heard);
        move(4, 0, -8, 0.15f, 90, 0.6f);
        CHECK(blade.heard > 6 && blade.still == 0, "a stroke is heard (%f)", blade.heard);
    }
    CASE("across")
    {
        /* a foe's middle 1.6 m ahead of the player's, the hand between them */
        static float const foe[3] = { 0, 1.2f, -1.6f }, player[3] = { 0, 1.0f, 0 };
        float where[3];
#define ACROSS(hx, hy, hz, px, py, pz) \
    vr_blade_across(foe, player, (float[3]){ hx, hy, hz }, (float[3]){ px, py, pz }, where)

        CHECK(ACROSS(0.4f, 1.1f, -0.5f, -0.6f, 1.2f, -0.5f), "held level across it");
        CHECK(fabsf(where[0]) < 0.05f && fabsf(where[2] + 0.5f) < 0.05f, "met where they cross (%f %f)", where[0], where[2]);
        CHECK(ACROSS(0.2f, 0.7f, -0.5f, 0.2f, 1.7f, -0.6f), "and upright, a little to the side");
        CHECK(!ACROSS(0.25f, 1.0f, -0.4f, -0.15f, 1.15f, -1.3f), "pointed at the foe it guards nothing");
        CHECK(!ACROSS(0.8f, 0.7f, -0.5f, 0.8f, 1.7f, -0.5f), "nor held out to the side");
        CHECK(!ACROSS(0.6f, 1.1f, -0.5f, 1.6f, 1.1f, -0.5f), "nor pointed away from it");
        CHECK(!ACROSS(0.4f, 1.1f, 0.4f, -0.6f, 1.1f, 0.4f), "nor behind the player");
        CHECK(!vr_blade_across(foe, foe, player, where, where), "nor with no way at all");
    }
    return 0;
}
