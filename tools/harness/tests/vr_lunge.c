/* the energy sword's lunge (port/linux/src/vr_lunge.c): what asks for one, how it goes and what ends it */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

#define FRAME (1.0f / 90.0f)

/* the floor ahead (vr_sword_floor, port/linux/game/vr_sword.c): level as far as `ends`, then lower by `step` */
struct biped_physics { real_point3d position; float width; long biped_index; };
struct collision_result { int unused; };
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define VR_SWORD_METRE (1.0f / 3.048f)
#define VR_SWORD_LEVEL 1.3f
#define VR_SWORD_FLOOR_STEP 0.25f
#define VR_SWORD_FLOOR_UNDER 0.9f
#define _collision_test_for_bipeds_living_flags 0
static float ends, step;
static void point_from_line3d(real_point3d const *p, real_vector3d const *d, float t, real_point3d *o)
{
    o->x = p->x + d->i * t, o->y = p->y + d->j * t, o->z = p->z + d->k * t;
}
static void set_real_vector3d(real_vector3d *v, float i, float j, float k) { v->i = i, v->j = j, v->k = k; }
static int collision_test_vector(unsigned long flags, real_point3d const *from, real_vector3d const *ray, long but,
    struct collision_result *collision)
{
    float floor = from->x > ends ? -step : 0;

    (void)flags, (void)but, (void)collision;
    CHECK(from->z > 0 && ray->i == 0 && ray->j == 0, "looked for from over it, straight down");
    return from->z + ray->k <= floor;
}
#include "floor.inc"

static struct vr_lunge_hand hand;

static struct vr_lunge_press press;
static int lights, darkens, out;

/* seconds of the trigger so, the blade going so fast */
static void pull(float seconds, float trigger, float speed, int busy)
{
    for (; seconds > 0; seconds -= FRAME)
        switch (vr_lunge_trigger(&press, out, trigger, speed, busy, FRAME)) {
        case VR_LUNGE_LIGHTS: lights++; out = 1; break;
        case VR_LUNGE_DARKENS: darkens++; out = 0; break;
        }
}

/* seconds of a hand with its trigger so, and so much of a blow at that speed: how often it asked (and was given) */
static int hold(float seconds, float trigger, float cut, float speed)
{
    static float const place[3] = { 0.1f, 1.2f, -0.3f };
    int asked = 0;

    for (; seconds > 0; seconds -= FRAME)
        if (vr_lunge_asked(&hand, place, trigger, cut, speed, FRAME)) {
            asked++;
            vr_lunge_given(&hand);
        }
    return asked;
}

