/* the armour's display on the wrist: when it is looked at (port/linux/src/vr_wrist.c) */
#include "harness.h"
#include <math.h>

#include "under_test.inc"

#define FRAME (1.0f / 90.0f)

static struct vr_wrist wrist;
static struct vr_wrist_now now;

static int frames(int count)
{
    int on = 0;

    while (count--)
        on += vr_wrist_update(&wrist, &now, FRAME);
    return on;
}

static void read_it(void)
{
    memset(&wrist, 0, sizeof(wrist));
    now.on = 1;
    now.turned = now.gaze = 0.95f;
    now.distance = 0.4f;
}

int main(int argc, char **argv)
{
    const char *case_name = argc > 1 ? argv[1] : "";

    CASE("read") {
        read_it();
        CHECK(frames(8) == 0 && wrist.lit == 0.0f, "not at once");
        CHECK(frames(82) == 1 && wrist.lit == 1.0f, "read, it comes on once, whole");
        now.turned = 0.55f;
        now.gaze = 0.78f;
        frames(90);
        CHECK(wrist.lit == 1.0f, "turned some way it stays");
        now.gaze = 0.5f;
        frames(20);
        CHECK(wrist.lit == 0.0f && !wrist.looked, "looked away from, it goes");
        now.gaze = 0.78f;
        CHECK(frames(90) == 0, "and does not come at the edge");
        return 0;
    }
    CASE("not") {
        read_it();
        now.turned = 0.6f;
        CHECK(!frames(90), "the arm not turned to the eyes");
        read_it();
        now.gaze = 0.8f;
        CHECK(!frames(90), "the eyes elsewhere");
        read_it();
        now.distance = 0.9f;
        CHECK(!frames(90), "too far to be one's own wrist");
        read_it();
        frames(6);
        now.turned = 0.1f;
        frames(3);
        now.turned = 0.95f;
        CHECK(!frames(6), "an arm that swings past, and again");
        return 0;
    }
    CASE("off") {
        read_it();
        frames(90);
        now.on = 0;
        frames(1);
        CHECK(wrist.lit == 0.0f && !wrist.looked, "the helmet on, a death: at once");
        return 0;
    }
    CASE("clock") {
        int clock[2] = { -1, -1 };

        vr_wrist_clock(clock);
        CHECK(clock[0] >= 0 && clock[0] < 24 && clock[1] >= 0 && clock[1] < 60, "a time of day (%d:%d)", clock[0], clock[1]);
        return 0;
    }
    return 2;
}
