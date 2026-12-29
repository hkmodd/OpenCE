/* A tank's driver shut in under the hatch (port/linux/game/vr_hatch.c). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "under_test.inc"

#define CHECK(true, ...) do { if (!(true)) { printf("line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); return 1; } } while (0)

static struct vr_hatch hatch;
static struct vr_hatch_now now;

/* so many seconds at 90 frames a second; how many times the hatch moved */
static int after(float seconds)
{
    int moved = 0, frame;

    for (frame = 0; frame < (int)(seconds * 90.0f + 0.5f); frame++)
    {
        moved += vr_hatch_update(&hatch, &now);
        now.pressed = 0;
    }
    return moved;
}

static void sat(void)
{
    memset(&hatch, 0, sizeof(hatch));
    memset(&now, 0, sizeof(now));
    now.seconds = 1.0f / 90.0f;
    now.hand = -0.4f;
    now.hand_valid = 1;
    after(1.0f);
}

/* how often a ray from a place meets the shell's triangles, and the last's part */
static int meets(const struct vr_hatch_vertex *vertices, const unsigned short *indices, const float way[3], int *part)
{
    int index, count = 0;

    for (index = 0; index < VR_HATCH_INDICES; index += 3)
    {
        const float *a = vertices[indices[index]].place, *b = vertices[indices[index + 1]].place;
        const float *c = vertices[indices[index + 2]].place;
        float e[3], f[3], p[3], q[3], at, u, v, det;
        int axis;

        for (axis = 0; axis < 3; axis++)
        {
            e[axis] = b[axis] - a[axis];
            f[axis] = c[axis] - a[axis];
        }
        p[0] = way[1] * f[2] - way[2] * f[1]; p[1] = way[2] * f[0] - way[0] * f[2]; p[2] = way[0] * f[1] - way[1] * f[0];
        det = e[0] * p[0] + e[1] * p[1] + e[2] * p[2];
        if (fabsf(det) < 1e-12f)
            continue;
        u = -(a[0] * p[0] + a[1] * p[1] + a[2] * p[2]) / det;
        q[0] = -a[1] * e[2] + a[2] * e[1]; q[1] = -a[2] * e[0] + a[0] * e[2]; q[2] = -a[0] * e[1] + a[1] * e[0];
        v = (way[0] * q[0] + way[1] * q[1] + way[2] * q[2]) / det;
        at = (f[0] * q[0] + f[1] * q[1] + f[2] * q[2]) / det;
        if (u < 0.0f || v < 0.0f || u + v > 1.0f || at <= 0.0f)
            continue;
        count++;
        *part = (int)vertices[indices[index]].part;
    }
    return count;
}

