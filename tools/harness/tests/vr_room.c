/* room scale: what the unit moves is the player's walk only as far as it brings the body under the head (vr_room_follow, vr_view.c) */
#include "harness.h"
#include <math.h>
#include <string.h>

enum { _object_dead_bit, _biped_airborne_bit = 0, _object_type_biped = 0 };
struct vr_pose { float position[3]; };
struct vr_frame { struct vr_pose head; float display_period; unsigned long recentres; };
struct unit_datum { struct { short type; long parent_object_index; } object; };
struct biped_datum { struct unit_datum unit; struct { unsigned long flags; char riding_ticks; real_vector3d riding_velocity; } biped; };
struct player_datum { long unit_index; };
static struct biped_datum body = { { { 0, NONE } }, { 0, 0, { 0.0f, 0.0f, 0.0f } } };
static struct player_datum player = { 1 };
static struct
{
    boolean room_scale, room_valid, room, room_anchor_valid, cinematic;
    short room_state;
    float room_body[2], room_body_height, room_settle;
    unsigned long room_recentres;
    real_point3d room_anchor;
    real room_coast;
} vr_view;
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
static real vr_player_metre = 1.0f / 3.048f;
static int walking, stick, hooked;

static long local_player_get_player_index(short index) { (void)index; return 0; }
static struct player_datum *player_get(long index) { (void)index; return &player; }
static struct unit_datum *unit_try_and_get(long index) { (void)index; return &body.unit; }
static int vr_input_room_walking(void) { return walking; }
static int vr_input_stick_moving(void) { return stick; }
static boolean vr_hook_flying(void) { return hooked; }
static void vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *out)
{ out->i = b->x - a->x; out->j = b->y - a->y; out->k = b->z - a->z; }
static real magnitude_squared3d(real_vector3d const *v) { return v->i * v->i + v->j * v->j + v->k * v->k; }
/* (facing north in both: the world's x is ahead, its y to the left) */
static void vr_world_to_local(float const world[3], float yaw, float out[3])
{ (void)yaw; out[0] = -world[1]; out[1] = world[2]; out[2] = -world[0]; }

static struct vr_frame frame;
static struct vr_frame const *vr_frame_get(void) { return &frame; }

#include "under_test.inc"

#define PERIOD (1.0f / 90.0f)
static real_point3d anchor;

static float gap(void)
{
    float x = frame.head.position[0] - vr_view.room_body[0], z = frame.head.position[2] - vr_view.room_body[1];

    return sqrtf(x * x + z * z);
}

/* a frame: vr_input.c walks after the head as vr_render_room says, then the unit has moved so many metres (LOCAL x and z) */
static void step(float x, float z)
{
    float offset[2];

    walking = !stick && vr_render_room(offset) && sqrtf(offset[0] * offset[0] + offset[1] * offset[1]) > (walking ? 0.03f : 0.10f);
    anchor.x -= z * vr_player_metre;
    anchor.y -= x * vr_player_metre;
    vr_room_follow(&frame, 0, &anchor, 0.0f);
}

static void stand(void)
{
    memset(&vr_view, 0, sizeof(vr_view));
    memset(&frame, 0, sizeof(frame));
    vr_view.room_scale = TRUE;
    frame.display_period = PERIOD;
    walking = stick = hooked = 0;
    memset(&body.biped, 0, sizeof(body.biped));
    step(0.0f, 0.0f);
    step(0.0f, 0.0f);
}

/* the unit walks after the head till it does no more; how long that took (seconds) */
static float settle(void)
{
    int count;

    for (count = 0; count < 9000; count++)
    {
        float x = frame.head.position[0] - vr_view.room_body[0], z = frame.head.position[2] - vr_view.room_body[1], far = gap();
        float pace = walking ? 2.0f * PERIOD * (far > 0.5f ? 1.0f : far / 0.5f) : 0.0f;

        if (!walking && count > 60)
            break;
        step(far > 0.0f ? x / far * pace : 0.0f, far > 0.0f ? z / far * pace : 0.0f);
    }
    return (float)count * PERIOD;
}

