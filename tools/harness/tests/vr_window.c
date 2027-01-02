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

/* an eye at `side` metres aside of the middle, turned out by `cant` degrees */
static struct vr_window_eye eye_at(float side, float cant, float left, float right)
{
    struct vr_window_eye eye;

    memset(&eye, 0, sizeof(eye));
    turned(20.0f, -5.0f, 3.0f, eye.pose.orientation);
    {
        const float aside[3] = { side, 0.0f, 0.0f };
        float turn[4], both[4];

        vr_rotate(eye.pose.orientation, aside, eye.pose.position);
        turned(-cant, 0.0f, 0.0f, turn);
        vr_quaternion_multiply(eye.pose.orientation, turn, both);
        memcpy(eye.pose.orientation, both, sizeof(both));
    }
    eye.pose.position[1] += 1.6f;
    eye.tangents[0] = left;
    eye.tangents[1] = right;
    eye.tangents[2] = -1.1f;
    eye.tangents[3] = 0.9f;
    return eye;
}

/* a LOCAL point's tangents in an eye, and how far ahead of it it is */
static float seen_by(const struct vr_window_eye *eye, const float point[3], float out[2])
{
    const float *q = eye->pose.orientation;
    const float back[4] = { -q[0], -q[1], -q[2], q[3] };
    float apart[3], way[3];
    int axis;

    for (axis = 0; axis < 3; axis++)
        apart[axis] = point[axis] - eye->pose.position[axis];
    vr_rotate(back, apart, way);
    out[0] = way[0] / -way[2];
    out[1] = way[1] / -way[2];
    return -way[2];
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
    else if (!strcmp(name, "crop"))
    {
        vr_window_crop(tangents, ASPECT, rays);
        CHECK(fabs(rays[1][0] - 0.97f) < 1e-4f && fabs(rays[2][1] - 0.97f / ASPECT) < 1e-4f, "a wide window: all its breadth");
        CHECK(fabs(rays[0][0] + 0.09f) < 1e-4f && fabs(rays[0][1] + 0.11f) < 1e-4f, "about the picture's middle");
        CHECK(inside(rays), "within the picture");
        vr_window_crop(tangents, 0.5f, rays);
        CHECK(fabs(rays[2][1] - 1.01f) < 1e-4f && inside(rays), "a high one: all its height");
    }
    else if (!strcmp(name, "field"))
    {
        struct vr_window_eye left = eye_at(-0.036f, 0.0f, -0.96f, 0.71f), right = eye_at(0.036f, 0.0f, -0.71f, 0.96f);
        float both[4];

        vr_window_field(&right, &left, both);
        CHECK(fabs(both[0] + 0.96f) < 1e-4f && fabs(both[1] - 0.96f) < 1e-4f, "each side as the eye there sees (%.3f %.3f)",
            both[0], both[1]);
        CHECK(both[2] == -1.1f && both[3] == 0.9f, "its own height");
        /* screens turned out by 5 degrees each: 45 degrees are 55 from the other eye */
        left = eye_at(-0.036f, -5.0f, -1.0f, 0.7f);
        right = eye_at(0.036f, 5.0f, -0.7f, 1.0f);
        vr_window_field(&right, &left, both);
        CHECK(fabs(both[0] + tan(55.0 / 57.29578)) < 1e-3f && fabs(both[1] - 1.0f) < 1e-4f, "canted (%.3f %.3f)", both[0],
            both[1]);
        left = eye_at(-0.036f, -60.0f, -1.0f, 0.7f);
        vr_window_field(&right, &left, both);
        CHECK(fabs(both[0] + 3.0f) < 1e-4f, "no further than is sensible (%.3f)", both[0]);
    }
    else if (!strcmp(name, "across"))
    {
        /* what a point is to one eye, and where that says the other has it */
        static const float points[4][3] = { { 0.0f, 1.5f, -0.4f }, { -0.5f, 1.3f, -0.6f }, { 1.0f, 2.0f, -3.0f }, { -30.0f, 4.0f, -60.0f } };
        int cant, index;

        for (cant = 0; cant <= 8; cant += 8)
        {
            struct vr_window_eye left = eye_at(-0.036f, (float)-cant, -0.96f, 0.71f);
            struct vr_window_eye right = eye_at(0.036f, (float)cant, -0.71f, 0.96f);
            float rows[3][4];

            vr_window_across(&right, &left, rows);
            for (index = 0; index < 4; index++)
            {
                float own[2], other[2], at[3], away = seen_by(&right, points[index], own), there;
                int row;

                there = seen_by(&left, points[index], other);
                for (row = 0; row < 3; row++)
                    at[row] = rows[row][0] * own[0] + rows[row][1] * own[1] - rows[row][2] + rows[row][3] / away;
                CHECK(fabs(at[0] / -at[2] - other[0]) < 1e-3f && fabs(at[1] / -at[2] - other[1]) < 1e-3f,
                    "point %d at %.3f %.3f, seen at %.3f %.3f", index, at[0] / -at[2], at[1] / -at[2], other[0], other[1]);
                CHECK(fabs(1.0f / away / -at[2] * there - 1.0f) < 1e-3f, "and how far off it is");
            }
        }
    }
    else if (!strcmp(name, "before"))
    {
        /* a panel a metre from the middle of the view, turned a little: the camera's ray at its corner meets it there */
        struct vr_window_eye right = eye_at(0.036f, 0.0f, -0.71f, 0.96f);
        struct vr_pose place;
        const float corner[3] = { 0.3f, -0.2f, 0.0f };
        float point[3], from[3], turns[3][3], own[2], ray[3], along;
        int axis;

        vr_window_crop(right.tangents, ASPECT, rays);
        place.position[0] = -0.3f;
        place.position[1] = 1.5f;
        place.position[2] = -1.0f;
        turned(30.0f, 5.0f, 0.0f, place.orientation);
        CHECK(vr_window_before(&place, &right.pose, rays, from, turns), "it faces the eye");
        vr_rotate(place.orientation, corner, point);
        for (axis = 0; axis < 3; axis++)
            point[axis] += place.position[axis];
        seen_by(&right, point, own);
        for (axis = 0; axis < 3; axis++)
            ray[axis] = turns[0][axis] + (own[0] - rays[0][0]) / rays[1][0] * turns[1][axis] +
                (own[1] - rays[0][1]) / rays[2][1] * turns[2][axis];
        along = -from[2] / ray[2];
        CHECK(along > 0.0f && fabs(from[0] + along * ray[0] - 0.3f) < 1e-3f && fabs(from[1] + along * ray[1] + 0.2f) < 1e-3f,
            "its corner at %.3f %.3f", from[0] + along * ray[0], from[1] + along * ray[1]);
        turned(210.0f, 0.0f, 0.0f, place.orientation);
        CHECK(!vr_window_before(&place, &right.pose, rays, from, turns), "and from behind it is not seen");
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
