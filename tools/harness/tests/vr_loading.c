/* the ring of a level's loading in the headset (port/linux/src/vr_loading.c) */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

#define DEGREE 0.0174532925f

/* a head at (1, 1.6, 2), turned `yaw` to the left, then `pitch` up, then `roll` */
static struct vr_pose head_at(float yaw, float pitch, float roll)
{
    struct vr_pose head;
    float turn[4] = { 0.0f, 0.0f, 0.0f, 1.0f }, tilt[4] = { 0.0f, 0.0f, 0.0f, 1.0f }, lean[4] = { 0.0f, 0.0f, 0.0f, 1.0f }, both[4];

    turn[1] = sinf(yaw * DEGREE * 0.5f); turn[3] = cosf(yaw * DEGREE * 0.5f);
    tilt[0] = sinf(pitch * DEGREE * 0.5f); tilt[3] = cosf(pitch * DEGREE * 0.5f);
    lean[2] = sinf(roll * DEGREE * 0.5f); lean[3] = cosf(roll * DEGREE * 0.5f);
    vr_quaternion_multiply(turn, tilt, both);
    vr_quaternion_multiply(both, lean, head.orientation);
    head.position[0] = 1.0f; head.position[1] = 1.6f; head.position[2] = 2.0f;
    return head;
}

/* a place of the ring's (in its own axes and radii), in the eye's axes, metres */
static void from_eye(struct vr_loading const *loading, struct vr_pose const *eye, float const at[3], float out[3])
{
    float metres[3], world[3], back[4];
    int axis;

    for (axis = 0; axis < 3; axis++)
        metres[axis] = at[axis] * VR_LOADING_RADIUS;
    vr_rotate(loading->ring.orientation, metres, world);
    for (axis = 0; axis < 3; axis++)
    {
        world[axis] += loading->ring.position[axis] - eye->position[axis];
        back[axis] = -eye->orientation[axis];
    }
    back[3] = eye->orientation[3];
    vr_rotate(back, world, out);
}

static void place_case(void)
{
    int yaw, tilt;

    for (yaw = -180; yaw < 180; yaw += 30)
    {
        for (tilt = -40; tilt <= 40; tilt += 20)
        {
            struct vr_loading loading;
            struct vr_pose head = head_at((float)yaw, (float)tilt, (float)tilt * 0.5f), level = head_at((float)yaw, 0.0f, 0.0f);
            float const up[3] = { 0.0f, 1.0f, 0.0f }, axle[3] = { 0.0f, 0.0f, 1.0f };
            float world[3], way[3];
            int step;

            memset(&loading, 0, sizeof(loading));
            vr_loading_step(&loading, &head, 0.0f, 0.0f);
            vr_rotate(loading.ring.orientation, up, world);
            CHECK(world[1] > 0.9f, "it stands, however the head is tilted (%.2f, yaw %d tilt %d)", world[1], yaw, tilt);
            /* all of it is in view ahead: a Rift's eyes see 40 degrees each way */
            for (step = 0; step < 72; step++)
            {
                float rim[3], seen[3];

                rim[0] = 1.03f * sinf(step * 5.0f * DEGREE); rim[1] = 1.03f * cosf(step * 5.0f * DEGREE); rim[2] = 0.1f;
                from_eye(&loading, &level, rim, seen);
                CHECK(seen[2] < 0.0f && fabs(seen[0]) < 0.6f * -seen[2] && fabs(seen[1]) < 0.6f * -seen[2],
                    "its rim is in view (%.2f %.2f %.2f)", seen[0], seen[1], seen[2]);
            }
            /* neither edge on nor flat on: its inside is seen, and its outside */
            vr_rotate(loading.ring.orientation, axle, world);
            for (step = 0; step < 3; step++)
                way[step] = (loading.ring.position[step] - head.position[step]) / VR_LOADING_FAR;
            CHECK(fabs(world[0] * way[0] + world[1] * way[1] + world[2] * way[2]) > 0.5f &&
                fabs(world[0] * way[0] + world[1] * way[1] + world[2] * way[2]) < 0.9f, "it is seen aslant");
            /* and there it stays, wherever the head goes */
            {
                struct vr_pose was = loading.ring;

                head = head_at((float)yaw + 90.0f, 20.0f, 0.0f);
                vr_loading_step(&loading, &head, 0.5f, 0.1f);
                CHECK(!memcmp(&was, &loading.ring, sizeof(was)), "it does not follow the head");
            }
        }
    }
}

