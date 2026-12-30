/* the run by the arms' swing (port/linux/src/vr_run.c) */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

static struct vr_run run;
static float now, began;
static int seed = 7;
static float const ahead[2] = { 0, 1 }, side[2] = { 1, 0 }, none[2] = { 0, 0 };

static float noise(void)
{
    seed = (seed * 1103515245 + 12345) & 0x7fffffff;
    return ((float)(seed >> 16 & 0x3ff) / 1023.0f - 0.5f) * 0.004f;
}

/* a swing of `way` metres from end to end, `hertz` whole swings a second */
static float swings(int kind, float way, float hertz, float const stick[2], float seconds, float rate)
{
    float start = now, most = 0;

    while (now < start + seconds)
    {
        float scale = vr_run_update(&run, kind, -0.5f * way * cosf((now - start) * hertz * 6.2832f) + noise(), stick,
            1.0f / rate);

        if (scale > 1.0f && !(began > 0))
            began = now - start;
        most = scale > most ? scale : most;
        now += 1.0f / rate;
    }
    return most;
}

static void begin(void)
{
    memset(&run, 0, sizeof(run));
    now = began = 0;
    swings(VR_RUN_ONE, 0, 1, ahead, 1.0f, 90);
}

int main(int argc, char **argv)
{
    static float const rates[3] = { 72, 90, 120 };
    char const *case_name = argc > 1 ? argv[1] : "";
    float slow, fast, last;
    int index;

    CASE("arm") for (index = 0; index < 3; index++)
    {
        begin();
        fast = swings(VR_RUN_ONE, 0.25f, 1.5f, ahead, 3, rates[index]);
        CHECK(fast > VR_RUN_FASTEST, "a run's pace gives all of it (%f)", fast);
        CHECK(run.scale > 1.31f, "and goes on (%f)", run.scale);
        CHECK(began > 0.3f && began < 0.85f, "soon (%f s)", began);
        last = 1.0f;
        began = 0;
        swings(VR_RUN_ONE, 0, 1, ahead, 2.2f, rates[index]);
        CHECK(run.scale == 1.0f, "the arms still, it is over (%f)", run.scale);
    }
    CASE("sprint") for (index = 0; index < 3; index++)
    {
        float step = 0, was, start;

        begin();
        fast = swings(VR_RUN_ONE, 0.25f, 1.5f, ahead, 1.3333f, rates[index]);
        CHECK(fast < VR_RUN_FASTEST + 0.01f, "at first the run's (%f)", fast);
        for (start = now, was = run.scale; now < start + 5; was = run.scale)
        {
            swings(VR_RUN_ONE, 0.25f, 1.5f, ahead, 0.6666f, rates[index]);
            CHECK(run.scale >= was - 1e-4f, "it only gathers (%f after %f)", run.scale, was);
            step = run.scale - was > step ? run.scale - was : step;
        }
        CHECK(fabsf(run.scale - VR_RUN_SPRINT) < 1e-3f, "going on, all of the sprint (%f)", run.scale);
        CHECK(step < 0.30f, "with no leap (%f in 0.67 s)", step);
        swings(VR_RUN_ONE, 0.25f, 1.5f, none, 0.3f, rates[index]);
        CHECK(run.scale > 1.2f, "let go, it fades (%f)", run.scale);
        swings(VR_RUN_ONE, 0.25f, 1.5f, none, 1.5f, rates[index]);
        CHECK(run.scale == 1.0f, "to nothing (%f)", run.scale);
        swings(VR_RUN_ONE, 0.25f, 1.5f, ahead, 1.0f, rates[index]);
        CHECK(run.scale < VR_RUN_FASTEST + 0.01f, "and gathers anew (%f)", run.scale);
    }
    CASE("pace")
    {
        begin();
        slow = swings(VR_RUN_ONE, 0.25f, 1.05f, ahead, 6, 90);
        CHECK(slow > 1.10f && slow < 1.22f, "a slow swing, some of it (%f)", slow);
        begin();
        CHECK(swings(VR_RUN_ONE, 0.25f, 0.6f, ahead, 4, 90) == 1.0f, "a walk's none");
        begin();
        CHECK(swings(VR_RUN_ONE, 0.18f, 3.1f, ahead, 4, 90) > 1.3f, "all out: all of it");
        begin();
        CHECK(swings(VR_RUN_ONE, 0.25f, 4.0f, ahead, 4, 90) == 1.0f, "nor a shake's");
    }
    CASE("both")
    {
        begin();
        fast = swings(VR_RUN_BOTH, 0.14f, 1.5f, ahead, 3, 90);
        CHECK(fast > 1.3f, "the weapon from side to side (%f)", fast);
        begin();
        CHECK(swings(VR_RUN_BOTH, 0.08f, 1.5f, ahead, 3, 90) == 1.0f, "not as it sways in aim");
        begin();
        CHECK(swings(VR_RUN_ONE, 0.12f, 1.5f, ahead, 3, 90) == 1.0f, "nor a hand as it bobs");
    }
    CASE("stick")
    {
        static float const half[2] = { 0, 0.7f }, slant[2] = { 0.65f, 0.65f }, wide[2] = { 0.8f, 0.55f };

        begin();
        CHECK(swings(VR_RUN_ONE, 0.25f, 1.5f, none, 3, 90) == 1.0f, "no stick, no run");
        CHECK(swings(VR_RUN_ONE, 0.25f, 1.5f, side, 3, 90) == 1.0f, "nor to the side");
        CHECK(swings(VR_RUN_ONE, 0.25f, 1.5f, half, 3, 90) == 1.0f, "nor with it half pushed");
        CHECK(swings(VR_RUN_ONE, 0.25f, 1.5f, ahead, 3, 90) > 1.3f, "ahead");
        swings(VR_RUN_ONE, 0.25f, 1.5f, half, 2, 90);
        CHECK(run.scale > 1.3f, "once begun, a little back (%f)", run.scale);
        swings(VR_RUN_ONE, 0.25f, 1.5f, slant, 2, 90);
        CHECK(run.scale > 1.3f, "or aslant (%f)", run.scale);
        swings(VR_RUN_ONE, 0.25f, 1.5f, wide, 2, 90);
        CHECK(run.scale > 1.0f, "or wider (%f)", run.scale);
        swings(VR_RUN_ONE, 0.25f, 1.5f, side, 2, 90);
        CHECK(run.scale == 1.0f, "not to the side (%f)", run.scale);
    }
    CASE("stop")
    {
        begin();
        swings(VR_RUN_ONE, 0.25f, 1.5f, ahead, 2, 90);
        last = run.scale;
        vr_run_stop(&run);
        vr_run_update(&run, VR_RUN_ONE, 0, ahead, 1.0f / 90);
        CHECK(!run.running && run.scale < last && run.scale > 1.25f, "a shot ends it, and it eases (%f)", run.scale);
        swings(VR_RUN_NONE, 0.25f, 1.5f, ahead, 1.6f, 90);
        CHECK(run.scale == 1.0f, "no hand for it, none (%f)", run.scale);
    }
    return 0;
}