int main(int argc, char **argv)
{
    char const *name = argc > 1 ? argv[1] : "";
    int count;

    stand();
    if (!strcmp(name, "step"))
    {
        /* a step to the side: the unit goes there, and the room stays still around the head */
        real_point3d before = anchor;
        float lasted;

        frame.head.position[0] = 0.5f;
        lasted = settle();
        CHECK(gap() < 0.11f, "the body comes under the head (%f)", gap());
        CHECK(lasted < 5.0f, "and is done (%f s)", lasted);
        CHECK(fabsf((before.y - anchor.y) / vr_player_metre - vr_view.room_body[0]) < 1e-3f, "all its walk is the body's");
    }
    else if (!strcmp(name, "hook"))
    {
        /* leant 15 cm, the hook pulls ten metres to the side at 20 m/s: nothing of it is a walk */
        frame.head.position[2] = -0.15f;
        for (count = 0; count < 20; count++)
            step(0.0f, 0.0f);
        hooked = 1;
        body.biped.flags = 1;
        for (count = 0; count < 45; count++)
            step(20.0f * PERIOD, 0.0f);
        CHECK(gap() < 0.151f, "the body stays where the player stands (%f m from the head)", gap());
        CHECK(!walking, "and the lean walks nobody through the air");
        hooked = 0;
        body.biped.flags = 0;
        settle();
        CHECK(gap() < 0.151f, "nor after the landing (%f)", gap());
    }
    else if (!strcmp(name, "fall"))
    {
        /* a run, a jump, the stick let go: the unit flies on by itself */
        frame.head.position[0] = 0.55f;
        stick = 1;
        for (count = 0; count < 30; count++)
            step(0.0f, -6.0f * PERIOD);
        body.biped.flags = 1;
        stick = 0;
        for (count = 0; count < 90; count++)
        {
            step(0.0f, -6.0f * PERIOD);
            CHECK(!walking, "no walk in a flight begun by the stick");
        }
        CHECK(gap() < 0.55f && vr_view.room_body[1] == 0.0f, "whose way is not the body's (%f)", vr_view.room_body[1]);
        body.biped.flags = 0;
        settle();
        CHECK(gap() < 0.11f, "on the ground the body comes under the head again (%f)", gap());
    }
    else if (!strcmp(name, "stick"))
    {
        /* the stick pushed for ten seconds by a player who has shifted 20 cm: the body is under them again, unseen */
        real_point3d before = anchor;
        float was, turned, most = 0.0f;

        stick = 1;
        step(0.0f, 0.0f);
        frame.head.position[0] = 0.2f;
        step(0.0f, 0.0f);
        CHECK(fabsf(gap() - 0.2f) < 1e-4f, "standing, the body waits");
        for (count = 0; count < 900; count++)
        {
            was = vr_view.room_body[0];
            step(0.0f, -6.0f * PERIOD);
            turned = (vr_view.room_body[0] - was) / (6.0f * PERIOD);
            most = turned > most ? turned : most;
        }
        CHECK(gap() < 1e-3f, "under the head (%f)", gap());
        CHECK(most < 0.035f, "two degrees at most (%f)", most);
        CHECK(fabsf((anchor.x - before.x) / vr_player_metre - 60.0f) < 0.01f, "the unit goes where it went");
    }
    else if (!strcmp(name, "leap"))
    {
        /* a real jump ahead from standing: the unit goes after the head in the air too */
        body.biped.flags = 1;
        frame.head.position[2] = -0.6f;
        for (count = 0; count < 45; count++)
            step(0.0f, walking ? -0.9f * PERIOD : 0.0f);
        CHECK(gap() < 0.2f, "the leap is the player's own (%f)", gap());
    }
    else if (!strcmp(name, "thrown"))
    {
        /* any push whatever, walking: the body is never further from the head than it was, or than a walk begins at */
        unsigned long seed = 7;
        float before, most;

        frame.head.position[0] = 0.3f;
        for (count = 0; count < 20000; count++)
        {
            before = gap();
            most = before > 0.10f ? before : 0.10f;
            seed = seed * 1103515245UL + 12345UL;
            step(((float)(seed >> 16 & 255) - 128.0f) / 500.0f, ((float)(seed >> 8 & 255) - 128.0f) / 500.0f);
            CHECK(gap() <= most + 1e-4f, "a push took the body away (%f from %f)", gap(), before);
            if (count % 50 == 0)
            {
                frame.head.position[0] = vr_view.room_body[0] + 0.3f;
                frame.head.position[2] = vr_view.room_body[1];
            }
        }
    }
    else if (!strcmp(name, "carried"))
    {
        /* on a vehicle that drives off, any way, the player who leans stands still on it; as it stops the body comes under them */
        int way;

        for (way = 0; way < 4; way++)
        {
            stand();
            frame.head.position[2] = -0.3f;
            body.biped.riding_ticks = 60;
            body.biped.riding_velocity.i = 0.1f;
            step(0.0f, 0.0f);
            for (count = 0; count < 270; count++)
            {
                step(way == 0 ? 0.1f : way == 1 ? -0.1f : 0.0f, way == 2 ? 0.1f : way == 3 ? -0.1f : 0.0f);
                CHECK(!walking, "nobody walks off it");
            }
            CHECK(fabsf(gap() - 0.3f) < 1e-4f, "the lean stays a lean (%f)", gap());
            body.biped.riding_velocity.i = 0.0f;
            settle();
            CHECK(gap() < 0.11f, "standing, the step is walked (%f)", gap());
        }
    }
    else
    {
        CHECK(FALSE, "no such case");
    }
    return 0;
}
