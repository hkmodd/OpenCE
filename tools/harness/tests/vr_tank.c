#include <math.h>
#include <string.h>
#include "harness.h"
/* A tank's driver's eyes over the hull and its gun along the arm
(port/linux/game/vr_tank.c). Metres and radians, from the eyes. */
typedef int (*vr_screen_triangle)(const void *hull, long index, float corners[3][3]);
#include "under_test.inc"
/* (vr_view.c's: where a tank's shots go) */
#define NONE (-1)
static struct { int stereo, tank_shoots, seat_view, seat_world; long unit_index; } vr_view;
#include "shot_from_gun.inc"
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

/* a gun that loads in 4 seconds, its tank's frames at 90 Hz; the touches of
a second, by hand and tone */
static struct vr_tank_cannon cannon;
static struct vr_tank_now now;
static struct { int count[2][2]; float most[2][2]; } felt;
static int closed;

/* ground at a height, and how often it was asked */
static int asked_ways;
static int ground(const void *world, const float from[3], const float step[3], float place[3])
{
    float high = *(const float *)world, share = step[2] < 0.0f ? (from[2] - high) / -step[2] : 2.0f;
    int axis;

    asked_ways++;
    if (share > 1.0f)
        return 0;
    for (axis = 0; axis < 3; axis++)
        place[axis] = from[axis] + step[axis] * share;
    return 1;
}
static void frames(int number)
{
    struct vr_tank_touch touches[VR_TANK_TOUCHES];
    int index, count;

    memset(&felt, 0, sizeof(felt));
    closed = 0;
    while (number-- > 0)
    {
        count = vr_tank_cannon_update(&cannon, &now, touches);
        closed += cannon.closes;
        CHECK(count >= 0 && count <= VR_TANK_TOUCHES, "%d touches", count);
        for (index = 0; index < count; index++)
        {
            int other = touches[index].other, low = touches[index].low;

            CHECK(touches[index].strength > 0.0f && touches[index].strength <= 1.0f && touches[index].seconds > 0.0f,
                "a touch of %f for %f", touches[index].strength, touches[index].seconds);
            felt.count[other][low]++;
            if (touches[index].strength > felt.most[other][low])
                felt.most[other][low] = touches[index].strength;
        }
    }
}

