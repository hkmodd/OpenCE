/* hands and weapons that stop at what is solid (port/linux/src/vr_solid.c): in worlds of a few faces, that the drawn
   hand is the real one bit for bit while it touches nothing, stops, slides, turns aside, never reaches the other side
   of anything however fast it goes, does not tremble, and goes back to the real one without a jump. "play" is a filter:
   a recorded player's hands on its standard input, how far each frame's drawn ones are from them out */
#include "harness.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "under_test.inc"

#define EXPECT(condition) CHECK(condition, "%s", #condition)
#define PERIOD (1.0f / 90.0f)
#define DEGREES 57.29578f
#define MOST 64

static struct vr_solid_face faces[MOST];
static struct vr_solid_edge edges[MOST];
static struct vr_solid_frame frame;
static struct vr_solid solid;
static struct vr_solid_result results[2];
static int lines;
/* (a face this far over a point is not the one it is in) */
static float behind = 0.05f;

/* ---------- the world */

static void face(float const *a, float const *b, float const *c, float const *d)
{
    struct vr_solid_face *f = &faces[frame.world.face_count++];
    float const *corners[4] = { a, b, c, d };
    float u[3], v[3], length;
    int i, k;

    memset(f, 0, sizeof(*f));
    f->count = 4;
    for (i = 0; i < 4; i++)
        memcpy(f->corners[i], corners[i], sizeof(f->corners[i]));
    for (k = 0; k < 3; k++)
    {
        u[k] = b[k] - a[k];
        v[k] = c[k] - a[k];
    }
    f->normal[0] = u[1] * v[2] - u[2] * v[1];
    f->normal[1] = u[2] * v[0] - u[0] * v[2];
    f->normal[2] = u[0] * v[1] - u[1] * v[0];
    length = sqrtf(f->normal[0] * f->normal[0] + f->normal[1] * f->normal[1] + f->normal[2] * f->normal[2]);
    for (k = 0; k < 3; k++)
        f->normal[k] /= length;
    f->distance = f->normal[0] * a[0] + f->normal[1] * a[1] + f->normal[2] * a[2];
    f->what = 7;
    vr_solid_face_bound(f);
}

static void edge(float const *a, float const *b)
{
    struct vr_solid_edge *e = &edges[frame.world.edge_count++];

    memcpy(e->a, a, sizeof(e->a));
    memcpy(e->b, b, sizeof(e->b));
    e->what = 7;
}

/* a box, solid inside */
static void box(float x0, float y0, float z0, float x1, float y1, float z1)
{
    float c[8][3];
    int i, axis;
    static int const sides[6][4] = { { 0, 4, 6, 2 }, { 1, 3, 7, 5 }, { 0, 1, 5, 4 }, { 2, 6, 7, 3 }, { 0, 2, 3, 1 },
        { 4, 5, 7, 6 } };

    for (i = 0; i < 8; i++)
    {
        c[i][0] = i & 1 ? x1 : x0;
        c[i][1] = i & 2 ? y1 : y0;
        c[i][2] = i & 4 ? z1 : z0;
    }
    for (i = 0; i < 6; i++)
        face(c[sides[i][0]], c[sides[i][1]], c[sides[i][2]], c[sides[i][3]]);
    for (i = 0; i < 8; i++)
        for (axis = 1; axis < 8; axis *= 2)
            if (!(i & axis))
                edge(c[i], c[i | axis]);
}

/* the wall at z = -`at`, facing the player at the origin */
static void wall(float at)
{
    float a[3] = { -4, -4, -at }, b[3] = { 4, -4, -at }, c[3] = { 4, 4, -at }, d[3] = { -4, 4, -at };

    face(a, b, c, d);
}

static int clear_line(void *context, float const from[3], float const to[3])
{
    int i, k;

    (void)context;
    lines++;
    for (i = 0; i < frame.world.face_count; i++)
    {
        struct vr_solid_face const *f = &faces[i];
        float d0 = vr_solid_dot(f->normal, from) - f->distance, d1 = vr_solid_dot(f->normal, to) - f->distance, at[3];

        if (d0 < 0.0f || d1 >= 0.0f)
            continue;
        for (k = 0; k < 3; k++)
            at[k] = from[k] + (to[k] - from[k]) * d0 / (d0 - d1);
        if (vr_solid_over(f, at))
            return 0;
    }
    return 1;
}

/* ---------- the hands */

static void start(void)
{
    memset(&frame, 0, sizeof(frame));
    memset(&solid, 0, sizeof(solid));
    frame.seconds = PERIOD;
    frame.world.faces = faces;
    frame.world.edges = edges;
    frame.world.clear = clear_line;
}

static void fist(int hand)
{
    struct vr_solid_hand *h = &frame.hands[hand];

    h->on = 1;
    h->yields = 1.0f;
    h->shape.count = 1;
    memset(h->shape.rods, 0, sizeof(h->shape.rods));
    h->shape.rods[0].radius = 0.045f;
    memset(&h->real, 0, sizeof(h->real));
    h->real.turn[3] = 1.0f;
}

