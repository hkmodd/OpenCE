/* the window's steady picture of the headset's view (port/linux/src/vr_window.c) */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

/* a Rift's left eye: left, right, down, up */
static const float tangents[4] = { -1.06f, 0.88f, -1.12f, 0.9f };
#define ASPECT (16.0f / 9.0f)
#define FRAME (1.0f / 90.0f)

/* yaw (left), pitch (up), roll, in degrees */
static void turned(float yaw, float pitch, float roll, float out[4])
{
    const float d = 3.14159265f / 360.0f;
    const float a[4] = { 0, (float)sin(yaw * d), 0, (float)cos(yaw * d) };
    const float b[4] = { (float)sin(pitch * d), 0, 0, (float)cos(pitch * d) };
    const float c[4] = { 0, 0, (float)sin(roll * d), (float)cos(roll * d) };
    float ab[4];

    vr_quaternion_multiply(a, b, ab);
    vr_quaternion_multiply(ab, c, out);
}

/* where the camera looks in LOCAL: its yaw and pitch, and its roll, in degrees */
static void looks(const float eye[4], float rays[3][3], float out[3])
{
    float ahead[3], right[3];

    vr_rotate(eye, rays[0], ahead);
    vr_rotate(eye, rays[1], right);
    out[0] = (float)atan2(-ahead[0], -ahead[2]) * 57.29578f;
    out[1] = (float)asin(ahead[1]) * 57.29578f;
    out[2] = (float)atan2(right[1], sqrt(right[0] * right[0] + right[2] * right[2])) * 57.29578f;
}

static int inside(float rays[3][3])
{
    int x, y;

    for (x = -1; x <= 1; x += 2)
    {
        for (y = -1; y <= 1; y += 2)
        {
            float r[3];
            int axis;

            for (axis = 0; axis < 3; axis++)
                r[axis] = rays[0][axis] + x * rays[1][axis] + y * rays[2][axis];
            if (r[2] >= 0.0f || r[0] / -r[2] < tangents[0] - 1e-3f || r[0] / -r[2] > tangents[1] + 1e-3f ||
                r[1] / -r[2] < tangents[2] - 1e-3f || r[1] / -r[2] > tangents[3] + 1e-3f)
                return 0;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    char const *name = argc > 1 ? argv[1] : "";
    struct vr_window window;
    float eye[4], rays[3][3], way[3], was[3];
    int frame;

    memset(&window, 0, sizeof(window));
    if (!strcmp(name, "rest"))
    {
        turned(30.0f, 10.0f, 0.0f, eye);
        vr_window_step(&window, eye, tangents, ASPECT, FRAME, rays);
        looks(eye, rays, way);
        CHECK(fabs(way[0] - 30.0f) < 0.1f && fabs(way[1] - 10.0f) < 0.1f, "the eye's own way at once (%.2f %.2f)", way[0], way[1]);
        CHECK(fabs(rays[1][0] / rays[2][1] - ASPECT) < 1e-3f, "square pixels");
        CHECK(rays[1][0] > 0.6f && rays[1][0] < 0.7f, "a view of 60 to 70 degrees (%.3f)", rays[1][0]);
    }
    else if (!strcmp(name, "tremor"))
    {
        float most = 0.0f, eyes = 0.0f;

        /* half a degree at 5 Hz */
        for (frame = 0; frame < 270; frame++)
        {
            float yaw = 0.5f * (float)sin(frame * FRAME * 5.0f * 6.2832f);

            turned(yaw, 0.0f, 0.0f, eye);
            vr_window_step(&window, eye, tangents, ASPECT, FRAME, rays);
            looks(eye, rays, way);
            if (frame > 90)
            {
                most = (float)fmax(most, fabs(way[0]));
                eyes = (float)fmax(eyes, fabs(yaw));
            }
        }
        CHECK(eyes > 0.45f && most < eyes * 0.1f, "a tenth of the tremor at most (%.3f of %.3f)", most, eyes);
    }
    else if (!strcmp(name, "turn"))
    {
        float step = 0.0f;

        /* 90 degrees in half a second, then still */
        for (frame = 0; frame < 180; frame++)
        {
            float yaw = frame < 45 ? frame * 2.0f : 90.0f;

            turned(yaw, 0.0f, 0.0f, eye);
            vr_window_step(&window, eye, tangents, ASPECT, FRAME, rays);
            CHECK(inside(rays), "frame %d leaves the eye's picture", frame);
            looks(eye, rays, way);
            CHECK(way[0] <= yaw + 0.1f, "frame %d ahead of the head", frame);
            if (frame)
            {
                CHECK(way[0] >= was[0] - 0.05f, "frame %d turns back (%.2f from %.2f)", frame, way[0], was[0]);
                step = (float)fmax(step, way[0] - was[0]);
            }
            memcpy(was, way, sizeof(was));
        }
        CHECK(fabs(way[0] - 90.0f) < 0.2f, "it arrives (%.2f)", way[0]);
        CHECK(step < 2.6f, "and never jumps (%.2f degrees in a frame)", step);
    }
    else if (!strcmp(name, "level"))
    {
        for (frame = 0; frame < 90; frame++)
        {
            turned(20.0f, -15.0f, 6.0f, eye);
            vr_window_step(&window, eye, tangents, ASPECT, FRAME, rays);
        }
        looks(eye, rays, way);
        CHECK(fabs(way[2]) < 0.1f && fabs(way[0] - 20.0f) < 0.1f && fabs(way[1] + 15.0f) < 0.1f,
            "the horizon level, the way the same (%.2f %.2f %.2f)", way[0], way[1], way[2]);
        /* a head on its side: as level as the picture allows */
        for (frame = 0; frame < 90; frame++)
        {
            turned(20.0f, 0.0f, 70.0f, eye);
            vr_window_step(&window, eye, tangents, ASPECT, FRAME, rays);
            CHECK(inside(rays), "frame %d leaves the eye's picture", frame);
        }
        /* straight up and over, where no horizon is */
        memset(&window, 0, sizeof(window));
        for (frame = 0; frame < 120; frame++)
        {
            turned(0.0f, 60.0f + frame * 0.5f, 0.0f, eye);
            vr_window_step(&window, eye, tangents, ASPECT, FRAME, rays);
            CHECK(inside(rays), "frame %d leaves the eye's picture", frame);
            CHECK(rays[2][1] > 0.25f, "frame %d turned about (%.2f)", frame, rays[2][1]);
        }
    }
    else if (!strcmp(name, "reset"))
    {
        turned(0.0f, 0.0f, 0.0f, eye);
        for (frame = 0; frame < 30; frame++)
            vr_window_step(&window, eye, tangents, ASPECT, FRAME, rays);
        turned(120.0f, 0.0f, 0.0f, eye);
        vr_window_step(&window, eye, tangents, ASPECT, FRAME, rays);
        looks(eye, rays, way);
        CHECK(fabs(way[0] - 120.0f) < 0.1f, "a view reset is there at once (%.2f)", way[0]);
    }
    else
    {
        CHECK(0, "no such case");
    }
    return 0;
}
