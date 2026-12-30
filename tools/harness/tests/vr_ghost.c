/* a Ghost's two sticks (port/linux/game/vr_ghost.c), all of it */
#include "harness.h"
#include <math.h>
#include "under_test.inc"

#define SECONDS (1.0f / 90.0f)
#define DEGREES 0.0174532925f

static struct vr_ghost_hand hand;
static struct vr_ghost_aim aim;
static float moved[2], sight[2]; /* the sight's way, all of it, in degrees: to the left, and up */

static int near_to(float a, float b, float within)
{
    return fabsf(a - b) <= within;
}

/* v turned about an axis (0 to the right, 1 ahead, 2 up) */
static void about(int axis, float degrees, float v[3])
{
    int a = (axis + 1) % 3, b = (axis + 2) % 3;
    float c = cosf(degrees * DEGREES), s = sinf(degrees * DEGREES), was = v[a];

    v[a] = was * c - v[b] * s;
    v[b] = was * s + v[b] * c;
}

/* a frame with the hand turned: twisted to the left, tilted to the left and tilted back, from upright */
static void frame(float twisted, float left, float back, int jumped)
{
    float thumb[3] = { 0.0f, 0.0f, 1.0f }, wrist[3] = { 0.0f, -1.0f, 0.0f };

    about(2, twisted, thumb), about(2, twisted, wrist);
    about(1, -left, thumb), about(1, -left, wrist);
    about(0, back, thumb), about(0, back, wrist);
    vr_ghost_hand_update(&hand, thumb, wrist, jumped, SECONDS, moved);
    sight[0] += moved[0] / DEGREES;
    sight[1] += moved[1] / DEGREES;
}

static void frames(int count, float twisted, float left, float back)
{
    while (count-- > 0)
        frame(twisted, left, back, 0);
}

static void take(float twisted, float left, float back)
{
    memset(&hand, 0, sizeof(hand));
    frame(twisted, left, back, 0);
    sight[0] = sight[1] = 0.0f;
}