/* ... with a barrel ahead of it (and a little over it) */
static void gun(int hand, float length)
{
    struct vr_solid_rod *rod = &frame.hands[hand].shape.rods[1];

    fist(hand);
    frame.hands[hand].shape.count = 2;
    rod->a[1] = rod->b[1] = 0.08f;
    rod->a[2] = -length;
    rod->b[2] = 0.05f;
    rod->radius = 0.025f;
}

/* ... and a body under the barrel, as tall as a pistol's */
static void tall_gun(int hand, float length)
{
    struct vr_solid_rod *rod = &frame.hands[hand].shape.rods[2];

    gun(hand, length);
    frame.hands[hand].shape.count = 4;
    rod[0] = rod[1] = rod[-1];
    rod[0].a[1] = rod[0].b[1] = 0.03f;
    rod[1].a[1] = rod[1].b[1] = -0.04f;
}

/* a bare one, its forearm behind it down the grip's wrist */
static void bare(int hand)
{
    struct vr_solid_rod *arm = &frame.hands[hand].shape.rods[1];

    fist(hand);
    frame.hands[hand].shape.count = 2;
    frame.hands[hand].shape.inner = 1;
    arm->a[1] = 0.08f;
    arm->b[1] = 0.26f;
    arm->radius = 0.035f;
}

static void at(int hand, float x, float y, float z)
{
    frame.hands[hand].real.place[0] = x;
    frame.hands[hand].real.place[1] = y;
    frame.hands[hand].real.place[2] = z;
}

/* turned `yaw` to the left and `pitch` up (radians) */
static void aim(int hand, float yaw, float pitch)
{
    float a[4] = { 0, sinf(yaw / 2), 0, cosf(yaw / 2) }, b[4] = { sinf(pitch / 2), 0, 0, cosf(pitch / 2) };

    vr_quaternion_multiply(a, b, frame.hands[hand].real.turn);
}

static float const *drawn(int hand)
{
    return results[hand].drawn.place;
}

