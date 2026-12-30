/* where a hand held off a wall is drawn, whichever way the player faces: from LOCAL space to the solver's axes, back,
and in the world (vr_solid_world_update, port/linux/game/vr_solid_world.c; vr_solid_camera and what else reads it,
port/linux/game/vr_view.c) */
#include "harness.h"
#include <math.h>
#include <string.h>

#define EXPECT(condition) CHECK(condition, "%s", #condition)
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define _pi 3.14159265f
enum { VR_HAND_LEFT, VR_HAND_RIGHT, VR_HAND_COUNT };
#include "header.inc"

typedef union { real n[3]; struct { real x, y, z; }; } point;
typedef union { real n[3]; struct { real i, j, k; }; } vector;
#define real_point3d point
#define real_vector3d vector
struct render_camera { point position; vector forward, up; };

static vector *vector_from_points3d(point const *a, point const *b, vector *out)
{
    out->i = b->x - a->x, out->j = b->y - a->y, out->k = b->z - a->z;
    return out;
}

static point *point_from_line3d(point const *from, vector const *along, real by, point *out)
{
    out->x = from->x + along->i * by, out->y = from->y + along->j * by, out->z = from->z + along->k * by;
    return out;
}

#include "types.inc"

static struct
{
    struct vr_solid solid;
    boolean known;
    point head;
    real heading, metre;
    real felt[2], scraped[2], heard;
} vr_solids;
static struct { long unit_index; real metre; point head; } vr_solid_asks;
static struct { struct vr_solid_drawn solid[2]; real frame_heading; struct render_camera grips[2]; } vr_view;

/* a wall across the world, `wall` along its x, solid beyond */
static real wall = 1e6f;
static struct vr_solid_face face;
static int felt;
static void vr_solid_from_world(point const *point, float out[3]);

static void vr_solid_gather(float const low[3], float const high[3], struct vr_solid_world *world)
{
    static float const corners[4][2] = { { -50, -50 }, { -50, 50 }, { 50, 50 }, { 50, -50 } };
    int i;

    EXPECT(low[0] < high[0] && low[1] < high[1] && low[2] < high[2]);
    memset(&face, 0, sizeof(face));
    face.normal[2] = 1.0f;
    face.count = 4;
    for (i = 0; i < 4; i++)
    {
        point at;

        at.x = wall, at.y = corners[i][0], at.z = corners[3 - i][1];
        vr_solid_from_world(&at, face.corners[i]);
    }
    face.distance = face.corners[0][2];
    vr_solid_face_bound(&face);
    world->faces = &face;
    world->face_count = 1;
}

static int vr_solid_clear(void *context, float const from[3], float const to[3])
{
    (void)context;
    return from[2] < face.distance || to[2] >= face.distance;
}

static void vr_solid_hand_shape(struct vr_solid_held const *held, struct vr_solid_shape *shape)
{
    (void)held;
    memset(shape, 0, sizeof(*shape));
    shape->count = 1;
    shape->rods[0].a[2] = -0.4f;
    shape->rods[0].radius = 0.04f;
}

static void vr_solid_felt(struct vr_solid_held const *held, int hand, struct vr_solid_result const *result)
{
    (void)held, (void)hand;
    felt += result->met;
}

#include "under_test.inc"

static struct vr_solid_view view;

