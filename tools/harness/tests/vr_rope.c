/* the grappling hook's rope and its hand (port/linux/src/vr_rope.c,
vr_hook_hand.c) */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

#define METRE VR_ROPE_METRE
#define SPEED VR_ROPE_SPEED

static struct vr_rope rope;
static float place[3], velocity[3];

static float length3(float const v[3])
{
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

static float away(void)
{
    float to[3] = { rope.anchor[0] - place[0], rope.anchor[1] - place[1], rope.anchor[2] - place[2] };

    return length3(to);
}

/* a free tick, its own means the gravity alone */
static void tick(int count)
{
    int axis;

    velocity[2] -= VR_ROPE_GRAVITY;
    vr_rope_tick(&rope, count, place, velocity, 0);
    for (axis = 0; axis < 3; axis++)
        place[axis] += velocity[axis];
}

/* hung from the origin on `metres` of rope, `degrees` from straight down */
static void hang(float metres, float degrees)
{
    memset(&rope, 0, sizeof(rope));
    memset(velocity, 0, sizeof(velocity));
    rope.length = metres * METRE;
    place[0] = rope.length * sinf(degrees * 0.0174533f);
    place[1] = 0;
    place[2] = -rope.length * cosf(degrees * 0.0174533f);
}

/* the most speed by height a swing had, from first to last tick */
static float highest(int first, int last)
{
    float most = -1e9f;
    int now;

    for (now = first; now < last; now++)
    {
        tick(1);
        if (place[2] > most)
            most = place[2];
    }
    return most;
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    int index, axis;

    CASE("swing")
    {
        static float const ropes[4] = { 4, 6, 10, 20 };

        for (index = 0; index < 4; index++)
        {
            float began, after, kept;

            hang(ropes[index], 60);
            began = place[2] + rope.length;
            highest(0, 180);
            after = highest(180, 180 + 200) + rope.length;
            kept = after / began;
            CHECK(kept > 0.97f && kept < 1.02f, "%.0f m: %.3f of the height after 6 s", ropes[index], kept);
            CHECK(fabsf(away() - rope.length) < 0.02f * rope.length, "on its rope (%f of %f)", away(), rope.length);
        }
    }
    CASE("settle")
    {
        float fastest = 0;

        hang(8, 14);
        highest(0, 900);
        for (index = 0; index < 180; index++)
        {
            tick(1);
            if (length3(velocity) > fastest)
                fastest = length3(velocity);
        }
        CHECK(fastest < 0.15f * SPEED, "a small swing dies down (%f m/s)", fastest / SPEED);
        CHECK(fabsf(place[2] + rope.length) < 0.01f, "straight down (%f)", place[2]);
    }
    CASE("top")
    {
        /* it stays at no height, from any */
        for (index = 5; index < 90; index += 5)
        {
            int now, still = 0;

            hang(8, (float)index);
            for (now = 0; now < 300; now++)
            {
                float was = place[2];

                tick(1);
                still = place[2] == was && place[2] > -rope.length * 0.999f ? still + 1 : 0;
                CHECK(still < 3, "%d degrees: it hangs at %f", index, place[2]);
            }
        }
    }
    CASE("catch")
    {
        float fastest = 0, last;

        /* falling at 25 m/s under the anchor */
        hang(10, 2);
        velocity[2] = -25 * SPEED;
        for (index = 0; index < 60; index++)
        {
            last = velocity[2];
            tick(1);
            if (velocity[2] - last > fastest)
                fastest = velocity[2] - last;
        }
        CHECK(fastest / SPEED * 30 < 65, "it stops no harder than this (%.0f m/s2)", fastest / SPEED * 30);
        CHECK(length3(velocity) < 3 * SPEED, "but it stops (%f)", length3(velocity) / SPEED);
        CHECK(rope.length > 14 * METRE && rope.length < 18 * METRE, "having slipped (%f m)", rope.length / METRE);
    }
    CASE("reel")
    {
        float fastest = 0, arrived = 0;

        /* on the floor, 15 m aside and 12 m under */
        memset(&rope, 0, sizeof(rope));
        memset(velocity, 0, sizeof(velocity));
        place[0] = -15 * METRE;
        place[1] = 0;
        place[2] = -12 * METRE;
        rope.length = away();
        rope.reel = 1;
        for (index = 0; index < 90; index++)
        {
            tick(1);
            if (length3(velocity) > fastest)
                fastest = length3(velocity);
            if (!(arrived > 0) && away() < VR_ROPE_HOLD * 1.15f)
                arrived = index / 30.0f;
        }
        CHECK(fastest > 18 * SPEED && fastest < 23.5f * SPEED, "fast (%f m/s)", fastest / SPEED);
        CHECK(arrived > 0.8f && arrived < 1.8f, "and soon there (%f s)", arrived);
        CHECK(fabsf(away() - VR_ROPE_HOLD) < 0.1f * METRE, "held before it (%f m)", away() / METRE);
        CHECK(length3(velocity) < 2.5f * SPEED, "still (%f m/s)", length3(velocity) / SPEED);
    }
    CASE("wall")
    {
        float went = 0, before[3];

        /* a corner 0.6 m behind a wall that the body, 1.3 m along it, is drawn
        against, and past which the rope goes on: it comes along the wall and
        stays (it rocked to and fro there, 3 m and more in all) */
        memset(&rope, 0, sizeof(rope));
        memset(velocity, 0, sizeof(velocity));
        place[0] = -0.6f * METRE;
        place[1] = 1.3f * METRE;
        place[2] = 0;
        rope.length = away();
        rope.reel = rope.bent = 1;
        rope.round[0] = 0.3f * METRE;
        for (index = 0; index < 90; index++)
        {
            memcpy(before, place, sizeof(before));
            tick(1);
            if (place[0] > -0.6f * METRE)
            {
                place[0] = -0.6f * METRE;
                velocity[0] = 0;
            }
            if (place[2] < 0)
                place[2] = velocity[2] = 0;
            went += sqrtf((place[0] - before[0]) * (place[0] - before[0]) + (place[1] - before[1]) * (place[1] - before[1]));
        }
        CHECK(fabsf(place[1]) < 0.15f * METRE, "beside the corner (%f m)", place[1] / METRE);
        CHECK(went < 1.6f * METRE, "without rocking (%f m)", went / METRE);

        /* up a wall it goes as fast as ever */
        memset(&rope, 0, sizeof(rope));
        memset(velocity, 0, sizeof(velocity));
        place[0] = -0.6f * METRE;
        place[1] = 0;
        place[2] = -25 * METRE;
        rope.length = away();
        rope.reel = 1;
        for (index = 0; index < 30; index++)
        {
            tick(1);
            if (place[0] > -0.6f * METRE)
            {
                place[0] = -0.6f * METRE;
                velocity[0] = 0;
            }
        }
        CHECK(velocity[2] > 18 * SPEED, "up a wall (%f m/s)", velocity[2] / SPEED);

        /* and nothing in its way, it is not slowed as it goes round a corner */
        memset(&rope, 0, sizeof(rope));
        memset(velocity, 0, sizeof(velocity));
        place[0] = -10 * METRE;
        place[1] = place[2] = 0;
        velocity[1] = 10 * SPEED;
        rope.length = away();
        rope.reel = rope.bent = 1;
        for (index = 0; index < 4; index++)
            tick(1);
        CHECK(velocity[1] > 9.4f * SPEED, "it flies on (%f m/s)", velocity[1] / SPEED);
    }
    CASE("free")
    {
        float before[3], after[3];

        /* let go of at speed, toward the anchor: nothing is taken */
        hang(20, 80);
        velocity[0] = -15 * SPEED;
        velocity[2] = 10 * SPEED;
        memcpy(before, velocity, sizeof(before));
        before[2] -= VR_ROPE_GRAVITY;
        velocity[2] -= VR_ROPE_GRAVITY;
        vr_rope_tick(&rope, 0, place, velocity, 0);
        CHECK(!memcmp(before, velocity, sizeof(before)), "no rope, nothing");
        rope.length = away() + 1;
        vr_rope_tick(&rope, 1, place, velocity, 0);
        memcpy(after, velocity, sizeof(after));
        for (axis = 0; axis < 3; axis++)
            CHECK(fabsf(after[axis] - before[axis]) < 1e-6f, "a slack one, nothing");
        CHECK(!rope.taut && rope.load == 0, "slack");
    }
    CASE("shorter")
    {
        float began, now;

        /* the arm draws the rope in at the bottom of the swing: faster */
        hang(10, 60);
        while (velocity[2] <= 0)
            tick(1);
        began = length3(velocity);
        for (index = 0; index < 8; index++)
        {
            rope.take = 0.25f * METRE;
            tick(1);
        }
        now = length3(velocity);
        CHECK(fabsf(rope.length - 8 * METRE) < 0.01f, "2 m shorter (%f)", rope.length / METRE);
        CHECK(now > began * 1.08f && now < began * 1.5f, "and faster (%f to %f m/s)", began / SPEED, now / SPEED);
        rope.take = 100;
        tick(1);
        CHECK(rope.length > 7 * METRE, "no faster than an arm (%f m)", rope.length / METRE);
    }
    CASE("loose")
    {
        /* flying at the anchor with rope to spare: the spool takes it in,
        4 m in a second, and none on the ground */
        hang(10, 45);
        rope.length = 16 * METRE;
        velocity[2] = 12 * SPEED;
        for (index = 0; index < 30; index++)
            tick(1);
        CHECK(fabsf(rope.length - 12 * METRE) < 0.05f * METRE, "12 m left of 16 (%f)", rope.length / METRE);
        for (index = 0; index < 600; index++)
        {
            tick(1);
            CHECK(rope.length > 2.99f * METRE, "never under 3 m (%f)", rope.length / METRE);
            CHECK(rope.length > away() - 0.05f * METRE, "never shorter than its way (%f, %f)", rope.length / METRE,
                away() / METRE);
        }
        hang(10, 0);
        rope.length = 16 * METRE;
        memset(velocity, 0, sizeof(velocity));
        for (index = 0; index < 30; index++)
            vr_rope_tick(&rope, 1, place, velocity, 1);
        CHECK(rope.length == 16 * METRE, "not on the ground (%f)", rope.length / METRE);
    }
    CASE("carried")
    {
        /* under an anchor that flies on at 12 m/s, from rest: dragged along */
        hang(10, 0);
        rope.moved[1] = 12 * SPEED;
        for (index = 0; index < 600; index++)
        {
            tick(1);
            rope.anchor[1] += rope.moved[1];
        }
        CHECK(fabsf(away() - rope.length) < 0.05f * rope.length, "still on it (%f)", away() / METRE);
        /* (and with its speed at once, hanging still under it) */
        hang(10, 0);
        velocity[1] = rope.moved[1] = 12 * SPEED;
        for (index = 0; index < 300; index++)
        {
            tick(1);
            rope.anchor[1] += rope.moved[1];
        }
        CHECK(fabsf(place[1] - rope.anchor[1]) < 0.2f * METRE, "straight under it (%f m)", (place[1] - rope.anchor[1]) / METRE);
        /* (swinging under a lift that rises: as high as under a still one) */
        {
            float most = -1e9f;

            hang(8, 60);
            velocity[2] = rope.moved[2] = 4 * SPEED;
            for (index = 0; index < 380; index++)
            {
                tick(1);
                rope.anchor[2] += rope.moved[2];
                if (index >= 180 && place[2] - rope.anchor[2] > most)
                    most = place[2] - rope.anchor[2];
            }
            CHECK(fabsf((most + rope.length) / rope.length - 0.5f) < 0.03f, "%f of its rope high", most / rope.length + 1);
        }
    }
    CASE("limit")
    {
        hang(8, 80);
        velocity[2] = -60 * SPEED;
        for (index = 0; index < 60; index++)
        {
            rope.take = 1;
            tick(1);
            CHECK(length3(velocity) <= VR_ROPE_FASTEST * 1.001f, "never faster (%f m/s)", length3(velocity) / SPEED);
        }
    }
    CASE("two")
    {
        struct vr_rope pair[2];

        /* between two walls, drawn to neither: it hangs in the middle */
        memset(pair, 0, sizeof(pair));
        memset(place, 0, sizeof(place));
        memset(velocity, 0, sizeof(velocity));
        pair[0].anchor[0] = -5 * METRE;
        pair[1].anchor[0] = 5 * METRE;
        pair[0].anchor[2] = pair[1].anchor[2] = 5 * METRE;
        pair[0].length = pair[1].length = 7.2f * METRE;
        for (index = 0; index < 300; index++)
        {
            velocity[2] -= VR_ROPE_GRAVITY;
            vr_rope_tick(pair, 2, place, velocity, 0);
            for (axis = 0; axis < 3; axis++)
                place[axis] += velocity[axis];
        }
        CHECK(fabsf(place[0]) < 0.1f * METRE && place[2] < 0 && place[2] > -0.5f * METRE, "%f %f m", place[0] / METRE,
            place[2] / METRE);
    }
    CASE("vault")
    {
        static float const ledge[3] = { 1.5f * METRE, 0, 2.5f * METRE };
        float before[3], change;
        int over = 1;

        /* coming at the wall under it at 15 m/s; the wall 60 cm ahead stops what is not over it yet */
        memset(place, 0, sizeof(place));
        velocity[0] = 12 * SPEED;
        velocity[1] = 0;
        velocity[2] = 9 * SPEED;
        for (index = 0; index < 60 && over; index++)
        {
            memcpy(before, velocity, sizeof(before));
            over = vr_rope_vault(place, 0.2f, ledge, velocity);
            for (axis = 0, change = 0; axis < 3; axis++)
                change += (velocity[axis] - before[axis]) * (velocity[axis] - before[axis]);
            CHECK(!over || sqrtf(change) < 2.05f * SPEED, "no jerk (%f m/s in a tick)", sqrtf(change) / SPEED);
            if (place[2] - 0.2f + velocity[2] < ledge[2] && place[0] + velocity[0] > 0.6f * METRE)
                velocity[0] = 0.6f * METRE - place[0];
            for (axis = 0; axis < 3; axis++)
                place[axis] += velocity[axis];
        }
        CHECK(!over && index < 36, "on it, soon (%d ticks)", index);
        CHECK(fabsf(place[0] - ledge[0]) < 0.1f && place[2] - 0.2f >= ledge[2], "there (%f %f)", place[0], place[2]);
    }
    CASE("air")
    {
        static float const fast[2] = { 0.2f, 0 }, ahead[2] = { 0.075f, 0 }, back[2] = { -0.075f, 0 }, aside[2] = { 0, 0.075f };
        static float const none[2] = { 0, 0 };
        float next[2], turned, was;

        vr_rope_air(fast, none, 0.0025f, VR_ROPE_STEER, next);
        CHECK(next[0] == fast[0] && next[1] == 0, "no stick, no brake");
        vr_rope_air(fast, ahead, 0.0025f, VR_ROPE_STEER, next);
        CHECK(fabsf(next[0] - fast[0]) < 1e-6f && next[1] == 0, "ahead: no slower, no faster");
        vr_rope_air(fast, back, 0.0025f, VR_ROPE_STEER, next);
        CHECK(fabsf(fast[0] - next[0] - 0.0025f) < 1e-6f && fabsf(next[1]) < 1e-6f, "back brakes, as the game lets it (%f)", next[0]);
        vr_rope_air(fast, aside, 0.0025f, 0, next);
        CHECK(next[0] == fast[0] && fabsf(next[1] - 0.0025f) < 1e-6f, "on a rope, the game's own aside");
        vr_rope_air(none, ahead, 0.0025f, VR_ROPE_STEER, next);
        CHECK(fabsf(next[0] - 0.0025f) < 1e-6f, "from rest, the game's own");
        /* free, at 18 m/s: turned all the way aside in under two seconds, and no slower */
        memcpy(next, fast, sizeof(next));
        for (index = 0; index < 60; index++)
        {
            float now[2] = { next[0], next[1] };

            was = atan2f(now[1], now[0]);
            vr_rope_air(now, aside, 0.0025f, VR_ROPE_STEER, next);
            turned = atan2f(next[1], next[0]) - was;
            CHECK(turned > -1e-5f && turned < 0.06f, "no jerk, nor past it (%f)", turned);
            CHECK(sqrtf(next[0] * next[0] + next[1] * next[1]) > 0.1999f, "no slower (%f)", next[0]);
            CHECK(sqrtf(next[0] * next[0] + next[1] * next[1]) < 0.225f, "hardly faster (%f, %f)", next[0], next[1]);
        }
        CHECK(fabsf(next[0]) < 1e-4f, "there (%f %f)", next[0], next[1]);
    }
    CASE("play")
    {
        float play = 0, taken = 0;

        for (index = 0; index < 900; index++)
            taken += vr_rope_play(&play, index & 1 ? 0.012f : -0.012f);
        CHECK(taken == 0, "a hand that trembles draws nothing (%f)", taken);
        for (index = 0; index < 20; index++)
            taken += vr_rope_play(&play, 0.02f);
        CHECK(fabsf(taken - 0.37f) < 0.015f, "a pull draws its length but the play (%f)", taken);
        for (index = 0; index < 20; index++)
            taken += vr_rope_play(&play, -0.02f);
        CHECK(fabsf(taken - 0.37f) < 0.015f, "and going back gives nothing (%f)", taken);
    }
    CASE("hand")
    {
        struct vr_hook_hand hand;
        float const frame = 1.0f / 90;

#define FRAME(grip, trigger, free) \
    (vr_hook_hand_update(&hand, grip, was_grip, trigger, was_trigger, free, 0, ended, frame), \
        was_grip = grip, was_trigger = trigger)
        int was_grip = 0, was_trigger = 0;
        unsigned long ended = 0;

        memset(&hand, 0, sizeof(hand));
        FRAME(0, 1, 1);
        CHECK(!hand.out && !hand.shots, "the open hand's trigger is the grenade's");
        FRAME(0, 0, 1);
        FRAME(1, 1, 1);
        for (index = 0; index < 20; index++)
            FRAME(1, 1, 1);
        CHECK(!hand.out, "and a hand's that closes all at once");
        FRAME(1, 0, 1);
        CHECK(hand.ready, "closed, it aims");
        FRAME(1, 1, 1);
        CHECK(hand.out && hand.reel && hand.shots == 1 && !hand.ready, "its trigger fires, and draws");
        FRAME(1, 0, 0);
        CHECK(hand.out && !hand.reel, "let go of, it hangs, whatever comes by the hand");
        FRAME(1, 1, 0);
        CHECK(hand.out && hand.reel && hand.shots == 1, "pressed again, it draws again");
        FRAME(0, 1, 1);
        CHECK(!hand.out && !hand.reel, "the hand opens: off");
        for (index = 0; index < 20; index++)
            FRAME(1, 0, 0);
        CHECK(!hand.ready, "a hand with something in it aims nothing");
        FRAME(1, 1, 0);
        CHECK(!hand.out && hand.shots == 1, "nor fires");
        FRAME(1, 0, 1);
        for (index = 0; index < 20; index++)
            FRAME(1, 0, 1);
        FRAME(1, 1, 1);
        CHECK(hand.shots == 2, "again");
        ended++;
        FRAME(1, 1, 1);
        CHECK(!hand.out, "the game ends it");
        FRAME(1, 1, 1);
        CHECK(!hand.out && hand.shots == 2, "till the next press");
        FRAME(1, 0, 1);
        FRAME(1, 1, 1);
        CHECK(hand.shots == 3, "which fires at once");
    }
    CASE("mark")
    {
        struct vr_hook_hand hand;
        int frame;

#define MARK(count, ahead, speed, fights) \
        for (frame = 0; frame < (count); frame++) \
        { \
            vr_hook_hand_update(&hand, 1, 1, 0, 0, 1, 0, 0, 1.0f / 90.0f); \
            vr_hook_hand_mark(&hand, ahead, speed, fights, 1.0f / 90.0f); \
        }
        /* a hand that aims: whole within 0.3 s of its closing, when half an evening's shots had not been fired yet */
        memset(&hand, 0, sizeof(hand));
        MARK(11, 0.97f, 0.3f, 0);
        CHECK(hand.mark == 0.0f, "not at once (%f)", (double)hand.mark);
        MARK(16, 0.97f, 0.3f, 0);
        CHECK(hand.mark == 1.0f, "shown (%f)", (double)hand.mark);
        /* it wavers: kept; then lowered, or swung: gone in an eighth of a second, and not at a stroke */
        MARK(20, 0.78f, 1.2f, 0);
        CHECK(hand.mark == 1.0f, "kept (%f)", (double)hand.mark);
        MARK(3, 0.5f, 0.3f, 0);
        CHECK(hand.mark > 0.5f && hand.mark < 0.9f, "goes (%f)", (double)hand.mark);
        MARK(12, 0.5f, 0.3f, 0);
        CHECK(hand.mark == 0.0f && hand.ready, "gone, and the hook still shoots (%f, %d)", (double)hand.mark, hand.ready);
        /* fists: held up, both clenched; one that walks or strikes; one that points aside */
        memset(&hand, 0, sizeof(hand));
        MARK(90, 0.97f, 0.1f, 1);
        CHECK(hand.mark == 0.0f, "two fists: none (%f)", (double)hand.mark);
        MARK(90, 0.97f, 1.1f, 0);
        CHECK(hand.mark == 0.0f, "one that swings: none (%f)", (double)hand.mark);
        MARK(90, 0.8f, 0.1f, 0);
        CHECK(hand.mark == 0.0f, "one that points aside: none (%f)", (double)hand.mark);
        /* fired: none of it stays */
        MARK(40, 0.97f, 0.1f, 0);
        CHECK(hand.mark == 1.0f, "again (%f)", (double)hand.mark);
        vr_hook_hand_update(&hand, 1, 1, 1, 0, 1, 0, 0, 1.0f / 90.0f);
        vr_hook_hand_mark(&hand, 0.97f, 0.1f, 0, 1.0f / 90.0f);
        CHECK(hand.out && hand.mark == 0.0f, "fired");
        return 0;
    }
    CASE("toggle")
    {
        struct vr_hook_hand hand;

        memset(&hand, 0, sizeof(hand));
        vr_hook_hand_update(&hand, 1, 0, 0, 0, 1, 1, 0, 0.01f);
        for (index = 0; index < 20; index++)
            vr_hook_hand_update(&hand, 0, 0, 0, 0, 1, 1, 0, 0.01f);
        CHECK(hand.ready, "a press closes it");
        vr_hook_hand_update(&hand, 0, 0, 1, 0, 1, 1, 0, 0.01f);
        vr_hook_hand_update(&hand, 0, 0, 0, 1, 1, 1, 0, 0.01f);
        CHECK(hand.out && !hand.reel, "it hangs");
        vr_hook_hand_update(&hand, 1, 0, 0, 0, 1, 1, 0, 0.01f);
        CHECK(!hand.out, "another opens it");
    }
    return 0;
}