static float apart(float const *a, float const *b)
{
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

static float off(int hand)
{
    return apart(drawn(hand), frame.hands[hand].real.place);
}

static float turned(int hand)
{
    return vr_quaternion_angle(results[hand].drawn.turn, frame.hands[hand].real.turn) * DEGREES;
}

/* how deep a drawn hand is in the world: its rods, by points along them, in the faces over them (metres; < 0: out) */
static float deep(int hand)
{
    struct vr_solid_shape const *shape = &frame.hands[hand].shape;
    float most = -1.0f;
    int r, i, step, k;

    for (r = 0; r < shape->count; r++)
    {
        float ends[2][3];

        vr_solid_ends(&results[hand].drawn, &shape->rods[r], ends);
        for (step = 0; step <= 40; step++)
        {
            float p[3];

            for (k = 0; k < 3; k++)
                p[k] = ends[0][k] + (ends[1][k] - ends[0][k]) * step / 40.0f;
            for (i = 0; i < frame.world.face_count; i++)
            {
                float d = vr_solid_dot(faces[i].normal, p) - faces[i].distance;

                if (d > -behind && vr_solid_over(&faces[i], p) && shape->rods[r].radius - d > most)
                    most = shape->rods[r].radius - d;
            }
        }
    }
    return most;
}

static void step(void)
{
    vr_solid_update(&solid, &frame, results);
}

/* how fast the drawn hand goes at the most (metres a second, a turn of its muzzle too), from one step to the next */
static struct vr_solid_pose was[2];
static float quickest(int hand)
{
    float tip[3] = { 0, 0, -0.3f }, a[3], b[3], from_place = apart(drawn(hand), was[hand].place);

    vr_rotate(results[hand].drawn.turn, tip, a);
    vr_rotate(was[hand].turn, tip, b);
    was[hand] = results[hand].drawn;
    return (from_place + apart(a, b)) / PERIOD;
}

/* how far apart the two drawn hands are, their rods' sides (metres; < 0: one in the other); and the held ones */
static float between(void)
{
    struct vr_solid_pose poses[2];

    poses[0] = results[0].drawn;
    poses[1] = results[1].drawn;
    return vr_solid_hands_bounds(frame.hands, poses, 0.0f, NULL, NULL);
}

static float between_held(void)
{
    struct vr_solid_pose poses[2];

    poses[0] = solid.hands[0].held;
    poses[1] = solid.hands[1].held;
    return vr_solid_hands_bounds(frame.hands, poses, 0.0f, NULL, NULL);
}

/* ---------- the cases */

/* nothing near, or near and not touched: the real hand, bit for bit; and no line is looked along again */
static void case_free(void)
{
    int i, before;

    start();
    gun(1, 0.3f);
    fist(0);
    frame.each_other = 1;
    at(0, -0.3f, -0.2f, -0.3f);
    for (i = 0; i < 40; i++)
    {
        at(1, 0.2f + i * 0.001f, -0.2f, -0.3f);
        aim(1, i * 0.01f, -i * 0.02f);
        step();
        EXPECT(!results[0].moved && !results[1].moved && results[1].kind == VR_SOLID_NOTHING);
        EXPECT(!memcmp(&results[1].drawn, &frame.hands[1].real, sizeof(results[1].drawn)));
    }
    wall(1.0f);
    before = lines;
    for (i = 0; i < 40; i++)
    {
        at(1, 0.2f, -0.2f, -0.5f + i * 0.001f);
        aim(1, i * 0.01f, 0.0f);
        step();
        EXPECT(!results[1].moved && !memcmp(&results[1].drawn, &frame.hands[1].real, sizeof(results[1].drawn)));
    }
    EXPECT(lines == before);
}

/* pushed into a wall: at it, beside where the real hand is, felt as it meets it; and with it again as it comes back */
static void case_stops(void)
{
    int i, met = 0;

    start();
    fist(1);
    wall(0.6f);
    for (i = 0; i <= 60; i++)
    {
        at(1, 0.1f, 0.0f, -0.3f - i * 0.01f);
        step();
        EXPECT(deep(1) < 0.0005f);
        if (results[1].met)
        {
            met++;
            EXPECT(results[1].kind == VR_SOLID_WORLD && results[1].what == 7 && results[1].normal[2] > 0.99f);
            EXPECT(results[1].speed > 0.8f && results[1].speed < 1.0f);
        }
    }
    EXPECT(met == 1);
    EXPECT(fabsf(drawn(1)[2] + 0.555f) < 0.001f && fabsf(drawn(1)[0] - 0.1f) < 0.001f);
    for (; i >= 0; i--)
    {
        at(1, 0.1f, 0.0f, -0.3f - i * 0.01f);
        step();
        EXPECT(i > 24 || !results[1].moved);
        EXPECT(!results[1].met);
    }
}

/* along a wall it slides as fast as the real hand, over the seams of a wall of many faces too, and off the end of a
   table and up onto it again */
static void case_slides(void)
{
    int i;

    start();
    fist(1);
    for (i = 0; i < 8; i++)
    {
        float x = -0.8f + i * 0.2f;
        float a[3] = { x, -4, -0.5f }, b[3] = { x + 0.2f, -4, -0.5f }, c[3] = { x + 0.2f, 4, -0.5f }, d[3] = { x, 4, -0.5f };

        face(a, b, c, d);
    }
    at(1, -0.5f, 0.0f, -0.4f);
    step();
    for (i = 0; i <= 100; i++)
    {
        at(1, -0.5f + i * 0.01f, 0.0f, -0.6f);
        step();
        EXPECT(deep(1) < 0.0005f);
        EXPECT(i < 5 || fabsf(drawn(1)[0] - frame.hands[1].real.place[0]) < 0.002f);
        EXPECT(i < 5 || (results[1].slides > 0.85f && results[1].slides < 0.95f && results[1].speed < 0.05f));
    }
    start();
    fist(1);
    box(-0.5f, -0.6f, -1.0f, 0.3f, -0.4f, -0.2f);
    at(1, 0.0f, -0.3f, -0.5f);
    step();
    for (i = 0; i <= 60; i++)
    {
        at(1, i * 0.01f, -0.42f, -0.5f);
        step();
        EXPECT(deep(1) < 0.0005f);
        EXPECT(i < 5 || i > 29 || fabsf(drawn(1)[0] - frame.hands[1].real.place[0]) < 0.002f);
    }
    EXPECT(!results[1].moved);
}

/* a fist and a rifle go no further than a wall of a centimetre, however fast */
static void case_tunnels(void)
{
    float speed;
    int i, pass;

    for (pass = 0; pass < 2; pass++)
    {
        behind = 0.009f;
        for (speed = 1.0f; speed <= 16.0f; speed *= 2.0f)
        {
            start();
            if (pass)
                gun(1, 0.6f);
            else
                fist(1);
            box(-1.0f, -1.0f, -0.81f, 1.0f, 1.0f, -0.80f);
            at(1, 0.0f, 0.0f, -0.1f);
            step();
            for (i = 1; i * speed * PERIOD < 1.2f; i++)
            {
                at(1, 0.0f, 0.0f, -0.1f - i * speed * PERIOD);
                step();
                EXPECT(deep(1) < 0.002f && drawn(1)[2] > -0.80f);
            }
        }
        /* (and turned at a post, the barrel stays on the side it came to it on) */
        behind = 0.019f;
        for (speed = 2.0f; speed <= 16.0f; speed *= 2.0f)
        {
            start();
            gun(1, 0.6f);
            box(-0.02f, -1.0f, -0.42f, 0.02f, 1.0f, -0.38f);
            at(1, 0.0f, pass ? 0.0f : -0.05f, 0.0f);
            aim(1, -0.6f, 0.0f);
            step();
            for (i = 1; i * speed * PERIOD < 0.75f; i++)
            {
                float ahead[3] = { 0, 0, -1 }, way[3];

                aim(1, -0.6f + i * speed * PERIOD, 0.0f);
                step();
                vr_rotate(results[1].drawn.turn, ahead, way);
                EXPECT(way[0] * 0.4f + drawn(1)[0] > 0.0f && deep(1) < 0.004f);
            }
            EXPECT(turned(1) > 8.0f || off(1) > 0.04f);
        }
    }
}

/* a long barrel straight into a wall is pushed back, at a slant turns aside, all in small steps */
static void case_barrel(void)
{
    float slant;
    int i;

    for (slant = 0.0f; slant < 0.8f; slant += 0.13f)
    {
        float most = 0.0f;

        start();
        gun(1, 1.0f);
        wall(1.2f);
        for (i = 0; i <= 180; i++)
        {
            at(1, 0.0f, 0.0f, -i * 0.005f * 1.1f);
            aim(1, slant, 0.1f);
            step();
            EXPECT(deep(1) < 0.001f);
            if (i)
            {
                float speed = quickest(1);

                most = speed > most ? speed : most;
            }
            else
                quickest(1);
            if (off(1) + turned(1) / DEGREES * 0.45f > 0.25f)
                break;
        }
        /* (the hand goes in at half a metre a second) */
        EXPECT(most < 2.5f);
        EXPECT(i > 60);
        EXPECT(slant > 0.3f ? turned(1) > 5.0f : off(1) > 0.04f);
    }
}

/* held in a wall, still: still; with a hand's tremor: no more than it */
static void case_still(void)
{
    float slant, low[3], high[3];
    int i, k;

    for (slant = 0.0f; slant < 0.8f; slant += 0.13f)
    {
        start();
        gun(1, 0.8f);
        wall(1.0f);
        box(0.25f, -1.0f, -1.0f, 0.5f, 1.0f, -0.5f);
        at(1, 0.0f, 0.0f, 0.0f);
        step();
        for (i = 0; i < 400; i++)
        {
            float ahead[3] = { 0, 0, -0.8f }, way[3], t = i > 200 ? (i - 200) * PERIOD : 0.0f;

            at(1, 0.0006f * sinf(t * 56.0f), 0.0005f * sinf(t * 47.0f), -(i < 40 ? i : 40) * 0.0075f + 0.0006f * sinf(t * 61.0f));
            aim(1, -slant * (i < 40 ? i / 40.0f : 1.0f) + 0.002f * sinf(t * 50.0f), 0.002f * sinf(t * 53.0f));
            step();
            EXPECT(deep(1) < 0.001f);
            vr_rotate(results[1].drawn.turn, ahead, way);
            for (k = 0; k < 3; k++)
                way[k] += drawn(1)[k];
            if (i == 150 || i == 200)
            {
                memcpy(low, way, sizeof(low));
                memcpy(high, way, sizeof(high));
            }
            for (k = 0; k < 3 && i > 150; k++)
            {
                low[k] = way[k] < low[k] ? way[k] : low[k];
                high[k] = way[k] > high[k] ? way[k] : high[k];
            }
            if (i == 199)
                EXPECT(apart(low, high) < 0.0002f);
        }
        /* (the real muzzle's own is 4.6 mm across) */
        EXPECT(apart(low, high) < 0.012f);
    }
}

/* in the corner of a room, and under its ceiling: out of all of them */
static void case_corner(void)
{
    static float const l0[3] = { -0.5f, -4, 4 }, l1[3] = { -0.5f, -4, -4 }, l2[3] = { -0.5f, 4, -4 }, l3[3] = { -0.5f, 4, 4 };
    static float const f0[3] = { -4, -0.7f, 4 }, f1[3] = { 4, -0.7f, 4 }, f2[3] = { 4, -0.7f, -4 }, f3[3] = { -4, -0.7f, -4 };
    int i;

    start();
    gun(1, 0.4f);
    wall(0.8f);
    face(l0, l1, l2, l3);
    face(f0, f1, f2, f3);
    for (i = 0; i <= 80; i++)
    {
        at(1, -i * 0.007f, -i * 0.009f, -i * 0.006f);
        aim(1, 0.3f, -0.2f);
        step();
        EXPECT(deep(1) < 0.0015f);
        EXPECT(i < 70 || !results[1].rejoined);
    }
}

/* the player walks on while the hand is caught behind a post: it lets go, and is seen to go back */
static void case_rejoins(void)
{
    float farthest = 0.0f, most = 0.0f;
    int i, rejoined = 0;

    start();
    fist(1);
    box(0.0f, -1.0f, -0.55f, 0.1f, 1.0f, -0.45f);
    at(1, 0.25f, 0.0f, -0.5f);
    step();
    quickest(1);
    for (i = 0; i < 90; i++)
    {
        float speed;

        at(1, 0.25f - i * 0.01f, 0.0f, -0.5f);
        step();
        speed = quickest(1);
        rejoined += results[1].rejoined;
        farthest = off(1) > farthest ? off(1) : farthest;
        most = speed > most ? speed : most;
    }
    EXPECT(rejoined == 1 && !results[1].moved);
    EXPECT(farthest > 0.28f && farthest < 0.33f);
    EXPECT(most > 1.0f && most < 6.0f);
    /* (the hand in the wall it stops at is left there, however far) */
    start();
    fist(1);
    wall(0.5f);
    for (i = 0; i < 100; i++)
    {
        at(1, 0.0f, 0.0f, -0.3f - i * 0.01f);
        step();
        EXPECT(!results[1].rejoined && deep(1) < 0.0005f);
    }
    EXPECT(off(1) > 0.8f);
}

/* walked ahead by the stick, the room with the player: the hand at a wall stays at the wall */
static void case_walks(void)
{
    int i, k;

    start();
    fist(1);
    wall(1.5f);
    at(1, 0.1f, 0.0f, -0.5f);
    for (i = 0; i < 90; i++)
    {
        step();
        EXPECT(deep(1) < 0.0005f);
        /* (7 m/s for a while, then stopped by the wall) */
        frame.moved[2] = i < 15 ? -0.078f : 0.0f;
        for (k = 0; k < 4; k++)
            faces[0].corners[k][2] -= frame.moved[2];
        faces[0].distance -= frame.moved[2];
        vr_solid_face_bound(&faces[0]);
    }
    EXPECT(fabsf(drawn(1)[2] - (faces[0].corners[0][2] + 0.045f)) < 0.001f && off(1) > 0.1f);
}

/* two weapons crossed: they meet, each gives way by half, and neither is ever on the other's far side */
static void case_crossed(void)
{
    float speed;
    int i;

    for (speed = 0.5f; speed <= 8.0f; speed *= 2.0f)
    {
        float most = 0.0f;

        start();
        frame.each_other = 1;
        tall_gun(0, 0.35f);
        tall_gun(1, 0.35f);
        aim(0, -0.9f, 0.0f);
        aim(1, 0.9f, 0.05f);
        at(0, -0.15f, -0.2f, -0.4f);
        at(1, 0.15f, -0.2f, -0.1f);
        step();
        quickest(1);
        for (i = 0; i * speed * PERIOD < 0.34f; i++)
        {
            at(0, -0.15f, -0.2f, -0.4f + i * speed * PERIOD);
            step();
            EXPECT(between() > -0.002f);
            if (speed < 1.0f)
            {
                float quick = quickest(1);

                most = quick > most ? quick : most;
            }
        }
        EXPECT(results[0].kind == VR_SOLID_OTHER && results[1].kind == VR_SOLID_OTHER);
        EXPECT(results[0].normal[2] < 0.0f && results[1].normal[2] > 0.0f);
        /* (the still hand is moved as much as the one that came) */
        EXPECT(off(1) + turned(1) / DEGREES * 0.45f > 0.02f);
        EXPECT(off(0) + turned(0) / DEGREES * 0.45f > 0.02f);
        EXPECT(most < 1.5f);
        /* (pressed on each other, held still: still, and with a tremor no more than it) */
        quickest(0);
        for (i = 0; i < 200; i++)
        {
            float t = i > 100 ? i * PERIOD : 0.0f;

            at(1, 0.15f + 0.0006f * sinf(t * 56.0f), -0.2f + 0.0006f * sinf(t * 47.0f), -0.1f);
            step();
            EXPECT(between() > -0.002f);
            most = quickest(0);
            EXPECT(i < 40 || i > 100 || most < 0.005f);
            EXPECT(i <= 100 || most < 0.15f);
        }
    }
}

/* hands that have wholly changed sides: both go, at once */
static void case_changed(void)
{
    int i, rejoined = 0;

    start();
    frame.each_other = 1;
    gun(0, 0.35f);
    gun(1, 0.35f);
    for (i = 0; i <= 120; i++)
    {
        at(0, -0.3f + i * 0.005f, -0.2f, -0.3f);
        at(1, 0.3f - i * 0.005f, -0.2f, -0.3f);
        step();
        rejoined += results[0].rejoined + results[1].rejoined;
        EXPECT(results[0].rejoined == results[1].rejoined);
        EXPECT(between_held() > -0.002f);
    }
    EXPECT(rejoined == 2);
    for (i = 0; i < 20; i++)
        step();
    EXPECT(!results[0].moved && !results[1].moved);
}

/* the free hand at a weapon goes over it, and the weapon does not move at all */
static void case_yields(void)
{
    int i;

    start();
    frame.each_other = 1;
    gun(1, 0.5f);
    fist(0);
    frame.hands[1].yields = 0.0f;
    at(1, 0.1f, -0.2f, -0.2f);
    for (i = 0; i < 60; i++)
    {
        at(0, -0.2f + i * 0.005f, -0.12f, -0.45f);
        step();
        EXPECT(!results[1].moved);
        EXPECT(between() > -0.002f);
    }
    EXPECT(off(0) > 0.02f);
    /* what it does needs it in the weapon: it goes there, seen to */
    frame.hands[0].through = 1;
    quickest(0);
    for (i = 0; i < 12; i++)
    {
        step();
        EXPECT(quickest(0) < 3.0f);
        EXPECT(i > 3 || results[0].moved);
    }
    EXPECT(!results[0].moved);
}

/* a bare hand flat on a wall and the weapon brought square onto it: the weapon goes where its hand has it all the same,
and the bare one is not put into the wall */
static void case_pressed(void)
{
    int i;

    start();
    frame.each_other = 1;
    wall(0.6f);
    tall_gun(1, 0.4f);
    fist(0);
    frame.hands[1].yields = 0.0f;
    at(0, 0.0f, 0.0f, -0.55f);
    at(1, 0.0f, 0.0f, 0.1f);
    aim(1, 1.57f, 0.0f);
    step();
    for (i = 0; i < 200; i++)
    {
        at(1, 0.2f, 0.0f, 0.1f - (i < 120 ? i : 120) * 0.005f);
        step();
        EXPECT(!results[1].moved);
        EXPECT(deep(0) < 0.002f);
    }
}

/* taken out in a slot narrower than what is taken out: in both its sides, and it still goes along it and out */
static void case_slot(void)
{
    float first;
    int i;

    start();
    fist(0);
    box(-0.5f, -0.5f, -1.0f, -0.03f, 0.5f, -0.4f);
    box(0.03f, -0.5f, -1.0f, 0.5f, 0.5f, -0.4f);
    at(0, 0.0f, 0.0f, -0.7f);
    step();
    first = deep(0);
    EXPECT(first > 0.01f && first < 0.02f);
    for (i = 0; i < 300; i++)
    {
        at(0, 0.01f * sinf(i * 0.3f), 0.2f * sinf(i * 0.05f), -0.7f);
        step();
        EXPECT(deep(0) < first + 0.012f);
        EXPECT(fabsf(drawn(0)[1] - frame.hands[0].real.place[1]) < 0.01f);
    }
    for (i = 0; i < 100; i++)
    {
        at(0, 0.0f, 0.2f * sinf(300 * 0.05f), -0.7f + i * 0.005f);
        step();
    }
    EXPECT(off(0) < 0.001f);
}

/* caught behind a post, its player going on along a wall their real hand is against: it is back with them there, beside
the wall */
static void case_along(void)
{
    int i, back = 0;

    start();
    fist(0);
    wall(0.6f);
    box(0.2f, -0.5f, -0.6f, 0.3f, 0.5f, -0.3f);
    at(0, 0.0f, 0.0f, -0.4f);
    step();
    for (i = 0; i < 160; i++)
    {
        at(0, i * 0.005f, 0.0f, -0.58f);
        step();
        EXPECT(solid.hands[0].ease > 0.0f || deep(0) < 0.002f);
        back |= results[0].rejoined;
    }
    EXPECT(back);
    EXPECT(off(0) < 0.05f);
}

/* turned at once by the stick, or begun with the hand in a wall: the real hand at once, held only from the open */
static void case_begins(void)
{
    int i;

    start();
    fist(1);
    box(-1.0f, -1.0f, -0.51f, 1.0f, 1.0f, -0.5f);
    at(1, 0.0f, 0.0f, -0.7f);
    for (i = 0; i < 5; i++)
    {
        step();
        EXPECT(!results[1].moved);
    }
    for (i = 0; i <= 40; i++)
    {
        at(1, 0.0f, 0.0f, -0.7f + i * 0.01f);
        step();
        EXPECT(!results[1].moved || i > 19);
    }
    for (i = 0; i <= 40; i++)
    {
        at(1, 0.0f, 0.0f, -0.3f - i * 0.01f);
        step();
        EXPECT(deep(1) < 0.0005f);
    }
    /* (a cut: where the hand is now, with no easing) */
    frame.cut = 1;
    at(1, 0.4f, 0.0f, 0.3f);
    step();
    EXPECT(!results[1].moved);
    frame.cut = 0;
    step();
    EXPECT(!results[1].moved);
    /* a hand lost and seen again starts over too */
    frame.hands[1].on = 0;
    step();
    frame.hands[1].on = 1;
    at(1, 0.4f, 0.0f, -0.3f);
    step();
    EXPECT(!results[1].moved);
    /* no number is not a place */
    frame.hands[1].real.place[1] = (float)NAN;
    step();
    frame.hands[1].real.place[1] = 0.0f;
    for (i = 0; i < 20; i++)
        step();
    EXPECT(!results[1].moved && vr_finite(results[1].drawn.place, 3));
}

/* a long weapon taken out before a wall, and put away again; the forearm goes into the wall, not into the weapon */
static void case_draws(void)
{
    struct vr_solid_rod *arm = &frame.hands[0].shape.rods[1];
    int i;

    start();
    fist(1);
    wall(0.7f);
    at(1, 0.1f, -0.2f, -0.3f);
    step();
    gun(1, 1.0f);
    at(1, 0.1f, -0.2f, -0.3f);
    for (i = 0; i < 60; i++)
    {
        step();
        EXPECT(solid.hands[1].valid);
        EXPECT(i < 15 || deep(1) < 0.001f);
    }
    EXPECT(turned(1) + off(1) * 100.0f > 20.0f && turned(1) < 80.0f);
    fist(1);
    at(1, 0.1f, -0.2f, -0.3f);
    for (i = 0; i < 20; i++)
        step();
    EXPECT(!results[1].moved);
    start();
    frame.each_other = 1;
    gun(1, 0.6f);
    fist(0);
    wall(0.7f);
    frame.hands[0].shape.count = 2;
    frame.hands[0].shape.inner = 1;
    frame.hands[1].yields = 0.0f;
    arm->a[2] = -0.06f;
    arm->b[2] = -0.30f;
    arm->radius = 0.035f;
    at(1, 0.0f, -0.3f, 0.0f);
    at(0, 0.0f, 0.2f, -0.55f);
    step();
    EXPECT(!results[0].moved);
    for (i = 0; i < 90; i++)
    {
        at(0, 0.0f, 0.2f - i * 0.005f, -0.55f + i * 0.004f);
        step();
        EXPECT(between() > -0.002f && !results[1].moved);
    }
    EXPECT(off(0) > 0.02f);
}

/* two weapons waved about among boxes, whatever comes: never in them nor in each other by more than a step's
   curve, and never quicker than the hands and what they slip off give */
static unsigned long seed;
static float any(float low, float high)
{
    seed = (seed * 1103515245UL + 12345UL) & 0x7fffffffUL;
    return low + (high - low) * (float)(seed >> 8 & 0xffff) / 65535.0f;
}

static void case_waved(void)
{
    float deepest = -1.0f, nearest = 1.0f, quick = 0.0f;
    int scene, i, k, h, touched = 0;

    for (scene = 0; scene < 150; scene++)
    {
        float rate[2][6], phase[2][6];

        seed = 77UL + (unsigned long)scene * 9176UL;
        start();
        frame.each_other = 1;
        tall_gun(0, any(0.2f, 0.9f));
        tall_gun(1, any(0.2f, 0.9f));
        for (i = 0; i < 4; i++)
        {
            float x = any(-0.7f, 0.5f), y = any(-0.8f, 0.2f), z = any(-1.2f, -0.6f);

            /* (one after another: a call's arguments have no order) */
            float wide = any(0.06f, 0.5f), high = any(0.06f, 0.5f), thick = any(0.06f, 0.3f);

            box(x, y, z, x + wide, y + high, z + thick);
        }
        for (h = 0; h < 2; h++)
            for (k = 0; k < 6; k++)
            {
                rate[h][k] = any(0.5f, 6.0f);
                phase[h][k] = any(0.0f, 6.28f);
            }
        for (i = 0; i < 400; i++)
        {
            for (h = 0; h < 2; h++)
            {
                /* (from behind, where there is nothing) */
                float t = i * PERIOD, grow = i < 120 ? i / 120.0f : 1.0f;

                at(h, (h ? 0.25f : -0.25f) + 0.22f * grow * sinf(rate[h][0] * t + phase[h][0]),
                    -0.2f + 0.25f * grow * sinf(rate[h][1] * t + phase[h][1]),
                    -0.05f + (1.0f - grow) * 1.5f + 0.35f * grow * sinf(rate[h][2] * t + phase[h][2]));
                aim(h, 0.6f * grow * sinf(rate[h][3] * t + phase[h][3]), 0.5f * grow * sinf(rate[h][4] * t + phase[h][4]));
            }
            step();
            for (h = 0; h < 2; h++)
            {
                float speed = quickest(h);

                touched += results[h].kind != VR_SOLID_NOTHING;
                if (i > 1 && speed > quick)
                    quick = speed;
                /* (what is eased from a jump goes the short way) */
                if (solid.hands[h].ease <= 0.0f && results[h].moved && deep(h) > deepest)
                    deepest = deep(h);
            }
            if (solid.hands[0].ease <= 0.0f && solid.hands[1].ease <= 0.0f && results[0].moved && between() < nearest)
                nearest = between();
        }
    }
    printf("%d touches, %.4f deep, %.4f apart, %.2f m/s\n", touched, deepest, nearest, quick);
    EXPECT(touched > 10000);
    /* (in gaps too narrow for them too, which they may only be turned into) */
    EXPECT(deepest < 0.002f);
    EXPECT(nearest > -0.002f);
    EXPECT(quick < 18.0f);
}

/* rods about a weapon's points */
static void block(float (*points)[3], int *count, float x, float low, float high, float front, float back)
{
    int i;

    for (i = 0; i < 80; i++, (*count)++)
    {
        points[*count][0] = i & 1 ? 0.05f + x : 0.05f - x;
        points[*count][1] = i & 2 ? low : high;
        points[*count][2] = front + (back - front) * (i / 4) / 19.0f;
    }
}

static void case_fits(void)
{
    static float points[400][3];
    static float const offset[3] = { -0.05f, 0.2f, 0.4f }, none[3];
    struct vr_solid_rod rods[3];
    int count = 0, made, i, r;

    /* a pistol: its slide, and its handle under it */
    block(points, &count, 0.025f, -0.17f, -0.10f, -0.62f, -0.34f);
    block(points, &count, 0.022f, -0.37f, -0.10f, -0.50f, -0.36f);
    made = vr_solid_fit(points, count, offset, rods, 3);
    EXPECT(made >= 1 && made <= 3);
    for (r = 0; r < made; r++)
    {
        EXPECT(rods[r].radius > 0.017f && rods[r].radius < 0.036f);
        EXPECT(fabsf(rods[r].a[0]) < 0.003f && rods[r].a[2] >= -0.23f && rods[r].b[2] <= 0.07f);
    }
    /* (the muzzle is a rod's) */
    for (r = 0, i = 0; r < made; r++)
        i |= rods[r].a[2] - rods[r].radius < -0.21f && fabsf(rods[r].a[1] - 0.065f) < 0.03f;
    EXPECT(i);
    /* a rifle: a thin barrel, a tall body behind it, a stock past the shoulder */
    count = 0;
    block(points, &count, 0.015f, -0.15f, -0.11f, -1.5f, -0.7f);
    block(points, &count, 0.04f, -0.32f, -0.04f, -0.7f, 0.3f);
    made = vr_solid_fit(points, count, offset, rods, 3);
    EXPECT(made == 3);
    EXPECT(rods[0].radius < 0.025f && fabsf(rods[0].a[2] + 1.1f) < 0.04f);
    EXPECT(rods[1].a[1] - rods[2].a[1] > 0.12f && rods[1].radius > 0.03f);
    EXPECT(rods[1].b[2] < 0.151f && rods[2].b[2] < 0.151f);
    EXPECT(vr_solid_fit(points, count, offset, rods, 2) >= 1);
    /* nothing of a weapon's size, or no number */
    EXPECT(vr_solid_fit(points, 2, none, rods, 3) == 0);
    for (i = 0; i < count; i++)
        points[i][2] *= 0.01f;
    EXPECT(vr_solid_fit(points, count, none, rods, 3) == 0);
    points[5][1] = (float)NAN;
    EXPECT(vr_solid_fit(points, count, none, rods, 3) == 0);
}

/* a recorded player: each line a frame: the seconds since the last, then of each hand (left, right) whether it is there,
   goes through, how it yields, what it holds (0 nothing, else the barrel's length, metres), its grip and its aim; and
   out, of each hand, how far its drawn one is from it (metres, degrees) and what it touches */
static void case_play(void)
{
    float period, length[2];
    int hand, k, read = 0;

    start();
    while (scanf("%f", &period) == 1)
    {
        for (hand = 0; hand < 2; hand++)
        {
            struct vr_solid_hand *h = &frame.hands[hand];
            struct vr_solid_pose pose;
            float yields;
            int on, through;

            read = scanf("%d %d %f %f", &on, &through, &yields, &length[hand]);
            for (k = 0; k < 7; k++)
                read += scanf("%f", k < 3 ? &pose.place[k] : &pose.turn[k - 3]);
            if (read != 11)
                return;
            if (length[hand] > 0.0f)
                tall_gun(hand, length[hand]);
            else
                bare(hand);
            h->on = on;
            h->through = through;
            h->yields = yields;
            h->real = pose;
        }
        frame.each_other = length[0] > 0.0f || length[1] > 0.0f;
        frame.seconds = period;
        step();
        printf("%.4f %.2f %d %.4f %.2f %d %d\n", off(0), turned(0), results[0].kind, off(1), turned(1), results[1].kind,
            solid.rounds);
    }
}

static struct
{
    char const *name;
    void (*run)(void);
} const cases[] =
{
    { "free", case_free }, { "stops", case_stops }, { "slides", case_slides }, { "tunnels", case_tunnels },
    { "barrel", case_barrel }, { "still", case_still }, { "corner", case_corner }, { "rejoins", case_rejoins },
    { "walks", case_walks }, { "crossed", case_crossed }, { "changed", case_changed }, { "yields", case_yields },
    { "pressed", case_pressed }, { "slot", case_slot }, { "along", case_along },
    { "begins", case_begins }, { "draws", case_draws }, { "waved", case_waved }, { "fits", case_fits }, { "play", case_play },
};

int main(int argc, char **argv)
{
    int i;

    for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++)
    {
        if (argc > 1 && !strcmp(argv[1], cases[i].name))
        {
            cases[i].run();
            return 0;
        }
    }
    return 2;
}