static void at_rest(void)
{
    memset(&cannon, 0, sizeof(cannon));
    memset(&now, 0, sizeof(now));
    now.loaded = 1.0f;
    now.loading = 4.0f;
    now.seconds = 1.0f / 90.0f;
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
        /* the driver caught slouching, 18 cm lower: the eyes come to the same place, and not to none */
        over = raise;
        hull.deck = -.17f;
        raise = vr_tank_raise(hull_triangle, &hull);
        CHECK(raise > over + .16f && raise < over + .21f, "raised from a slouch too (%f)", raise);
        hull.deck = -.8f;
        CHECK(vr_tank_raise(hull_triangle, &hull) == 0.0f, "no higher than needed");
        hull.roof = 1;
        CHECK(vr_tank_raise(hull_triangle, &hull) == 0.0f, "nor in a hull that is shut higher up too");
    }
    else if (!strcmp(name, "loads"))
    {
        int tick, ready = 0;

        at_rest();
        frames(180);
        CHECK(!felt.count[0][0] && !felt.count[0][1] && !felt.count[1][0] && !felt.count[1][1],
            "a tank at rest is not felt");
        CHECK(vr_tank_rock(&cannon) == 0.0f, "nor rocks");
        now.loaded = 0.0f;
        frames(1);
        CHECK(felt.most[0][1] == 1.0f && felt.most[1][1] > 0.0f && felt.most[1][1] < 1.0f, "the shot, most in the gun's hand");
        /* (as the game counts: 120 ticks, three frames each) */
        for (tick = 1; tick <= 120; tick++)
        {
            now.loaded = (float)tick / 120.0f;
            frames(3);
            CHECK(cannon.loaded == now.loaded, "the ring is the shell's");
            CHECK(!felt.count[0][0] || tick == 33, "a light touch at tick %d", tick);
            CHECK(!felt.count[0][1] || tick == 111 || tick == 120, "a heavy one at tick %d", tick);
            CHECK(closed == (tick == 102), "the breech at tick %d", tick);
            ready += felt.count[0][0] + felt.count[0][1];
            CHECK((cannon.ready > 0.0f) == (tick == 120), "ready at tick %d", tick);
        }
        CHECK(ready == 3, "the case, the breech, the shell: %d", ready);
        frames(90);
        CHECK(cannon.ready == 0.0f && felt.count[0][0] == 1 && !felt.count[0][1], "its second tick, once");
        frames(90);
        CHECK(!felt.count[0][0], "told once");
        /* a gun with no loader, and one that loads faster than one can */
        at_rest();
        now.loaded = -1.0f;
        frames(10);
        now.loading = 0.5f;
        now.loaded = 1.0f;
        frames(10);
        now.loaded = 0.0f;
        frames(10);
        CHECK(!felt.count[0][1] && vr_tank_rock(&cannon) == 0.0f, "a machine gun is not a cannon");
    }
    else if (!strcmp(name, "marks"))
    {
        int frame, came = 0, teeth;

        at_rest();
        now.points[1] = -0.005f;
        frames(90);
        CHECK(cannon.apart == 0.0f, "one mark while the gun is where the arm is");
        /* the arm 40 degrees to the left at once, the turret after it at 90 a second */
        now.going[0] = now.wanted[0] = 40.0f * DEGREES;
        for (frame = 0; frame < 60; frame++)
        {
            now.points[0] = (float)frame * DEGREES;
            if (now.points[0] > now.going[0])
                now.points[0] = now.going[0];
            frames(1);
            if (frame > 12 && frame < 36)
                CHECK(cannon.apart == 1.0f, "the arm's mark at frame %d (%f)", frame, cannon.apart);
            if (frame > 12 && frame < 36)
                CHECK(!felt.count[0][0], "nothing arrives at frame %d", frame);
            came += felt.count[0][0];
        }
        CHECK(came == 1, "the gun's coming, once (%d)", came);
        CHECK(cannon.apart == 0.0f, "one mark again");
        /* its drive is felt while it turns and not after */
        now.points[0] = 0.0f;
        frames(20);
        for (frame = 0; frame < 30; frame++)
        {
            now.points[0] += DEGREES;
            frames(1);
        }
        CHECK(cannon.turning > 60.0f * DEGREES, "it turns");
        /* (a blow each six degrees of its ring, whatever the frames) */
        teeth = 0;
        for (frame = 0; frame < 60; frame++)
        {
            now.points[0] += DEGREES;
            frames(1);
            teeth += felt.count[0][1];
        }
        CHECK(teeth >= 9 && teeth <= 11, "%d teeth in 60 degrees", teeth);
        frames(45);
        frames(45);
        CHECK(!felt.count[0][1], "a turret that stands is still");
        /* (half a turn about the hull is no jump) */
        at_rest();
        now.points[0] = 179.9f * DEGREES;
        now.going[0] = now.wanted[0] = -179.9f * DEGREES;
        frames(30);
        CHECK(cannon.apart == 0.0f, "behind it too");
        /* the arm past where the gun goes: told once */
        at_rest();
        frames(5);
        now.wanted[1] = 10.0f * DEGREES;
        frames(60);
        CHECK(felt.count[0][0] == 1, "the stop, once (%d)", felt.count[0][0]);
        CHECK(cannon.apart == 0.0f, "the mark is where the gun goes, not the arm");
        /* the engine, in the other hand, while the tank rolls */
        at_rest();
        now.rolls = 11.0f;
        frames(90);
        CHECK(felt.count[1][1] >= 9 && felt.count[1][1] <= 11 && felt.most[1][1] < 0.25f, "a link each 1.1 metres (%d, %f)",
            felt.count[1][1], felt.most[1][1]);
        CHECK(felt.count[0][1] == felt.count[1][1] && felt.most[0][1] < felt.most[1][1], "less in the gun's hand");
        now.rolls = 2.2f;
        frames(90);
        CHECK(felt.count[1][1] >= 1 && felt.count[1][1] <= 3 && felt.most[1][1] < 0.15f, "and slower with the tank (%d)",
            felt.count[1][1]);
        now.rolls = 0.35f;
        frames(360);
        CHECK(!felt.count[1][1], "not at a stand");
    }
    else if (!strcmp(name, "motors"))
    {
        float gun[2] = {0.8f, 1.0f}, other[2] = {0.0f, 0.0f};

        vr_tank_motors(0.1f, 4.0f, 0, gun, other);
        CHECK(gun[0] == 0.8f && other[0] > 0.3f && other[0] < 0.6f && other[1] > other[0], "the shot in both hands");
        gun[0] = 0.0f; gun[1] = 0.75f; other[0] = other[1] = 0.0f;
        vr_tank_motors(1.0f, 4.0f, 1, gun, other);
        CHECK(gun[1] == 0.0f && other[1] == 0.75f, "the machine gun under its own trigger alone");
        gun[1] = 0.75f; other[1] = 0.0f;
        vr_tank_motors(0.1f, 4.0f, 1, gun, other);
        CHECK(gun[1] == 0.75f && other[1] == 0.75f, "both at once");
        gun[1] = 0.6f; other[1] = 0.2f;
        vr_tank_motors(0.6f, 4.0f, 0, gun, other);
        CHECK(gun[1] == 0.6f && other[1] == 0.2f, "another's blow, as the game has it");
        vr_tank_motors(-1.0f, 0.0f, 0, gun, other);
        CHECK(gun[1] == 0.6f && other[1] > 0.3f, "a gun with no loader");
    }
    else if (!strcmp(name, "lands"))
    {
        struct vr_tank_shell shell = {3.333f, 0.0f, 128.0f};
        float const from[3] = {1.0f, 2.0f, 3.0f}, down[3] = {0.8f, 0.0f, -0.6f}, level[3] = {1.0f, 0.0f, 0.0f};
        float place[3], high = 0.0f, fell = 0.0f, went = 0.0f;
        int tick;

        /* (the Scorpion's does not fall: one straight look) */
        CHECK(vr_tank_lands(&shell, ground, &high, from, down, place) && asked_ways == 1, "%d looks", asked_ways);
        CHECK(fabsf(place[0] - 5.0f) < 1e-3f && place[1] == 2.0f && fabsf(place[2]) < 1e-3f, "at %f %f", place[0], place[2]);
        CHECK(!vr_tank_lands(&shell, ground, &high, from, level, place) && fabsf(place[0] - 129.0f) < 1e-2f, "nothing there");
        /* one that falls, tick for tick as projectile_update moves it */
        shell.fall = 0.05f;
        for (tick = 0; 3.0f - fell > 0.0f; tick++)
        {
            fell += shell.fall * ((float)tick + 0.5f);
            went += shell.speed;
        }
        CHECK(vr_tank_lands(&shell, ground, &high, from, level, place), "it lands");
        CHECK(place[0] - 1.0f <= went && place[0] - 1.0f > went - shell.speed, "at %f, by the tick at %f", place[0] - 1.0f,
            went);
        /* and one that ends on its way */
        shell.range = 21.5f;
        CHECK(!vr_tank_lands(&shell, ground, &high, from, level, place), "short of the ground");
        CHECK(place[0] > 22.0f && place[0] < 22.51f, "at its range (%f)", place[0]);
    }
    else if (!strcmp(name, "rock"))
    {
        float most = 0.0f, least = 0.0f;
        int frame;

        at_rest();
        frames(1);
        now.loaded = 0.0f;
        for (frame = 0; frame < 90; frame++)
        {
            float rock;

            frames(1);
            rock = vr_tank_rock(&cannon) / DEGREES;
            CHECK(frame > 5 || rock >= 0.0f, "up at the gun's side first");
            CHECK(frame < 46 || rock == 0.0f, "still after half a second (%f)", rock);
            if (rock > most)
                most = rock;
            if (rock < least)
                least = rock;
        }
        CHECK(most > 0.9f && most < 1.4f && least < -0.2f && least > -0.8f, "%f up, %f back", most, least);
    }
    else if (!strcmp(name, "swing"))
    {
        /* a point 10 m along the gun from 0.3 m over what it turns about */
        float const from[2] = {30.0f * DEGREES, 10.0f * DEGREES}, to[2] = {-50.0f * DEGREES, -5.0f * DEGREES};
        float place[3], ways[2][3];
        int side;

        for (side = 0; side < 2; side++)
        {
            float const *way = side ? to : from;

            ways[side][0] = (10.0f * cosf(way[1]) - .3f * sinf(way[1])) * cosf(way[0]);
            ways[side][1] = (10.0f * cosf(way[1]) - .3f * sinf(way[1])) * sinf(way[0]);
            ways[side][2] = 10.0f * sinf(way[1]) + .3f * cosf(way[1]);
        }
        memcpy(place, ways[0], sizeof(place));
        vr_tank_swing(from, to, place);
        CHECK(fabsf(place[0] - ways[1][0]) < 1e-4f && fabsf(place[1] - ways[1][1]) < 1e-4f &&
            fabsf(place[2] - ways[1][2]) < 1e-4f, "%f %f %f", place[0], place[1], place[2]);
    }
    else if (!strcmp(name, "shot"))
    {
        vr_view.unit_index = 7;
        vr_view.seat_view = vr_view.seat_world = vr_view.tank_shoots = 1;
        for (vr_view.stereo = 0; vr_view.stereo < 2; vr_view.stereo++)
        {
            CHECK(vr_render_shot_from_gun(7), "the reticle's ray is the shell's as the windows are made too (%d)",
                vr_view.stereo);
        }
        CHECK(!vr_render_shot_from_gun(8) && !vr_render_shot_from_gun(NONE), "no other's");
        vr_view.tank_shoots = 0;
        CHECK(!vr_render_shot_from_gun(7), "nor on a flat screen");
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