int main(int count, char **arguments)
{
    char const *name = count > 1 ? arguments[1] : "";

    if (!strcmp(name, "duck"))
    {
        sat();
        CHECK(!after(5.0f) && !hatch.shut, "nothing of itself");
        now.head[2] = -0.16f;
        CHECK(!after(0.1f), "not at a nod");
        now.head[2] = 0.0f;
        after(1.0f);
        now.head[2] = -0.16f;
        CHECK(after(0.3f) == 1 && hatch.shut, "a duck shuts it");
        CHECK(!after(3.0f) && hatch.shut, "however long it lasts");
        now.head[2] = 0.02f;
        CHECK(!after(5.0f) && hatch.shut, "straight again, still shut");
        now.head[2] = 0.15f;
        CHECK(after(0.3f) == 1 && !hatch.shut, "and on the toes open");
        now.head[2] = 0.0f;
        CHECK(!after(5.0f), "down from them, open");
        /* a lean to the controls goes down as far, and further aside */
        now.head[1] = 0.35f;
        now.head[2] = -0.15f;
        CHECK(!after(2.0f), "a lean is no duck");
        /* a slouch: slow */
        sat();
        for (count = 0; count < 200; count++)
        {
            now.head[2] = -0.001f * (float)count;
            CHECK(!after(0.1f), "a slouch, at %d mm", count);
        }
    }
    else if (!strcmp(name, "hand"))
    {
        sat();
        now.hand = 0.25f;
        now.hand_shut = 1;
        CHECK(!after(1.0f), "a hand on it");
        now.hand = 0.10f;
        CHECK(!after(0.5f), "pulled a little");
        now.hand = 0.0f;
        CHECK(after(0.5f) == 1 && hatch.shut, "pulled shut");
        now.hand_shut = 0;
        now.hand = 0.20f;
        CHECK(after(2.0f) == 1 && !hatch.shut, "pushed open, once");
        /* a fist made low and lifted takes hold of nothing */
        sat();
        now.hand_shut = 1;
        after(0.1f);
        now.hand = 0.3f;
        after(0.5f);
        now.hand = -0.7f;
        CHECK(!after(0.5f), "a fist from below pulls nothing");
        /* nor does one not seen */
        sat();
        now.hand_valid = 0;
        now.hand_shut = 1;
        now.hand = 0.3f;
        after(0.5f);
        now.hand = -0.3f;
        CHECK(!after(0.5f), "nor one not seen");
    }
    else if (!strcmp(name, "button"))
    {
        sat();
        now.pressed = 1;
        CHECK(after(0.1f) == 1 && hatch.shut, "a press shuts it");
        now.pressed = 1;
        CHECK(!after(0.1f), "not again as it moves");
        CHECK(!after(0.1f) && hatch.lit == 0.0f, "dark at first");
        after(0.6f);
        CHECK(hatch.lit > 0.2f && hatch.lit < 0.8f, "coming on (%f)", hatch.lit);
        after(1.0f);
        CHECK(hatch.lit == 1.0f, "lit");
        now.pressed = 1;
        CHECK(after(0.1f) == 1 && !hatch.shut && hatch.lit == 0.0f, "and opens it");
    }
    else if (!strcmp(name, "low"))
    {
        /* boarded standing, then on a chair: shut once, and it can be kept open */
        sat();
        now.head[2] = -0.40f;
        CHECK(after(0.5f) == 1 && hatch.shut, "sitting down shuts it");
        after(2.0f);
        now.pressed = 1;
        CHECK(after(0.1f) == 1 && !hatch.shut, "the button opens it");
        CHECK(!after(5.0f) && !hatch.shut, "and it stays open");
        now.head[2] = -0.56f;
        CHECK(after(0.5f) == 1 && hatch.shut, "a duck from there shuts it");
        now.head[2] = -0.40f;
        after(2.0f);
        now.hand = -0.20f;
        CHECK(after(0.5f) == 1 && !hatch.shut, "a hand at the roof as they sit opens it");
        /* a recentre: begun again as it is, shut or not */
        sat();
        now.head[2] = 0.20f;
        after(10.0f);
        now.head[2] = 0.0f;
        hatch.begun = 0;
        CHECK(!after(5.0f), "a recentre is no duck");
    }
    else if (!strcmp(name, "shell"))
    {
        static struct vr_hatch_vertex vertices[VR_HATCH_VERTICES];
        static unsigned short indices[VR_HATCH_INDICES];
        int index, turn, high, part = -1;

        vr_hatch_shell(vertices, indices);
        for (index = 0; index < VR_HATCH_INDICES; index++)
            CHECK(indices[index] < VR_HATCH_VERTICES, "index %d", index);
        /* the driver sees nothing past it: a wall every way, the panel's face over all where it is, glass above */
        for (turn = 0; turn < 72; turn++)
        {
            for (high = -88; high <= 88; high += 4)
            {
                float yaw = ((float)turn * 5.0f + 1.3f) * 0.0174533f, pitch = (float)high * 0.0174533f;
                float way[3];

                way[0] = cosf(yaw) * cosf(pitch);
                way[1] = sinf(yaw) * cosf(pitch);
                way[2] = sinf(pitch);
                CHECK(meets(vertices, indices, way, &part) > 0, "a hole at %d, %d", turn * 5, high);
                CHECK(high < 0 || part == _vr_hatch_glass, "not glass at %d, %d (%d)", turn * 5, high, part);
            }
        }
        {
            float const face[3] = {0.61f, 0.05f, -0.48f}, floor_way[3] = {0.05f, 0.05f, -1.0f};

            CHECK(meets(vertices, indices, face, &part) > 0 && part == _vr_hatch_panel, "the panel ahead (%d)", part);
            CHECK(meets(vertices, indices, floor_way, &part) > 0 && part == _vr_hatch_metal, "the floor (%d)", part);
        }
        for (index = 0; index < VR_HATCH_VERTICES; index++)
            CHECK(vertices[index].part != _vr_hatch_glass || vertices[index].place[2] >= -0.341f, "glass at %f",
                vertices[index].place[2]);
    }
    else
    {
        printf("no case %s\n", name);
        return 2;
    }
    return 0;
}
