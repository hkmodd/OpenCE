/* a closed fist's punch (port/linux/src/vr_fist.c) */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

static struct vr_fist fist;
static int landed;
static float at, hardest;

/* a thrust `far` metres out and back, `fastest` in its middle (metres a
second), in reach from `reach` metres on: how often it lands */
static int thrust(int closed, float fastest, float far, float reach, float rate)
{
    float seconds = 3.14159f * 0.5f * far / fastest, t, gone = 0;
    int count = 0, back;

    for (back = 0; back < 2; back++)
    {
        for (t = 0; t < seconds; t += 1.0f / rate)
        {
            float speed = fastest * sinf(3.14159f * t / seconds) * (back ? -1.0f : 1.0f), moving[3] = { 0, 0, -speed };

            gone += speed / rate;
            if (vr_fist_update(&fist, closed, moving, back, gone >= reach, 2.0f, 1.0f / rate))
            {
                count++;
                at = gone;
                hardest = -fist.peak[2];
            }
        }
    }
    landed += count;
    return count;
}

static void rest(int closed, float seconds, float rate)
{
    static float const still[3] = { 0, 0, 0 };
    float t;

    for (t = 0; t < seconds; t += 1.0f / rate)
        landed += vr_fist_update(&fist, closed, still, 0, 1, 2.0f, 1.0f / rate);
}

int main(int argc, char **argv)
{
    static float const rates[4] = { 72, 90, 120, 144 };
    char const *case_name = argc > 1 ? argv[1] : "";
    int index, n;

    CASE("lands") for (index = 0; index < 4; index++)
    {
        memset(&fist, 0, sizeof(fist));
        rest(1, 0.3f, rates[index]);
        CHECK(landed == 0, "a still fist strikes nothing");
        CHECK(thrust(1, 5.0f, 0.5f, 0.2f, rates[index]) == 1, "a thrust lands once");
        CHECK(hardest > 4.4f && hardest < 5.05f, "as hard as at its fastest (%f)", hardest);
        CHECK(at < 0.45f, "while it goes out (%f m)", at);
        CHECK(thrust(1, 1.6f, 0.4f, 0.1f, rates[index]) == 0, "a slow one is none");
        CHECK(thrust(1, 5.0f, 0.5f, 0.6f, rates[index]) == 0, "nor one out of reach");
        landed = 0;
        memset(&fist, 0, sizeof(fist));
        rest(1, 0.3f, rates[index]);
        for (n = 0; n < (int)(0.5f * rates[index]); n++)
        {
            float moving[3] = { 0, 0, -5.0f };

            landed += vr_fist_update(&fist, 1, moving, 0, 1, 2.0f, 1.0f / rates[index]);
        }
        CHECK(landed == 1, "one that pushes on is one (%d)", landed);
        landed = 0;
    }
    CASE("late")
    {
        /* what it goes for comes in reach as the arm is all but out */
        rest(1, 0.3f, 90);
        CHECK(thrust(1, 5.0f, 0.5f, 0.47f, 90) == 1, "it lands at the end of the arm");
        CHECK(hardest > 3.0f, "as hard as it was (%f)", hardest);
    }
    CASE("open")
    {
        CHECK(thrust(0, 5.0f, 0.5f, 0.2f, 90) == 0, "an open hand is no fist");
        CHECK(fist.closed == 0, "nothing of it stays");
        rest(1, 0.3f, 90);
        CHECK(thrust(1, 5.0f, 0.5f, 0.2f, 90) == 1, "closed, it is");
    }
    CASE("again")
    {
        rest(1, 0.3f, 90);
        for (n = 0; n < 5; n++)
            thrust(1, 6.0f, 0.45f, 0.2f, 90);
        CHECK(landed == 5, "each of a run of blows lands, with no wait (%d)", landed);
    }
    CASE("leap")
    {
        float moving[3] = { 0, 0, -40.0f };

        rest(1, 0.3f, 90);
        landed += vr_fist_update(&fist, 1, moving, 0, 1, 2.0f, 1.0f / 90);
        rest(1, 0.3f, 90);
        CHECK(landed == 0, "a jump of the tracking's is no blow");
    }
    CASE("throw")
    {
        float ahead[3] = { 6.5f, 0, 0 }, up[3] = { 3, 0, 5 }, down[3] = { 3, 0, -5 }, a[3], b[3], c[3];

        CHECK(vr_fist_strength(1.0f) == 0 && vr_fist_strength(9.0f) == 1 && vr_fist_strength(4.0f) > 0.3f, "by its speed");
        CHECK(vr_fist_damage(0) < 1 && vr_fist_damage(1) > 2, "it hurts so");
        CHECK(vr_fist_on_player(0.8f) == 0.8f && vr_fist_on_player(vr_fist_damage(1)) == 1.5f, "and a player no more than so");
        vr_fist_throw(ahead, 1, 0.9f, a);
        vr_fist_throw(ahead, 1, 0.6f, b);
        vr_fist_throw(ahead, 1, 0, c);
        CHECK(a[0] > 10 && a[2] > 5, "a grunt goes far, in the air (%f %f)", a[0], a[2]);
        CHECK(b[0] < 0.6f * a[0], "an elite less than by its weight (%f)", b[0]);
        CHECK(c[0] == 0 && c[2] == 0, "what does not move, not");
        vr_fist_throw(ahead, 0.1f, 0.9f, b);
        CHECK(b[2] / b[0] < 0.6f * a[2] / a[0], "a soft one along the ground");
        vr_fist_throw(up, 1, 0.9f, b);
        vr_fist_throw(down, 1, 0.9f, c);
        CHECK(b[2] > 1.4f * a[2], "an uppercut up (%f)", b[2]);
        CHECK(c[2] > 0, "and one down not into the ground (%f)", c[2]);
    }
    return 0;
}
