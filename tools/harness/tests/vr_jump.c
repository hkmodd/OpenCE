/* a real jump told from its push (port/linux/src/vr_jump.c), on made-up paths of the head */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

#define GRAVITY 9.8f
#define RUNS 40

static float rate, lift;
static int jumps, seed, running;
static float first, now;
static struct vr_jump jump;

/* a millimetre of noise either way */
static float noise(void)
{
    seed = (seed * 1103515245 + 12345) & 0x7fffffff;
    return ((float)(seed >> 16 & 0x3ff) / 1023.0f - 0.5f) * 0.002f;
}

static void at(float over)
{
    if (vr_jump_update(&jump, over + lift + noise(), running, 1.0f / rate) && !jumps++)
        first = now;
    now += 1.0f / rate;
}

static void stay(float over, float seconds)
{
    float end = now + seconds;

    while (now < end)
        at(over);
}

/* from one height to another and still at both, the smoothest way */
static void go(float from, float to, float seconds)
{
    float start = now;

    while (now < start + seconds)
    {
        float t = (now - start) / seconds;

        at(from + (to - from) * t * t * t * (10.0f + t * (6.0f * t - 15.0f)));
    }
}

/* from a crouch `depth` deep, pushed evenly to leave the floor at `speed` 5 cm over standing (on the toes), the flight,
   and the knees given again */
static float spring(float depth, float speed)
{
    float push = 2.0f * (depth + 0.05f) / speed, air = 2.0f * speed / GRAVITY, start, left;

    for (start = now; now < start + push;)
        at(-depth + 0.5f * speed / push * (now - start) * (now - start));
    left = start + push;
    while (now < left + air)
        at(0.05f + speed * (now - left) - 0.5f * GRAVITY * (now - left) * (now - left));
    go(0.05f, -0.15f, 0.15f);
    go(-0.15f, 0, 0.35f);
    return left;
}

/* the knees given first */
static float leap(float depth, float speed)
{
    go(0, -depth, 0.3f);
    return spring(depth, speed);
}

static void begin(int run)
{
    static float const rates[3] = { 72.0f, 90.0f, 120.0f };

    memset(&jump, 0, sizeof(jump));
    rate = rates[run % 3];
    seed = 1000 + run * 77;
    jumps = running = 0;
    now = 0;
    stay(0, 0.8f + (float)run * 0.0013f);
}

int main(int argc, char **argv)
{
    static float const speeds[4] = { 1.0f, 1.4f, 2.0f, 2.6f };
    char const *case_name = argc > 1 ? argv[1] : "";
    float left, low;
    int run, index, count;

    for (run = 0; run < RUNS; run++)
    {
        CASE("jumps") for (index = 0; index < 4; index++)
        {
            begin(run);
            left = leap(0.12f + 0.05f * index, speeds[index]);
            stay(0, 1.0f);
            CHECK(jumps == 1, "a jump at %.1f m/s, %.0f Hz: %d", speeds[index], rate, jumps);
            CHECK(first < left + 0.005f && first > left - 0.2f, "told as the feet leave (%.0f ms)", (first - left) * 1000);
        }
        CASE("crouched")
        {
            begin(run);
            go(0, -0.4f, 0.4f);
            stay(-0.4f, 1.0f);
            left = spring(0.4f, 2.4f);
            stay(0, 1.0f);
            CHECK(jumps == 1, "a jump out of a crouch (%d)", jumps);
            CHECK(first < left + 0.005f && first > left - 0.2f, "as the feet leave (%.0f ms)", (first - left) * 1000);
        }
        CASE("dip")
        {
            begin(run);
            go(0, -0.15f, 0.22f);
            go(-0.15f, 0, 0.2f);
            stay(0, 1.0f);
            CHECK(jumps == 1, "the knees given and straightened quickly (%d)", jumps);
        }
        CASE("slouch")
        {
            begin(run);
            go(0, -0.06f, 1.0f);
            stay(-0.06f, 1.0f);
            go(-0.06f, -0.21f, 0.22f);
            go(-0.21f, -0.06f, 0.2f);
            stay(-0.06f, 1.0f);
            CHECK(jumps == 1, "who rests lower does it from there (%d)", jumps);
        }
        CASE("again")
        {
            begin(run);
            for (count = 0; count < 3; count++)
            {
                go(0, -0.15f, 0.22f);
                go(-0.15f, 0, 0.2f);
                stay(0, 0.6f);
            }
            CHECK(jumps == 3, "three small ones, a rest between them (%d)", jumps);
        }
        CASE("crouch") for (low = 0.2f; low < 0.75f; low += 0.1f)
        {
            begin(run);
            go(0, -low, 0.4f);
            stay(-low, 1.0f);
            go(-low, 0, low < 0.35f ? 0.4f : 0.55f);
            stay(0, 1.0f);
            CHECK(jumps == 0, "standing up from %.0f cm (%d)", low * 100, jumps);
        }
        CASE("cover")
        {
            begin(run);
            for (count = 0; count < 4; count++)
            {
                go(0, -0.4f, 0.28f);
                go(-0.4f, 0, 0.4f);
                stay(0, 0.5f);
            }
            CHECK(jumps == 0, "down behind cover and up again (%d)", jumps);
        }
        CASE("toes")
        {
            begin(run);
            go(0, 0.08f, 0.25f);
            stay(0.08f, 0.5f);
            go(0.08f, 0, 0.25f);
            stay(0, 0.5f);
            CHECK(jumps == 0, "the toes (%d)", jumps);
        }
        CASE("jog")
        {
            float start;

            begin(run);
            for (start = now; now < start + 6.0f;)
                at(0.04f * sinf((now - start) * 2.8f * 6.2832f) - 0.02f);
            CHECK(jumps == 0, "running in place (%d)", jumps);
        }
        CASE("run")
        {
            float start;

            begin(run);
            running = 1;
            for (start = now; now < start + 6.0f;)
                at(0.065f * sinf((now - start) * 2.8f * 6.2832f) - 0.05f);
            CHECK(jumps == 0, "running in place, the arms at it too (%d)", jumps);
            left = leap(0.2f, 2.0f);
            CHECK(jumps == 1 && first < left + 0.03f, "a jump out of the run is one (%d)", jumps);
        }
        CASE("tracking")
        {
            begin(run);
            for (count = 0; count < 6; count++)
                stay(count & 1 ? 0.0f : 0.2f, 0.4f);
            CHECK(jumps == 0, "the tracking's own jumps (%d)", jumps);
        }
        CASE("first")
        {
            begin(run);
            memset(&jump, 0, sizeof(jump));
            go(-0.3f, 0.2f, 0.4f);
            CHECK(jumps == 0, "none in the first half second (%d)", jumps);
        }
    }
    CASE("nod")
    {
        /* the head turned 60 degrees down about the neck: the eyes sink, the height does not */
        float s = sinf(-0.5236f), c = cosf(-0.5236f), level[4] = { 0, 0, 0, 1 }, down[4] = { 0, 0, 0, 1 };
        float place[3] = { 0, 1.7f, 0 };

        down[0] = s;
        down[3] = c;
        CHECK(fabsf(vr_jump_height(place, level) - 1.7f) < 1e-4f, "level, the head's own");
        place[1] = 1.7f - 0.10f * (1.0f - cosf(1.0472f)) - 0.08f * sinf(1.0472f);
        CHECK(fabsf(vr_jump_height(place, down) - 1.7f) < 1e-3f, "nodding, the same (%f)", vr_jump_height(place, down));
    }
    return 0;
}