static void built_case(void)
{
    struct vr_loading loading, other;
    struct vr_pose head = head_at(0.0f, 0.0f, 0.0f);
    float last = 0.0f;
    int step;

    memset(&loading, 0, sizeof(loading));
    memset(&other, 0, sizeof(other));
    vr_loading_step(&loading, &head, 0.2f, 0.0f);
    CHECK(loading.built == 0.0f, "nothing at first");
    for (step = 0; step < 60; step++)
    {
        /* (the band wobbles about its place: a ring does not come undone) */
        vr_loading_step(&loading, &head, 0.5f + 0.04f * sinf((float)step), 1.0f / 60.0f);
        CHECK(loading.built >= last, "never back");
        last = loading.built;
    }
    CHECK(last > 0.48f && last < 0.55f, "it follows (%.3f)", last);
    memset(&loading, 0, sizeof(loading));
    vr_loading_step(&loading, &head, 0.0f, 0.0f);
    vr_loading_step(&other, &head, 0.0f, 0.0f);
    for (step = 0; step < 20; step++)
        vr_loading_step(&loading, &head, 0.8f, 0.01f);
    vr_loading_step(&other, &head, 0.8f, 0.2f);
    CHECK(fabs(loading.built - other.built) < 0.001f, "as far in as long, whatever the frames (%.3f %.3f)", loading.built, other.built);
    vr_loading_step(&loading, &head, 1.0f, 0.001f);
    CHECK(loading.built == 1.0f, "whole at the end");
}

static void leave_case(void)
{
    struct vr_loading loading;
    struct vr_pose head = head_at(0.0f, 0.0f, 0.0f), turned = head_at(90.0f, 0.0f, 0.0f);
    float left, last = 1.0f, seconds = 0.0f;

    memset(&loading, 0, sizeof(loading));
    CHECK(vr_loading_leave(&loading, 0.01f) == 0.0f, "no load, no ring");
    vr_loading_step(&loading, &head, 1.0f, 0.1f);
    /* the game's first frame can be long in coming: it is whole in that still */
    CHECK(vr_loading_leave(&loading, 3.0f) == 1.0f, "whole over the first frame");
    while ((left = vr_loading_leave(&loading, 1.0f / 90.0f)) > 0.0f && seconds < 5.0f)
    {
        CHECK(left <= last && last - left < 0.05f, "it goes smoothly");
        last = left;
        seconds += 1.0f / 90.0f;
    }
    CHECK(seconds > 0.4f && seconds < 1.2f && !loading.on, "and is gone in a second (%.2f)", seconds);
    vr_loading_step(&loading, &head, 1.0f, 0.1f);
    vr_loading_leave(&loading, 0.1f);
    CHECK(vr_loading_leave(&loading, 0.6f) > 0.9f, "a long frame does not take it away");
    vr_loading_step(&loading, &turned, 0.1f, 0.1f);
    CHECK(loading.on && !loading.leaving && loading.built < 0.5f && loading.ring.position[0] < -50.0f,
        "another load as it goes begins anew, ahead (%.2f, %.1f)", loading.built, loading.ring.position[0]);
}

static void rays_case(void)
{
    float const tangents[4] = { -1.1f, 0.95f, -1.2f, 0.9f };
    struct vr_loading loading;
    struct vr_pose head = head_at(20.0f, 5.0f, 0.0f), eye = head_at(32.0f, -6.0f, 11.0f);
    int step;

    memset(&loading, 0, sizeof(loading));
    vr_loading_step(&loading, &head, 0.5f, 0.0f);
    eye.position[0] += 0.4f;
    for (step = 0; step < 36; step++)
    {
        float rim[3], seen[3], place[3], rays[3][3], x, y, along = 0.0f, off = 0.0f;
        int axis;

        rim[0] = sinf(step * 10.0f * DEGREE); rim[1] = cosf(step * 10.0f * DEGREE); rim[2] = -0.05f;
        from_eye(&loading, &eye, rim, seen);
        x = (seen[0] / -seen[2] - tangents[0]) / (tangents[1] - tangents[0]);
        y = (tangents[3] - seen[1] / -seen[2]) / (tangents[3] - tangents[2]);
        vr_loading_rays(&loading, &eye, tangents, place, rays);
        along = -seen[2] / VR_LOADING_RADIUS;
        for (axis = 0; axis < 3; axis++)
            off += (float)fabs(place[axis] + along * (rays[0][axis] + x * rays[1][axis] + y * rays[2][axis]) - rim[axis]);
        CHECK(off < 0.001f, "the pixel that sees a place of the rim looks at it (%d: %.4f)", step, off);
    }
}

int main(int argc, char **argv)
{
    char const *name = argc > 1 ? argv[1] : "";

    if (!strcmp(name, "place")) place_case();
    else if (!strcmp(name, "built")) built_case();
    else if (!strcmp(name, "leave")) leave_case();
    else if (!strcmp(name, "rays")) rays_case();
    else CHECK(0, "no such case");
    return 0;
}
