/* a live grenade caught by a hand and thrown back (port/linux/src/vr_catch.c) */
#include "harness.h"
#include <math.h>

#include "under_test.inc"

#define FRAME (1.0f / 90.0f)

static struct vr_catch caught;
static struct vr_catch_now now;
static float velocity[3] = { 0.5f, 1.0f, -4.0f };

static void frames(int count)
{
    while (count--)
    {
        vr_catch_update(&caught, VR_HAND_RIGHT, &now, FRAME);
        now.pressed = 0;
    }
}

static void grip(int closed)
{
    now.pressed = closed && !now.closed;
    now.closed = closed;
    frames(1);
}

static void start(void)
{
    memset(&caught, 0, sizeof(caught));
    memset(&now, 0, sizeof(now));
    now.free = 1;
    now.velocity = velocity;
    frames(60);
}

int main(int argc, char **argv)
{
    const char *case_name = argc > 1 ? argv[1] : "";

    CASE("catch") {
        start();
        now.reach = 1;
        frames(30);
        CHECK(!caught.catches[VR_HAND_RIGHT], "an open hand catches none");
        now.reach = 0;
        grip(1);
        grip(0);
        now.reach = 1;
        frames(1);
        CHECK(!caught.catches[VR_HAND_RIGHT], "nor one that has just opened");
        grip(1);
        CHECK(caught.catches[VR_HAND_RIGHT] == 1 && caught.hand[VR_HAND_RIGHT].held && vr_catch_grip(&caught, VR_HAND_RIGHT), "a grip closed on it does");
        now.reach = 0;
        frames(60);
        CHECK(caught.hand[VR_HAND_RIGHT].held && !caught.throws[VR_HAND_RIGHT], "and keeps it");
        grip(0);
        CHECK(caught.throws[VR_HAND_RIGHT] == 1 && !caught.hand[VR_HAND_RIGHT].held && caught.velocity[VR_HAND_RIGHT][2] == -4.0f,
            "opened, it goes as the hand does");
        CHECK(!vr_catch_grip(&caught, VR_HAND_RIGHT) && !caught.catches[VR_HAND_LEFT], "the hand is free, the other had no part");
        return 0;
    }
    CASE("early") {
        start();
        grip(1);
        frames(18);
        now.reach = 1;
        frames(1);
        CHECK(caught.catches[VR_HAND_RIGHT] == 1, "a grip closed 0.2 s before it came");
        start();
        grip(1);
        frames(30);
        now.reach = 1;
        frames(30);
        CHECK(!caught.catches[VR_HAND_RIGHT], "a fist catches none");
        start();
        now.free = 0;
        now.reach = 1;
        grip(1);
        CHECK(!caught.catches[VR_HAND_RIGHT], "nor does a hand at something else");
        return 0;
    }
    CASE("gone") {
        start();
        now.reach = 1;
        grip(1);
        now.gone = 1;
        frames(1);
        CHECK(!caught.hand[VR_HAND_RIGHT].held && !caught.throws[VR_HAND_RIGHT], "it went off: nothing is thrown");
        CHECK(vr_catch_grip(&caught, VR_HAND_RIGHT), "the grip still closed is for nothing else");
        now.gone = 0;
        frames(5);
        CHECK(caught.catches[VR_HAND_RIGHT] == 1, "nor catches another");
        grip(0);
        CHECK(!vr_catch_grip(&caught, VR_HAND_RIGHT) && !caught.throws[VR_HAND_RIGHT], "till it opens");
        return 0;
    }
    CASE("toggle") {
        start();
        now.toggle = now.reach = 1;
        grip(1);
        grip(0);
        frames(30);
        CHECK(caught.hand[VR_HAND_RIGHT].held, "a toggled grip opened keeps it");
        grip(1);
        CHECK(caught.throws[VR_HAND_RIGHT] == 1 && caught.catches[VR_HAND_RIGHT] == 1 && vr_catch_grip(&caught, VR_HAND_RIGHT), "its next press throws it, and is no more");
        grip(0);
        CHECK(!vr_catch_grip(&caught, VR_HAND_RIGHT), "till it opens");
        return 0;
    }
    return 2;
}
