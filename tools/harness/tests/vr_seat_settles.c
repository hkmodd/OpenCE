/* a seat of a map's own seen from it (port/linux/game/vr_view.c): the eyes stay where the head comes to rest, not where
   it was as the player got in, and a driver's own gun is aimed by the hand */
#include "harness.h"
#include <math.h>
#include <string.h>

#define VR_UNITS_PER_METRE (1.0f / 3.048f)
enum { _unit_seat_driver_bit = 2, _unit_seat_gunner_bit = 3 };

static real distance3d(real_point3d const *a, real_point3d const *b)
{
    return sqrtf((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y) + (a->z - b->z) * (a->z - b->z));
}

#include "under_test.inc"

#define EXPECT(condition) CHECK(condition, "%s", #condition)
/* the frames of a tick: three at 90 a second, and a slow or a quick machine's */
#define TICK 1000

static struct vr_seat_settling settling;

/* the ticks, of `most`, till a head whose place at each is `at` sits, `frames` of each drawn */
static int sits(real_point3d (*at)(real), int entering, int most, int frames)
{
    int frame;

    memset(&settling, 0, sizeof(settling));
    for (frame = 0; frame < most * frames; frame++)
    {
        real_point3d place = at((real)frame / frames);

        if (vr_seat_settles(&settling, &place, (boolean)(frame / frames < entering), TICK + frame / frames))
            return frame / frames;
    }
    return -1;
}

/* metres away as it stood outside for two ticks, then in its seat at once */
static real_point3d jumps(real tick)
{
    real_point3d in = {0.1f, 0.2f, 0.25f}, out = {1.5f, -0.4f, 0.6f};

    return tick < 2.0f ? out : in;
}

/* blended there over eight */
static real_point3d blended(real tick)
{
    real_point3d place = {1.5f - 1.4f * (tick < 8.0f ? tick / 8.0f : 1.0f), 0.2f, 0.25f};

    return place;
}

/* never still: swayed by the vehicle */
static real_point3d sways(real tick)
{
    real_point3d place = {0.1f, 0.05f * sinf(tick * 1.2f), 0.25f};

    return place;
}

/* as a seated body breathes */
static real_point3d breathes(real tick)
{
    real_point3d place = {0.1f, 0.2f, 0.25f + 0.001f * sinf(tick * 0.15f)};

    return place;
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    if (!strcmp(argv[1], "jumps"))
    {
        /* (however many frames are drawn: the game seats it in ticks) */
        EXPECT(sits(jumps, 0, 60, 3) == 8);
        EXPECT(settling.from.x == 0.1f);
        EXPECT(sits(jumps, 0, 60, 1) == 8);
        EXPECT(sits(jumps, 0, 60, 12) == 8);
        /* (not while it is seen getting in, however still) */
        EXPECT(sits(jumps, 20, 60, 3) == 19 + 6);
    }
    else if (!strcmp(argv[1], "blended"))
    {
        EXPECT(sits(blended, 0, 60, 3) == 8 + 6);
        EXPECT(fabsf(settling.from.x - 0.1f) <= 0.0034f);
    }
    else if (!strcmp(argv[1], "never-still"))
    {
        EXPECT(sits(sways, 0, 60, 3) == 30);
        EXPECT(sits(breathes, 0, 60, 3) == 6);
    }
    else if (!strcmp(argv[1], "driver-aims"))
    {
        unsigned long driver = 1 << _unit_seat_driver_bit, both = driver | 1 << _unit_seat_gunner_bit;

        EXPECT(vr_driver_aims(both, TRUE, 0.0f, FALSE));
        EXPECT(vr_driver_aims(both, TRUE, -0.1f, FALSE));
        /* (a Warthog's: the gun is another's, or there is none) */
        EXPECT(!vr_driver_aims(driver, TRUE, 0.0f, FALSE));
        EXPECT(!vr_driver_aims(both, FALSE, 0.0f, FALSE));
        /* (steered: by the stick, either way, or by the wheel) */
        EXPECT(!vr_driver_aims(both, TRUE, 0.8f, FALSE));
        EXPECT(!vr_driver_aims(both, TRUE, -0.8f, FALSE));
        EXPECT(!vr_driver_aims(both, TRUE, 0.0f, TRUE));
    }
    else
        return 2;
    return 0;
}
