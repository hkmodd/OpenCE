/* the still edges' pictures and their clear field (port/linux/src/vr_still.c), all of it */
#include "harness.h"
#include <math.h>
#include "under_test.inc"

#define SECONDS (1.0f / 90.0f)
#define DEGREES 0.0174532925f

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    struct vr_still still;
    int index;

    memset(&still, 0, sizeof(still));
    CASE("late") {
        /* the edges are where the player was one period ago, at every frame: a player who moves evenly sees them so */
        float kept[2] = { 0.0f, 0.0f }, time = 0.0f;
        int taken = 0;

        for (index = 0; index < 900; index++, time += SECONDS) {
            vr_still_step(&still, 1.0f, 0.0f, SECONDS, 0);
            if (still.take >= 0) {
                CHECK(still.take == still.newest && still.take < 2, "the newest");
                kept[still.take] = time;
                taken++;
            }
            if (still.held == 2) {
                float shown = kept[still.newest] * still.fade + kept[!still.newest] * (1.0f - still.fade);

                CHECK(fabsf(time - shown - VR_STILL_PERIOD) < SECONDS * 1.01f, "late by a period (%d: %f)", index, time - shown);
                CHECK(still.fade >= 0.0f && still.fade < 1.0f, "a part (%f)", still.fade);
            }
        }
        CHECK(taken >= 33 && taken <= 35, "one a period (%d)", taken);
        return 0;
    }
    CASE("starts") {
        /* the first picture is all of the edges, the frame's own; the other joins it a period later, unseen yet */
        vr_still_step(&still, 0.4f, 0.0f, SECONDS, 0);
        CHECK(still.held == 1 && still.take == 0 && still.fade == 1.0f, "one (%d %d %f)", still.held, still.take, still.fade);
        vr_still_step(&still, 0.4f, 0.0f, SECONDS, 0);
        CHECK(still.take == -1 && still.fade == 1.0f, "kept once");
        for (index = 0; index < 40 && still.take < 0; index++)
            vr_still_step(&still, 0.4f, 0.0f, SECONDS, 0);
        CHECK(still.held == 2 && still.take == 1 && still.fade < 0.05f, "the second, faded in from none (%f)", still.fade);
        return 0;
    }
    CASE("stops") {
        /* at rest nothing is held; cut elsewhere, nothing of the other place */
        for (index = 0; index < 60; index++)
            vr_still_step(&still, 1.0f, 0.0f, SECONDS, 0);
        CHECK(still.held == 2, "held");
        vr_still_step(&still, 1.0f, 0.0f, SECONDS, 1);
        CHECK(still.held == 0 && still.take == -1, "cut");
        vr_still_step(&still, 1.0f, 0.0f, SECONDS, 0);
        CHECK(still.held == 1 && still.take == 0 && still.fade == 1.0f, "the new place's alone (%d %f)", still.held, still.fade);
        vr_still_step(&still, 0.0f, 0.0f, SECONDS, 0);
        CHECK(still.held == 0 && still.take == -1, "at rest");
        return 0;
    }
    CASE("hitch") {
        /* a frame of seconds, or of no time: a part from 0 to 1 still */
        for (index = 0; index < 60; index++)
            vr_still_step(&still, 1.0f, 0.0f, SECONDS, 0);
        vr_still_step(&still, 1.0f, 0.0f, 5.0f, 0);
        CHECK(still.take >= 0 && still.fade == 0.0f, "a new one, from now (%f)", still.fade);
        vr_still_step(&still, 1.0f, 0.0f, 0.0f, 0);
        CHECK(still.take == -1 && still.fade == 0.0f, "no time");
        vr_still_step(&still, 1.0f, 0.0f, -1.0f, 0);
        CHECK(still.fade == 0.0f, "nor back");
        return 0;
    }
    CASE("quick") {
        /* a player who turns evenly, faster than the head follows: the older picture's world is where the newest has it,
        and after the short fade the newest stands alone until the next */
        float heading = 3.0f, faced[2] = { 0.0f, 0.0f };
        int whole = 0, frames = 0;

        still.quick = 1;
        for (index = 0; index < 900; index++, heading += 2.0f * SECONDS) {
            vr_still_step(&still, 1.0f, heading, SECONDS, 0);
            if (still.take >= 0)
                faced[still.take] = heading;
            if (still.held == 1)
                CHECK(vr_still_older_turn(&still) == 0.0f, "no older one yet");
            if (still.held == 2) {
                CHECK(fabsf(faced[!still.newest] + vr_still_older_turn(&still) - faced[still.newest]) < 0.0001f,
                    "one world (%f)", vr_still_older_turn(&still));
                CHECK(fabsf(vr_still_older_turn(&still) - 2.0f * VR_STILL_PERIOD) < 0.03f, "to the left, as the player turned");
                CHECK(still.fade >= 0.0f && still.fade <= 1.0f, "a part (%f)", still.fade);
                CHECK(still.age >= VR_STILL_QUICK - 0.0001f ? still.fade > 0.99f : still.fade < 1.0f, "by then (%f %f)", still.age, still.fade);
                whole += still.fade == 1.0f;
                frames++;
            }
        }
        CHECK(whole > frames / 2, "whole most of the time (%d of %d)", whole, frames);
        still.quick = 0;
        CHECK(vr_still_older_turn(&still) == 0.0f, "soft: each where it was");
        return 0;
    }
    CASE("field") {
        float middle[3], cosines[2];

        vr_still_field(0.0f, 0.0f, middle, cosines);
        CHECK(acosf(cosines[0]) > 69.0f * DEGREES && middle[2] == -1.0f, "open past an eye's corners");
        vr_still_field(1.0f, 0.0f, middle, cosines);
        CHECK(fabsf(acosf(cosines[0]) - 30.0f * DEGREES) < 0.001f && fabsf(acosf(cosines[1]) - 38.0f * DEGREES) < 0.001f,
            "closed, 8 degrees soft (%f %f)", acosf(cosines[0]) / DEGREES, acosf(cosines[1]) / DEGREES);
        vr_still_field(1.0f, 1.0f, middle, cosines);
        CHECK(fabsf(middle[0] + sinf(17.0f * DEGREES)) < 0.001f && middle[2] < -0.95f, "a turn to the left: to the left (%f)",
            middle[0]);
        vr_still_field(1.0f, -9.0f, middle, cosines);
        CHECK(fabsf(middle[0] - sinf(17.0f * DEGREES)) < 0.001f, "no further than that (%f)", middle[0]);
        vr_still_field(7.0f, 0.0f, middle, cosines);
        CHECK(fabsf(acosf(cosines[0]) - 30.0f * DEGREES) < 0.001f, "nor closed further");
        return 0;
    }
    fprintf(stderr, "no case %s\n", case_name);
    return 2;
}