/* a lunge over so many metres with nothing in the way: where it ended, the time, the fastest and the hardest it was sped up or braked */
static float goes(float far, float *seconds, float *fastest, float *hardest)
{
    struct vr_lunge lunge;
    float gone = 0, speed = 0;

    *fastest = *hardest = 0;
    vr_lunge_begin(&lunge, 0);
    while (lunge.on) {
        float next = vr_lunge_tick(&lunge, far - gone, speed);

        *hardest = fmaxf(*hardest, fabsf(next - speed) * 30);
        *fastest = fmaxf(*fastest, next);
        gone += next / 30;
        speed = next;
        CHECK(gone <= far + 0.001f, "past where it stops: %f of %f", gone, far);
    }
    *seconds = lunge.seconds;
    return gone;
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    float seconds, fastest, hardest, far;

    vr_lunge_given(&hand);
    hold(1, 0, 0, 0);
    CASE("asked")
    {
        CHECK(hold(0.3f, 0, 1, 4) == 0, "a stroke with no trigger moves no one");
        hold(1, 0, 0, 0);
        CHECK(hold(1, 1, 0, 0.3f) == 0, "nor does the trigger with no stroke");
        CHECK(hold(0.2f, 1, 0.5f, 2) == 1, "both do, once");
        hold(1, 0, 0, 0);
        CHECK(hold(0.1f, 1, 0, 0.3f) == 0 && hold(0.1f, 0, 0.5f, 2) == 1, "the trigger a little before");
        hold(1, 0, 0, 0);
        CHECK(hold(0.1f, 0, 0.5f, 2) == 0 && hold(0.1f, 1, 0, 0.9f) == 1, "or a little after");
        hold(1, 0, 0, 0);
        CHECK(hold(0.1f, 1, 0, 0.3f) == 0 && hold(0.3f, 0, 0, 0.3f) == 0 && hold(0.2f, 0, 0.5f, 2) == 0, "not long before");
        hold(1, 0, 0, 0);
        CHECK(hold(0.3f, 1, 0.1f, 2) == 0 && hold(0.3f, 1, 0.5f, 0.9f) == 0, "a touch, or the wrist alone, is no stroke");
    }
    CASE("press")
    {
        vr_lunge_taken(&press);
        out = 1;
        pull(0.5f, 0, 0, 0);
        pull(0.15f, 1, 0.3f, 0);
        CHECK(!darkens, "not while it is down");
        pull(0.05f, 0, 0.3f, 0);
        CHECK(!darkens, "nor at once: a stroke may come after the finger");
        pull(0.2f, 0, 0.3f, 0);
        CHECK(darkens == 1 && !lights, "a tap puts it out");
        pull(0.4f, 1, 0, 0);
        CHECK(lights == 1 && press.charge > 0.9f, "a press lights it, and held on charges it");
        pull(1, 0, 0, 0);
        CHECK(darkens == 1 && press.charge == 0, "that press is no tap as it ends");
        pull(0.1f, 1, 0, 0), pull(0.5f, 0, 0, 0), pull(0.1f, 1, 0, 0), pull(0.5f, 0, 0, 0);
        CHECK(darkens == 2 && lights == 2, "off and on by taps");
        pull(0.6f, 1, 0, 0), pull(0.5f, 0, 0, 0);
        CHECK(darkens == 2, "held for the lunge and let go of, it stays lit");
        pull(0.1f, 1, 0, 1), pull(0.5f, 0, 0, 1);
        CHECK(darkens == 2, "nor with a foe in reach");
        pull(0.1f, 1, 3, 0), pull(0.5f, 0, 0, 0);
        CHECK(darkens == 2, "nor with the arm going");
        pull(0.05f, 0, 3, 0), pull(0.1f, 1, 0, 0), pull(0.5f, 0, 0, 0);
        CHECK(darkens == 2, "nor right after a stroke");
        pull(0.1f, 1, 0, 0), pull(0.05f, 0, 0, 0), pull(0.05f, 0, 3, 0), pull(0.5f, 0, 0, 0);
        CHECK(darkens == 2, "nor with a stroke right after");
        vr_lunge_taken(&press);
        out = 0;
        pull(0.5f, 1, 0, 0);
        CHECK(lights == 2, "a trigger held as the hand takes it asks for nothing");
    }
    CASE("again")
    {
        CHECK(hold(0.5f, 1, 1, 4) == 1, "one stroke is one lunge");
        CHECK(hold(0.3f, 1, 0.1f, 1.0f) == 0 && hold(0.3f, 1, 1, 4) == 0, "though it slows a little in between");
        hold(0.1f, 1, 0, 0.2f);
        CHECK(hold(0.3f, 1, 1, 4) == 1, "at rest and struck again, another");
    }
    CASE("choice")
    {
        CHECK(vr_lunge_choice(1, 1, 3) > 0, "ahead of both");
        CHECK(vr_lunge_choice(1, 1, 1.9f) == 0 && vr_lunge_choice(1, 1, 9.1f) == 0, "in an arm's reach, or out of any");
        CHECK(vr_lunge_choice(cosf(0.6f), 1, 3) == 0 && vr_lunge_choice(cosf(0.5f), 1, 3) > 0, "looked at, within 30 degrees");
        CHECK(vr_lunge_choice(1, cosf(1.4f), 3) == 0 && vr_lunge_choice(1, cosf(1.2f), 3) > 0, "a slash points aside, not back");
        CHECK(vr_lunge_choice(1, 0.8f, 5) > vr_lunge_choice(cosf(0.4f), 1, 3), "whom one looks at first");
        CHECK(vr_lunge_choice(1, 1, 3) > vr_lunge_choice(1, 1, 5), "then the nearest");
    }
    CASE("goes")
    {
        for (far = 0.3f; far < 7.8f; far += 0.13f) {
            float at = goes(far, &seconds, &fastest, &hardest);

            CHECK(fabsf(at - far) < 0.06f, "it stops %f of %f", at, far);
            CHECK(fastest <= 18.0f && hardest <= 150.0f, "no faster, no harder: %f, %f", fastest, hardest);
            CHECK(seconds < 0.75f, "short: %f", seconds);
        }
        CHECK(fastest > 17.9f, "the long ones as fast as it goes: %f", fastest);
    }
    CASE("edge")
    {
        /* (a body 0.2 wide, its feet on the floor) */
        struct biped_physics body = { { 0, 0, 0.2f }, 0.2f, 1 };
        real_vector3d way = { 1, 0, 0 };
        float room;

        ends = 100;
        CHECK(vr_sword_floor(&body, &way, 1.2f) == 1.2f, "a floor all the way");
        ends = 0.8f, step = 5;
        room = vr_sword_floor(&body, &way, 1.2f);
        CHECK(room > 0.4f && room + body.width <= ends, "it stops with the whole body on it: %f", room);
        CHECK(vr_sword_floor(&body, &way, 0.3f) == 0.3f, "an edge past where it stops is nothing to it");
        ends = 0.1f;
        CHECK(vr_sword_floor(&body, &way, 1.2f) == 0, "at the edge already, it does not go");
        ends = 0.8f, step = 0.2f;
        CHECK(vr_sword_floor(&body, &way, 1.2f) == 1.2f, "a step is no edge");
    }
    CASE("held")
    {
        struct vr_lunge lunge;
        int ticks = 0;

        vr_lunge_begin(&lunge, 0);
        while (lunge.on && ticks < 60) {
            vr_lunge_tick(&lunge, 4, 0);
            ticks++;
        }
        CHECK(ticks == 3, "a wall stops it in %d ticks", ticks);
        vr_lunge_begin(&lunge, 0);
        for (ticks = 0; lunge.on && ticks < 60; ticks++)
            vr_lunge_tick(&lunge, 4, 10);
        CHECK(ticks == 27 || ticks == 28, "a foe that runs away is not followed for long (%d)", ticks);
        CHECK(vr_lunge_tick(&lunge, 4, 10) == 0, "over, it moves no one");
    }
    CASE("back")
    {
        struct vr_lunge lunge;

        vr_lunge_begin(&lunge, 0);
        CHECK(!vr_lunge_drawn_back(&lunge, 0.4f, 3, 3), "the stroke goes on");
        CHECK(!vr_lunge_drawn_back(&lunge, 0.05f, -4, 4), "the arm comes back from it, as an arm does");
        CHECK(!vr_lunge_drawn_back(&lunge, -0.1f, -0.4f, 0.4f), "let down slowly");
        CHECK(!vr_lunge_drawn_back(&lunge, -0.1f, -2, 4), "a slash goes round");
        CHECK(lunge.on && vr_lunge_drawn_back(&lunge, -0.1f, -2, 2) && !lunge.on, "drawn back behind its start, it ends");
        CHECK(!vr_lunge_drawn_back(&lunge, -0.2f, -2, 2), "once");
        hold(0.1f, 0, 0, 0.3f);
        CHECK(hand.from[1] == 1.2f, "its start is where it last lay");
        {
            float const away[3] = { 0, 1.2f, -0.8f };

            vr_lunge_asked(&hand, away, 0, 1, 3, FRAME);
            CHECK(hand.from[2] == -0.3f, "and not where the stroke has it");
        }
    }
    return 0;
}