/* the vehicle a frame on, turning toward its sight as the game has it (vehicles.c), from `yaw` */
static void ghost_turns(float *yaw, float *rate)
{
    float off = aim.yaw - *yaw, want = sqrtf(fabsf(off) * 0.00698f) * 30.0f, most = 0.00349f * 900.0f * SECONDS;

    want = off < 0.0f ? -want : want;
    *rate += want - *rate > most ? most : want - *rate < -most ? -most : want - *rate;
    *yaw += *rate * SECONDS;
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    int index;

    CASE("take") {
        /* taken however the hand is turned, it moves nothing, nor held so */
        take(30.0f, -20.0f, 25.0f);
        CHECK(moved[0] == 0.0f && moved[1] == 0.0f, "taken: still (%f %f)", moved[0], moved[1]);
        frames(900, 30.0f, -20.0f, 25.0f);
        CHECK(near_to(sight[0], 0.0f, 0.01f) && near_to(sight[1], 0.0f, 0.01f), "held still: still (%f %f)", sight[0], sight[1]);
        return 0;
    }
    CASE("points") {
        /* near its middle the sight goes as far as the hand turns, times a gain, and stops with it */
        take(0.0f, 0.0f, 0.0f);
        frames(1, 6.0f, 0.0f, 0.0f);
        CHECK(near_to(sight[0], 4.5f, 0.05f) && near_to(sight[1], 0.0f, 0.05f), "twisted to the left (%f %f)", sight[0], sight[1]);
        frames(90, 6.0f, 0.0f, 0.0f);
        CHECK(near_to(sight[0], 4.5f, 0.05f), "and no further (%f)", sight[0]);
        take(0.0f, 0.0f, 0.0f);
        frames(20, 0.0f, 6.0f, 0.0f);
        CHECK(near_to(sight[0], 4.5f, 0.05f) && near_to(sight[1], 0.0f, 0.05f), "tilted to the left (%f %f)", sight[0], sight[1]);
        take(0.0f, 0.0f, 0.0f);
        frames(20, 0.0f, 0.0f, 6.0f);
        CHECK(near_to(sight[0], 0.0f, 0.05f) && near_to(sight[1], 4.5f, 0.05f), "tilted back: up (%f %f)", sight[0], sight[1]);
        CHECK(!hand.going, "it points");
        return 0;
    }
    CASE("goes") {
        /* past that it goes on by itself, faster the further, to its most */
        float slow, fast;

        take(0.0f, 0.0f, 0.0f);
        frames(1, 0.0f, -20.0f, 0.0f);
        sight[0] = 0.0f;
        frames(45, 0.0f, -20.0f, 0.0f);
        slow = sight[0];
        CHECK(slow < -8.0f && hand.going, "to the right, going (%f)", slow);
        frames(1, 0.0f, -45.0f, 0.0f);
        sight[0] = 0.0f;
        frames(45, 0.0f, -45.0f, 0.0f);
        fast = sight[0];
        CHECK(near_to(fast, -55.0f, 0.5f), "all the way: 110 degrees a second (%f)", fast);
        frames(1, 0.0f, 0.0f, 45.0f);
        sight[1] = 0.0f;
        frames(45, 0.0f, 0.0f, 45.0f);
        CHECK(near_to(sight[1], 25.0f, 0.5f), "up: 50 (%f)", sight[1]);
        frames(1, 0.0f, 0.0f, 0.0f);
        sight[0] = sight[1] = 0.0f;
        frames(90, 0.0f, 0.0f, 0.0f);
        CHECK(sight[0] == 0.0f && sight[1] == 0.0f && !hand.going, "back at the middle: still (%f %f)", sight[0], sight[1]);
        return 0;
    }
    CASE("rests") {
        /* the middle comes to where the hand rests, moving no sight: twice as far the same way is a turn from there */
        take(0.0f, 0.0f, 0.0f);
        frames(1, 8.0f, 0.0f, 0.0f);
        frames(1800, 8.0f, 0.0f, 0.0f);
        CHECK(near_to(sight[0], 6.0f, 0.05f), "rested, unmoved (%f)", sight[0]);
        frames(90, 16.0f, 0.0f, 0.0f);
        CHECK(near_to(sight[0], 12.0f, 0.1f) && !hand.going, "it points from there (%f)", sight[0]);
        /* but one that is going is not at rest */
        take(0.0f, 0.0f, 0.0f);
        frames(1, 25.0f, 0.0f, 0.0f);
        frames(900, 25.0f, 0.0f, 0.0f);
        sight[0] = 0.0f;
        frames(90, 25.0f, 0.0f, 0.0f);
        CHECK(sight[0] > 20.0f, "it goes on (%f)", sight[0]);
        return 0;
    }
    CASE("jumped") {
        /* turned by something else (climbing in, a recentring), it asks for what it did */
        float going;

        take(0.0f, 0.0f, 0.0f);
        for (index = 0; index < 90; index++)
            frame((float)index, 0.0f, (float)index * 0.5f, 1);
        CHECK(near_to(sight[0], 0.0f, 0.05f) && near_to(sight[1], 0.0f, 0.05f), "carried: still (%f %f)", sight[0], sight[1]);
        frames(90, 89.0f, 0.0f, 44.5f);
        CHECK(near_to(sight[0], 0.0f, 0.05f), "and after it (%f)", sight[0]);
        take(0.0f, 0.0f, 0.0f);
        frames(1, 25.0f, 0.0f, 0.0f);
        sight[0] = 0.0f;
        frames(45, 25.0f, 0.0f, 0.0f);
        going = sight[0];
        frame(-60.0f, 0.0f, 0.0f, 1);
        sight[0] = 0.0f;
        frames(45, -60.0f, 0.0f, 0.0f);
        CHECK(near_to(sight[0], going, 0.05f), "going, it goes on so (%f %f)", going, sight[0]);
        return 0;
    }
    CASE("straight") {
        /* a push nearly along an axis is along it, as long as it was; half way between, it is where it was */
        float push[2];

        for (index = 0; index < 4; index++) {
            push[0] = 0.8f * sinf((index * 90.0f + 14.0f) * DEGREES);
            push[1] = 0.8f * cosf((index * 90.0f + 14.0f) * DEGREES);
            vr_ghost_straight(push);
            CHECK(near_to(push[0], 0.8f * sinf(index * 90.0f * DEGREES), 0.001f) &&
                near_to(push[1], 0.8f * cosf(index * 90.0f * DEGREES), 0.001f), "%d: straight (%f %f)", index, push[0], push[1]);
            push[0] = 0.5f * sinf((index * 90.0f + 45.0f) * DEGREES);
            push[1] = 0.5f * cosf((index * 90.0f + 45.0f) * DEGREES);
            vr_ghost_straight(push);
            CHECK(near_to(push[0], 0.5f * sinf((index * 90.0f + 45.0f) * DEGREES), 0.001f) &&
                near_to(push[1], 0.5f * cosf((index * 90.0f + 45.0f) * DEGREES), 0.001f), "%d: aslant (%f %f)", index, push[0],
                push[1]);
        }
        push[0] = push[1] = 0.0f;
        vr_ghost_straight(push);
        CHECK(push[0] == 0.0f && push[1] == 0.0f, "none is none");
        return 0;
    }
    CASE("sight") {
        /* the sight stays in the world: the vehicle turning and pitching under it moves it not, and no turn of the
        vehicle's own is asked of it */
        static float const none[2] = { 0.0f, 0.0f }, left[2] = { 0.2f, 0.1f };

        memset(&aim, 0, sizeof(aim));
        vr_ghost_aim_update(&aim, 1.0f, 0.05f, none, SECONDS);
        CHECK(near_to(aim.yaw, 1.0f, 1e-5f) && near_to(aim.pitch, 0.05f, 1e-5f), "first, where the vehicle faces");
        for (index = 0; index < 900; index++)
            vr_ghost_aim_update(&aim, 1.0f + 0.2f * sinf(index * 0.1f), 0.05f + 0.15f * sinf(index * 0.13f), none, SECONDS);
        CHECK(near_to(aim.yaw, 1.0f, 1e-4f) && near_to(aim.pitch, 0.05f, 1e-4f), "over bumps it is still (%f %f)", aim.yaw, aim.pitch);
        vr_ghost_aim_update(&aim, 1.0f, 0.05f, left, SECONDS);
        CHECK(near_to(aim.yaw, 1.2f, 1e-4f) && near_to(aim.pitch, 0.15f, 1e-4f), "the hands move it (%f %f)", aim.yaw, aim.pitch);
        /* across the half turn */
        memset(&aim, 0, sizeof(aim));
        vr_ghost_aim_update(&aim, 3.1f, 0.0f, none, SECONDS);
        vr_ghost_aim_update(&aim, 3.1f, 0.0f, left, SECONDS);
        CHECK(near_to(aim.yaw, 3.3f - 6.2831853f, 1e-4f), "over the half turn (%f)", aim.yaw);
        return 0;
    }
    CASE("bounds") {
        /* no further from the vehicle's forward than it turns well, and no steeper than its guns; back from there at once */
        static float const none[2] = { 0.0f, 0.0f };
        float much[2] = { 0.5f, 0.5f };

        memset(&aim, 0, sizeof(aim));
        for (index = 0; index < 60; index++)
            vr_ghost_aim_update(&aim, 0.0f, 0.0f, much, SECONDS);
        CHECK(near_to(aim.yaw, 42.0f * DEGREES, 0.001f), "42 degrees ahead of it (%f)", aim.yaw / DEGREES);
        CHECK(near_to(aim.pitch, 20.0f * DEGREES, 0.001f), "20 up (%f)", aim.pitch / DEGREES);
        much[0] = much[1] = -0.1f;
        vr_ghost_aim_update(&aim, 0.0f, 0.0f, much, SECONDS);
        CHECK(aim.yaw < 37.0f * DEGREES && aim.pitch < 15.0f * DEGREES, "back at once (%f %f)", aim.yaw / DEGREES, aim.pitch / DEGREES);
        for (index = 0; index < 60; index++)
            vr_ghost_aim_update(&aim, 0.0f, 0.0f, much, SECONDS);
        CHECK(near_to(aim.yaw, -42.0f * DEGREES, 0.001f) && near_to(aim.pitch, -45.0f * DEGREES, 0.001f), "the other way (%f %f)",
            aim.yaw / DEGREES, aim.pitch / DEGREES);
        /* up a slope they go with the vehicle */
        for (index = 0; index < 900; index++)
            vr_ghost_aim_update(&aim, 0.0f, 0.35f, none, SECONDS);
        CHECK(near_to(aim.pitch, 0.35f - 45.0f * DEGREES, 0.002f), "carried up the slope (%f)", aim.pitch / DEGREES);
        return 0;
    }
    CASE("stops") {
        /* the hand let go in a hard turn: the sight stays where it was, and the Ghost comes to it and stops */
        static float const none[2] = { 0.0f, 0.0f };
        float yaw = 0.0f, rate = 0.0f, left, furthest = 0.0f;

        memset(&aim, 0, sizeof(aim));
        take(0.0f, 0.0f, 0.0f);
        for (index = 0; index < 110; index++) {
            frame(0.0f, 45.0f, 0.0f, 0);
            vr_ghost_aim_update(&aim, yaw, 0.0f, moved, SECONDS);
            ghost_turns(&yaw, &rate);
        }
        CHECK(rate > 100.0f * DEGREES, "turning hard (%f)", rate / DEGREES);
        left = aim.yaw;
        for (index = 0; index < 180; index++) {
            vr_ghost_aim_update(&aim, yaw, 0.0f, none, SECONDS);
            ghost_turns(&yaw, &rate);
            furthest = yaw > furthest ? yaw : furthest;
        }
        CHECK(near_to(aim.yaw, left, 0.0001f), "the sight is where it was left (%f %f)", aim.yaw / DEGREES, left / DEGREES);
        CHECK(near_to(yaw, left, 0.5f * DEGREES) && furthest < left + 3.0f * DEGREES, "and the Ghost with it (%f %f)",
            yaw / DEGREES, furthest / DEGREES);
        return 0;
    }
    fprintf(stderr, "no case %s\n", case_name);
    return 2;
}
