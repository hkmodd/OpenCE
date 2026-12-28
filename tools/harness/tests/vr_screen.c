/* a Ghost's hood as its driver's screen (port/linux/game/vr_screen.c), all of it */
#include "harness.h"
#include <math.h>
#include "under_test.inc"

#define DEGREES 0.0174532925f
/* a hood: about a point 7 degrees over the level, 90 cm away, to this far from it each way, with a rib 15 degrees
out, nearer; its halves modelled apart and a hair from each other in the middle */
#define HOOD_RINGS 20
#define HOOD_SECTORS 18

struct hood
{
    float right, left; /* how far each half reaches (degrees; 0: none) */
    float away;
    float gap;
};

static float hood_depth(struct hood const *hood, float out)
{
    float rib = (out - 15.0f * DEGREES) / (4.0f * DEGREES);

    return hood->away - 0.15f * expf(-rib * rib);
}

static void hood_corner(struct hood const *hood, int half, int ring, int sector, float corner[3])
{
    float out = (half ? hood->left : hood->right) * DEGREES * (float)ring / HOOD_RINGS;
    float around = (-90.0f + 180.0f * (float)sector / HOOD_SECTORS) * DEGREES;
    float right = out * cosf(around), high = 7.0f * DEGREES + out * sinf(around), depth = hood_depth(hood, out);

    corner[0] = cosf(high) * cosf(right) * depth;
    corner[1] = (half ? 1.0f : -1.0f) * (cosf(high) * sinf(right) * depth + hood->gap);
    corner[2] = sinf(high) * depth;
}

