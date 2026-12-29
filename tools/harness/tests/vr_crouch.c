/* the crouch of a player's knees (port/linux/src/vr_crouch.c), on made-up paths of the head */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

static float rate = 90.0f, now, under;
static struct vr_crouch crouch;
static int changes;
static float changed_at, changed_under, depth_of = VR_CROUCH_DEPTH;

static void at(float down)
{
    int was = crouch.crouched;

    under = down;
    if (vr_crouch_head(&crouch, down, depth_of, 1.0f / rate) != was)
    {
        changes++;
        changed_at = now;
        changed_under = down;
    }
    now += 1.0f / rate;
}

/* from one depth to another and still at both, the smoothest way */
static void go(float to, float seconds)
{
    float start = now, from = under;

    while (now < start + seconds)
    {
        float t = (now - start) / seconds;

        at(from + (to - from) * t * t * t * (10.0f + t * (6.0f * t - 15.0f)));
    }
    at(to);
}

int main(int argc, char **argv)
{
    const char *case_name = argc > 1 ? argv[1] : "";
    static float const rates[] = { 72.0f, 90.0f, 144.0f };
    int index;

    for (index = 0; index < 3; index++)
    {
        memset(&crouch, 0, sizeof(crouch));
        now = under = 0.0f;
        changes = 0;
        rate = rates[index];
        CASE("up") {
            /* a crouch as deep as a player's (64 to 91 cm), up again in 0.8 s: the unit is told as the head sets off,
               in time to have stood (a fifth of a second and two ticks) as the head arrives */
            float depth, start;

            for (depth = 0.64f; depth < 0.92f; depth += 0.09f)
            {
                changes = 0;
                go(depth, 0.7f);
                CHECK(changes == 1 && crouch.crouched, "crouched once (%d)", changes);
                go(depth, 1.0f);
                start = now;
                go(0.0f, 0.8f);
                CHECK(changes == 2 && !crouch.crouched, "and stood once (%d)", changes);
                CHECK(changed_under > 0.38f, "told while the head is still low (%.2f m)", changed_under);
                CHECK(changed_at - start < 0.8f - 0.27f, "in time (%.2f s)", changed_at - start);
                go(0.0f, 0.5f);
            }
        }
        CASE("stays") {
            /* the head shifts in a crouch, slowly or by little: still crouched */
            go(0.7f, 0.6f);
            go(0.45f, 0.8f);
            go(0.7f, 0.5f);
            go(0.55f, 0.25f);
            go(0.7f, 0.3f);
            go(0.27f, 3.0f);
            CHECK(changes == 1 && crouch.crouched, "it stays crouched (%d)", changes);
            go(0.24f, 1.0f);
            CHECK(!crouch.crouched, "till the head is above the crouch, however slowly");
        }
        CASE("half") {
            /* half way up and no further: crouched again, not in and out */
            go(0.75f, 0.6f);
            go(0.36f, 0.45f);
            go(0.36f, 1.0f);
            CHECK(crouch.crouched && changes <= 3, "crouched (%d changes)", changes);
        }
        CASE("fair") {
            /* on another's server half a crouch is none, and a real one still is (his are 64 cm and more) */
            depth_of = VR_CROUCH_DEPTH_FAIR;
            go(0.5f, 0.6f);
            go(0.5f, 1.0f);
            CHECK(!changes, "bent knees: the unit stands (%d)", changes);
            go(0.64f, 0.4f);
            CHECK(changes == 1 && crouch.crouched && 0.82f - changed_under < 0.28f, "crouched (%d, at %.2f)", changes,
                changed_under);
            go(0.64f, 1.0f);
            go(0.0f, 0.8f);
            CHECK(changes == 2 && changed_under > 0.38f, "and up in time (%d, %.2f)", changes, changed_under);
            depth_of = VR_CROUCH_DEPTH;
        }
        CASE("nod") {
            go(0.28f, 0.4f);
            go(0.0f, 0.3f);
            go(0.28f, 0.2f);
            go(0.0f, 0.2f);
            CHECK(!changes, "no crouch (%d)", changes);
        }
        CASE("tracking") {
            /* the tracking's own jump is no getting up */
            go(0.6f, 0.6f);
            go(0.6f, 0.5f);
            at(0.5f);
            at(0.5f);
            at(0.6f);
            CHECK(changes == 1 && crouch.crouched, "crouched (%d)", changes);
        }
        CASE("share") {
            struct vr_crouch_eyes eyes;
            float unit = 0.0f, share = 1.0f, lowest = 1.0f, step = 5.0f / rate, last;
            int frame;

            memset(&eyes, 0, sizeof(eyes));
#define FRAMES(seconds, head, button, crouches) \
    for (frame = 0; frame < (int)((seconds) * rate); frame++) \
    { \
        unit += (crouches) && frame > 6 ? step : !(crouches) && frame > 6 ? -step : 0.0f; \
        unit = unit < 0.0f ? 0.0f : unit > 1.0f ? 1.0f : unit; \
        last = share; \
        share = vr_crouch_share(&eyes, unit, head, button, 5.0f, 1.0f / rate); \
        CHECK(unit <= 0.0f || fabs(share - last) <= step + 1e-4f, "eased (%f to %f)", last, share); \
        lowest = share < lowest ? share : lowest;
#define DONE }
            FRAMES(1.0f, 0, 0, 0) CHECK(share == 1.0f, "standing"); DONE
            FRAMES(1.0f, 0, 1, 1) CHECK(share == 1.0f, "the button's crouch, the eyes' too"); DONE
            FRAMES(1.0f, 0, 0, 0) CHECK(share == 1.0f, "and up from it"); DONE
            FRAMES(1.0f, 1, 0, 1) CHECK(share == 0.0f, "the head's: none of it"); DONE
            FRAMES(1.0f, 0, 0, 0) CHECK(unit <= 0.0f || share == 0.0f, "nor on the way up"); DONE
            CHECK(share == 1.0f, "standing again");
            /* a dip over before the unit has heard of it */
            FRAMES(0.05f, 1, 0, 0) DONE
            unit = 0.4f;
            FRAMES(0.15f, 0, 0, 0) CHECK(share == 0.0f, "still the head's"); DONE
            FRAMES(1.0f, 0, 0, 0) DONE
            /* under a ceiling: the head up, the unit crouched still */
            FRAMES(1.0f, 1, 0, 1) DONE
            FRAMES(1.0f, 0, 0, 1) CHECK(share == 0.0f, "the unit held down, the eyes the head's"); DONE
            FRAMES(0.5f, 0, 0, 0) DONE
            /* the button in the head's crouch, and let go in it */
            FRAMES(1.0f, 1, 0, 1) DONE
            FRAMES(1.0f, 1, 1, 1) DONE
            CHECK(share == 1.0f, "the button's crouch again (%f)", share);
            FRAMES(1.0f, 1, 0, 1) DONE
            CHECK(share == 0.0f, "and the head's (%f)", share);
        }
    }
    return 0;
}