static float apart(float const *a, float const *b)
{
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

/* the grip's camera as vr_view.c has it, of the place and the turn in `view` */
static void grip(int hand)
{
    static float const ahead[3] = { 0, 0, -1 }, up[3] = { 0, 1, 0 };
    float way[3], out[3];
    int k;

    vr_local_to_world(view.hands[hand].place, view.heading, out);
    for (k = 0; k < 3; k++)
        vr_view.grips[hand].position.n[k] = view.head.n[k] + out[k] * vr_player_metre;
    vr_rotate(view.hands[hand].turn, ahead, way);
    vr_local_to_world(way, view.heading, vr_view.grips[hand].forward.n);
    vr_rotate(view.hands[hand].turn, up, way);
    vr_local_to_world(way, view.heading, vr_view.grips[hand].up.n);
    vr_view.frame_heading = view.heading;
}

/* how far the drawn muzzle is from the wall, the hand's rod round (world units) */
static real muzzle_off(int hand)
{
    struct render_camera drawn;

    vr_solid_camera(hand, &vr_view.grips[hand], &drawn);
    return wall - (drawn.position.x + (drawn.forward.i * 0.4f + 0.04f) * vr_player_metre);
}

int main(int argc, char **argv)
{
    float heading, orientation[4], place[3], before[4];
    char const *name = argc > 1 ? argv[1] : "";
    int i, k;

    vr_player_metre = 0.35f;
    view.seconds = 1.0f / 90.0f;
    view.hands[1].valid = TRUE;
    view.hands[1].weapon_index = 5;
    view.hands[0].weapon_index = NONE;
    view.head.x = 10.0f, view.head.y = -3.0f, view.head.z = 2.0f;
    for (heading = -3.0f; heading < 3.2f; heading += 0.37f)
    {
        float world_way[3] = { 1.0f, 0.1f, 0.05f }, ahead[3] = { 0, 0, -1 }, along[3], unit[3], length;

        view.heading = heading;
        wall = 1e6f;
        vr_solid_world_update(NULL, vr_view.solid);
        /* the hand goes at the wall, wherever the player's own ahead is */
        vr_world_to_local(world_way, heading, along);
        length = sqrtf(along[0] * along[0] + along[1] * along[1] + along[2] * along[2]);
        for (k = 0; k < 3; k++)
            unit[k] = along[k] / length;
        vr_quaternion_between(ahead, unit, view.hands[1].turn);
        for (k = 0; k < 3; k++)
            view.hands[1].place[k] = unit[k] * 0.2f;
        grip(1);
        vr_solid_world_update(&view, vr_view.solid);
        EXPECT(!vr_view.solid[1].moved && !vr_view.solid[0].moved);
        if (!strcmp(name, "same"))
        {
            struct render_camera drawn;

            memcpy(orientation, view.hands[1].turn, sizeof(orientation));
            memcpy(place, view.hands[1].place, sizeof(place));
            vr_solid_turned_to(1, orientation);
            vr_solid_moved_to(1, place);
            EXPECT(!memcmp(orientation, view.hands[1].turn, sizeof(orientation)));
            EXPECT(!memcmp(place, view.hands[1].place, sizeof(place)));
            EXPECT(!memcmp(vr_solid_camera(1, &vr_view.grips[1], &drawn), &vr_view.grips[1], sizeof(drawn)));
            continue;
        }
        wall = view.head.x + 0.7f * vr_player_metre;
        felt = 0;
        for (i = 0; i < 60; i++)
        {
            for (k = 0; k < 3; k++)
                view.hands[1].place[k] = unit[k] * (0.2f + (i < 40 ? i : 40) * 0.005f);
            /* (the player goes along the wall meanwhile, and is turned by the stick a little) */
            view.head.y += 0.004f;
            /* (and at it, at a run) */
            view.head.x += i > 44 && i < 50 ? 0.02f : 0.0f;
            grip(1);
            vr_solid_world_update(&view, vr_view.solid);
            EXPECT(muzzle_off(1) > -0.0005f);
        }
        EXPECT(vr_view.solid[1].moved && felt == 1 && muzzle_off(1) < 0.002f);
        if (!strcmp(name, "seen"))
        {
            /* what is turned and moved in LOCAL space is the camera in the world */
            struct render_camera drawn;
            float way[3], world[3];
            vector direction;
            point muzzle;

            memcpy(orientation, view.hands[1].turn, sizeof(orientation));
            memcpy(place, view.hands[1].place, sizeof(place));
            vr_solid_turned_to(1, orientation);
            vr_solid_moved_to(1, place);
            vr_solid_camera(1, &vr_view.grips[1], &drawn);
            vr_rotate(orientation, ahead, way);
            vr_local_to_world(way, heading, world);
            EXPECT(apart(world, drawn.forward.n) < 1e-4f);
            vr_local_to_world(place, heading, world);
            for (k = 0; k < 3; k++)
                world[k] = view.head.n[k] + world[k] * vr_player_metre;
            EXPECT(apart(world, drawn.position.n) < 1e-4f);
            /* and undone, where the player has it */
            point_from_line3d(&drawn.position, &drawn.forward, 0.14f, &muzzle);
            direction = drawn.forward;
            vr_solid_undone(1, &muzzle, &direction);
            point_from_line3d(&vr_view.grips[1].position, &vr_view.grips[1].forward, 0.14f, &drawn.position);
            EXPECT(apart(muzzle.n, drawn.position.n) < 1e-4f);
            EXPECT(apart(direction.n, vr_view.grips[1].forward.n) < 1e-4f);
        }
        if (!strcmp(name, "turned"))
        {
            /* turned at once, the hand starts over where the player has it; turned slowly, it stays at the wall */
            memcpy(before, view.hands[1].turn, sizeof(before));
            for (i = 0; i < 10; i++)
            {
                view.heading += 0.02f;
                grip(1);
                vr_solid_world_update(&view, vr_view.solid);
                EXPECT(vr_view.solid[1].moved && muzzle_off(1) > -0.0005f);
            }
            view.heading += 0.785f;
            grip(1);
            vr_solid_world_update(&view, vr_view.solid);
            EXPECT(!vr_view.solid[1].moved);
        }
        view.hands[1].valid = FALSE;
        vr_solid_world_update(&view, vr_view.solid);
        EXPECT(!vr_view.solid[1].moved && !vr_solids.known);
        view.hands[1].valid = TRUE;
    }
    return 0;
}