static int hood_triangle(const void *hull, long index, float corners[3][3])
{
    struct hood const *hood = hull;
    long half = index / (2 * HOOD_RINGS * HOOD_SECTORS), quad = index % (2 * HOOD_RINGS * HOOD_SECTORS) / 2;
    int ring = (int)(quad / HOOD_SECTORS), sector = (int)(quad % HOOD_SECTORS), second = (int)(index & 1);

    if (half > 1)
        return 0;
    if (!((half ? hood->left : hood->right) > 0.0f)) {
        memset(corners, 0, 9 * sizeof(float));
        return 1;
    }
    hood_corner(hood, (int)half, ring, sector, corners[0]);
    hood_corner(hood, (int)half, ring + 1, sector + second, corners[1]);
    hood_corner(hood, (int)half, ring + !second, sector + 1, corners[2]);
    return 1;
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    static struct vr_screen screen;
    struct hood hood = { 30.0f, 30.0f, 0.9f, 0.00003f };
    int index;

    CASE("fit") {
        /* the glass is in the hood: a rim of it all round, its body below, and nothing of it before the glass */
        struct vr_screen_vertex const *edge = &screen.vertices[1 + (VR_SCREEN_RINGS - 1) * VR_SCREEN_SECTORS];
        float widest = 0.0f, lowest = 0.0f, highest = 0.0f;

        CHECK(vr_screen_fit(hood_triangle, &hood, &screen), "a glass");
        for (index = 0; index < VR_SCREEN_SECTORS; index++) {
            float out = sqrtf(edge[index].angle[0] * edge[index].angle[0] + edge[index].angle[1] * edge[index].angle[1]) / DEGREES;

            CHECK(out < 27.2f && fabsf(edge[index].edge) < 0.001f && edge[index].from == 1.0f, "inside the hood's end (%f)", out);
            widest = edge[index].angle[0] > widest ? edge[index].angle[0] : widest;
            lowest = edge[index].angle[1] < lowest ? edge[index].angle[1] : lowest;
            highest = edge[index].angle[1] > highest ? edge[index].angle[1] : highest;
        }
        CHECK(widest / DEGREES > 24.0f && highest / DEGREES > 24.0f, "and wide (%f %f)", widest / DEGREES, highest / DEGREES);
        CHECK(lowest / DEGREES > -15.6f && lowest / DEGREES < -12.5f, "down to the vehicle's body (%f)", lowest / DEGREES);
        for (index = 0; index < 1 + VR_SCREEN_RINGS * VR_SCREEN_SECTORS; index++) {
            struct vr_screen_vertex const *vertex = &screen.vertices[index];
            float away = sqrtf(vertex->place[0] * vertex->place[0] + vertex->place[1] * vertex->place[1] +
                vertex->place[2] * vertex->place[2]);
            float out = sqrtf(vertex->angle[0] * vertex->angle[0] + vertex->angle[1] * vertex->angle[1]);

            CHECK(away < hood_depth(&hood, out) * 0.97f && away > 0.5f, "before the hood (%d: %f of %f)", index, away,
                hood_depth(&hood, out));
        }
        return 0;
    }
    CASE("halves") {
        /* a hood longer on one side: a glass the same on both, within the shorter */
        struct vr_screen_vertex const *edge = &screen.vertices[1 + (VR_SCREEN_RINGS - 1) * VR_SCREEN_SECTORS];

        hood.left = 22.0f;
        CHECK(vr_screen_fit(hood_triangle, &hood, &screen), "a glass");
        for (index = 0; index < VR_SCREEN_SECTORS; index++) {
            struct vr_screen_vertex const *other = &edge[(VR_SCREEN_SECTORS * 3 / 2 - index) % VR_SCREEN_SECTORS];

            CHECK(fabsf(edge[index].angle[0]) < 19.2f * DEGREES, "within the shorter (%f)", edge[index].angle[0] / DEGREES);
            CHECK(fabsf(edge[index].place[1] + other->place[1]) < 1e-4f && fabsf(edge[index].place[2] - other->place[2]) < 1e-4f,
                "the same on both (%d)", index);
        }
        return 0;
    }
    CASE("none") {
        /* no hood, half of one, one too small or too far: no glass */
        hood.right = hood.left = 0.0f;
        CHECK(!vr_screen_fit(hood_triangle, &hood, &screen), "no hood");
        hood.right = 30.0f;
        CHECK(!vr_screen_fit(hood_triangle, &hood, &screen), "half a hood");
        hood.right = hood.left = 13.0f;
        CHECK(!vr_screen_fit(hood_triangle, &hood, &screen), "a small one");
        hood.right = hood.left = 30.0f;
        hood.away = 2.0f;
        CHECK(!vr_screen_fit(hood_triangle, &hood, &screen), "a far one");
        return 0;
    }
    CASE("mesh") {
        CHECK(vr_screen_fit(hood_triangle, &hood, &screen), "a glass");
        for (index = 0; index < VR_SCREEN_INDICES; index += 3) {
            unsigned short const *corner = &screen.indices[index];
            float const *a, *b, *c;

            CHECK(corner[0] < VR_SCREEN_VERTICES && corner[1] < VR_SCREEN_VERTICES && corner[2] < VR_SCREEN_VERTICES, "its own");
            a = screen.vertices[corner[0]].angle, b = screen.vertices[corner[1]].angle, c = screen.vertices[corner[2]].angle;
            CHECK((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) > 0.0f, "all wound one way (%d)", index / 3);
            CHECK((index < VR_SCREEN_GLASS_INDICES) == (screen.vertices[corner[1]].edge > -0.001f), "the glass, then its frame (%d)",
                index / 3);
        }
        return 0;
    }
    CASE("open") {
        float open = 0.0f;

        for (index = 0; index < 50; index++)
            open = vr_screen_open(open, 1, 0.011f);
        CHECK(open > 0.4f && open < 0.6f, "half open in half a second (%f)", open);
        for (index = 0; index < 100; index++)
            open = vr_screen_open(open, 1, 0.011f);
        CHECK(open == 1.0f, "open (%f)", open);
        CHECK(vr_screen_open(open, 0, 0.1f) < 0.8f && vr_screen_open(open, 0, 9.0f) == 0.0f, "closed faster");
        CHECK(vr_screen_open(0.5f, 1, 0.0f) == 0.5f && vr_screen_open(0.5f, 1, -1.0f) == 0.5f, "no time, no change");
        return 0;
    }
    fprintf(stderr, "no case %s\n", case_name);
    return 2;
}
