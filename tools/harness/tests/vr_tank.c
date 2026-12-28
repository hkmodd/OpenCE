#include <math.h>
#include <string.h>
#include "harness.h"
/* A tank's driver's eyes over the hull and its gun along the arm
(port/linux/game/vr_tank.c). Metres and radians, from the eyes. */
typedef int (*vr_screen_triangle)(const void *hull, long index, float corners[3][3]);
#include "under_test.inc"
#define DEGREES 0.0174532925f

/* a hull whose deck runs ahead of the eyes from `near` to 4.5 m, this high,
and a wall over it when `roof` */
struct hull { float deck, near; int roof; };
static int hull_triangle(const void *data, long index, float corners[3][3])
{
    struct hull const *hull = (struct hull const *)data;
    float const deck[2][3][3] = {{{hull->near, -2, hull->deck}, {4.5f, -2, hull->deck}, {4.5f, 2, hull->deck}},
        {{hull->near, -2, hull->deck}, {4.5f, 2, hull->deck}, {hull->near, 2, hull->deck}}};
    float const wall[2][3][3] = {{{.5f, -2, -1}, {.5f, 2, -1}, {.5f, 2, 1}}, {{.5f, -2, -1}, {.5f, 2, 1}, {.5f, -2, 1}}};

    if (index >= (hull->roof ? 4 : 2))
        return 0;
    memcpy(corners, index < 2 ? deck[index] : wall[index - 2], sizeof(deck[0]));
    return 1;
}

/* the Scorpion's gun: 60 degrees up at the 35 asked, a straight blend of the
two poses between, renormalised; 1 for 1 down; its yaw 3 degrees to the
left of the asked, told within half a turn as atan2 tells it */
static int blind;
static int scorpion(const void *tank, const float asked[2], float points[2])
{
    float t = asked[1] / (35.0f * DEGREES);

    (void)tank;
    points[0] = asked[0] + 3.0f * DEGREES;
    if (points[0] > 180.0f * DEGREES)
        points[0] -= 360.0f * DEGREES;
    points[1] = asked[1] <= 0.0f ? asked[1] : 2.0f * atanf(t * .5f / (1.0f - t + t * .8660254f));
    return !blind;
}

int main(int count, char **arguments)
{
    char const *name = count > 1 ? arguments[1] : "";
    float const limits[2] = {-15.0f * DEGREES, 35.0f * DEGREES};

    if (!strcmp(name, "raise"))
    {
        /* the ground 7 degrees under the level, 4.5 m of deck ahead: 55 cm over it */
        struct hull hull = {-.35f, .8f, 0};
        float raise = vr_tank_raise(hull_triangle, &hull);
        float over = (raise + .35f) / (4.5f + vr_tank_back(raise));

        CHECK(raise > .19f && raise < .27f, "raised to see over the deck (%f)", raise);
        CHECK(atanf(over) / DEGREES > 6.7f, "the ground is seen from 7 degrees down (%f)", atanf(over) / DEGREES);
        hull.deck = -.8f;
        CHECK(vr_tank_raise(hull_triangle, &hull) == 0.0f, "no higher than needed");
        hull.roof = 1;
        CHECK(vr_tank_raise(hull_triangle, &hull) == 0.0f, "nor in a hull that is shut higher up too");
    }
    else
    {
        float wanted[2], asked[2], points[2];
        int pitch, yaw;

        for (yaw = -180; yaw <= 180; yaw += 45)
            for (pitch = -15; pitch <= 60; pitch += 5)
            {
                wanted[0] = (float)yaw * DEGREES;
                wanted[1] = (float)pitch * DEGREES;
                CHECK(vr_tank_ask(scorpion, NULL, wanted, limits, asked), "told");
                scorpion(NULL, asked, points);
                CHECK(fabsf(points[1] - wanted[1]) < .1f * DEGREES && cosf(points[0] - wanted[0]) > .99999f,
                    "the gun along the arm at %d, %d: %f, %f", yaw, pitch, points[0] / DEGREES, points[1] / DEGREES);
            }
        wanted[0] = 0.0f;
        wanted[1] = 80.0f * DEGREES;
        vr_tank_ask(scorpion, NULL, wanted, limits, asked);
        CHECK(fabsf(asked[1] - limits[1]) < 1e-4f, "as high as the gun goes (%f)", asked[1] / DEGREES);
        wanted[1] = -40.0f * DEGREES;
        vr_tank_ask(scorpion, NULL, wanted, limits, asked);
        CHECK(fabsf(asked[1] - limits[0]) < 1e-4f, "as low as it goes (%f)", asked[1] / DEGREES);
        blind = 1;
        CHECK(!vr_tank_ask(scorpion, NULL, wanted, limits, asked) && asked[1] == wanted[1], "the arm's own, untold");
    }
    return 0;
}
