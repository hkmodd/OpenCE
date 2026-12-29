#include <math.h>
#include <string.h>
#include "harness.h"
#include "vr_crouch.inc"
/* Where a headset's player's eyes are over the floor on foot: the game's
camera moved by vr_eye_height and the head's own offset by vr_head_offset
(port/linux/game/vr_view.c). A metre is a world unit here. The Chief's
camera is 1.89 m up, 1.07 m crouching. */
#define VR_CUT_BLINK 0.1f
#define TICKS_PER_SECOND 30
#define VR_ROOM_REACH 0.6f
#define VR_WALL_MARGIN 0.04f
enum { _object_dead_bit, _director_perspective_first_person = 0, _collision_test_structure_bit = 0,
    _collision_test_front_facing_surfaces_bit };
struct biped_definition { struct { real standing_camera_height, crouching_camera_height, runtime_crouch_transition_velocity; } biped; };
struct biped_datum { long definition_index; struct { long parent_object_index; unsigned long damage_flags; } object; struct { real crouch; } biped; };
struct collision_result { real t; };
struct vr_pose { float position[3]; };
struct vr_frame { int focused, floor_known; float floor_height; struct vr_pose head; };
static struct
{
    boolean eye_height_player;
    real standing, eye_crouch[2];
    long eye_crouch_tick;
    float room_body[2], room_body_height;
    struct vr_crouch_eyes crouch_eyes;
    real period;
} vr_view;
static real vr_player_metre = 1.0f;
static struct biped_definition definition_of = {{1.89f, 1.07f, 1.0f / 6.0f}};
static struct biped_datum biped_of;
static float standing_height;
static int standing_known, blinks;
static long game_time;
/* the player's own crouch and the button's; the ceiling, over the floor */
static int by_head, by_button;
static real ceiling = 9.0f;
static int vr_input_standing(float *height) { *height = standing_height; return standing_known; }
static void vr_blink(real seconds) { (void)seconds; blinks++; }
static int vr_input_crouching(int *button) { *button = by_button; return by_head; }
static long player_control_get_unit_index(short index) { (void)index; return 1; }
static struct biped_datum *biped_try_and_get(long index) { (void)index; return &biped_of; }
static struct biped_definition const *biped_definition_get(long index) { (void)index; return &definition_of; }
static short director_get_perspective(short index) { (void)index; return _director_perspective_first_person; }
static long game_time_get(void) { return game_time; }
static real render_interpolation_fraction(void) { return 1.0f; }
static int vr_limit_reach(float offset[3], float reach) { (void)offset; (void)reach; return 0; }
static void vr_local_to_world(float const local[3], float yaw, float out[3])
{ (void)yaw; out[0] = -local[2]; out[1] = -local[0]; out[2] = local[1]; }
static real magnitude3d(real_vector3d const *v) { return (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k); }
static void scale_vector3d(real_vector3d const *v, real s, real_vector3d *out) { out->i = v->i * s; out->j = v->j * s; out->k = v->k * s; }
static boolean collision_test_vector(long flags, real_point3d const *from, real_vector3d const *vector, long but, struct collision_result *result)
{
    (void)flags; (void)but;
    /* (its face is down: from above it is none) */
    if (from->z >= ceiling || from->z + vector->k <= ceiling)
        return FALSE;
    result->t = (ceiling - from->z) / vector->k;
    return TRUE;
}

#include "under_test.inc"

static real eyes(float head, float crouch)
{
    struct vr_frame frame;
    real_point3d anchor, camera;
    float offset[3];

    memset(&frame, 0, sizeof(frame));
    frame.focused = frame.floor_known = 1;
    frame.floor_height = 1.63f;
    frame.head.position[1] = head;
    biped_of.object.parent_object_index = NONE;
    biped_of.biped.crouch = crouch;
    vr_view.eye_crouch_tick = vr_view.eye_crouch_tick == NONE ? NONE : game_time;
    vr_view.eye_crouch[0] = vr_view.eye_crouch[1] = crouch;
    anchor.x = anchor.y = 0.0f;
    /* (the game's camera, lowered by the unit's crouch already) */
    anchor.z = (1.0f - crouch) * 1.89f + crouch * 1.07f;
    camera = anchor;
    vr_eye_height(&frame, 0, &anchor);
    vr_head_offset(&frame, &camera, &anchor, 0.0f, VR_ROOM_REACH, offset);
    return anchor.z + offset[1];
}

#define EYES(head, crouch, height, what) \
    do { real at = eyes(head, crouch); CHECK(fabs(at - (height)) < 1e-4, what " (%f)", at); } while (0)

int main(int argc, char **argv)
{
    const char *case_name = argc > 1 ? argv[1] : "";

    CASE("chief") {
        /* the player's space is the runtime's: its origin at the head or not */
        for (standing_height = -0.2f, standing_known = 1; standing_height < 0.5f; standing_height += 0.3f)
        {
            EYES(standing_height, 0.0f, 1.89f, "standing, the Chief's");
            EYES(standing_height - 0.1f, 0.0f, 1.79f, "a head 10 cm down, the eyes 10 cm down");
            EYES(standing_height - 0.35f, 1.0f, 1.07f, "the button's crouch and a real one: the lower, not both");
            EYES(standing_height - 0.9f, 1.0f, 0.99f, "lower than the unit's crouch, as low as the head");
            EYES(standing_height, 1.0f, 1.07f, "the button's crouch");
        }
        return 0;
    }
    CASE("knees") {
        /* down 64 cm and up again, the unit's crouch two ticks after the head's and a fifth of a second long: the eyes
           are the head's at every frame */
        struct vr_crouch crouch;
        real unit = 0.0f;
        int frame_index, heard[7] = {0}, index;

        memset(&crouch, 0, sizeof(crouch));
        standing_known = 1;
        vr_view.period = 1.0f / 90.0f;
        eyes(0.0f, 0.0f);
        for (frame_index = 0; frame_index < 400; frame_index++)
        {
            real t = frame_index < 60 ? frame_index / 60.0f : frame_index < 200 ? 1.0f : frame_index < 270 ? (270 - frame_index) / 70.0f : 0.0f;
            real under = 0.64f * t * t * (3.0f - 2.0f * t);

            by_head = vr_crouch_head(&crouch, under, VR_CROUCH_DEPTH, vr_view.period);
            for (index = 6; index > 0; index--)
                heard[index] = heard[index - 1];
            heard[0] = by_head;
            unit = heard[6] ? (unit + 5.0f / 90.0f > 1.0f ? 1.0f : unit + 5.0f / 90.0f) :
                (unit - 5.0f / 90.0f < 0.0f ? 0.0f : unit - 5.0f / 90.0f);
            EYES(-under, unit, 1.89f - under, "with the head");
            if (frame_index == 150)
                CHECK(unit == 1.0f, "the unit crouches (%f)", unit);
        }
        CHECK(unit == 0.0f, "and stands");
        return 0;
    }
    CASE("ceiling") {
        /* in a duct 1.3 m high the unit may not stand: the head rises, the eyes stop under it */
        standing_known = by_head = 1;
        vr_view.period = 1.0f / 90.0f;
        ceiling = 1.3f;
        eyes(-0.8f, 0.0f);
        EYES(-0.8f, 1.0f, 1.09f, "crouched");
        by_head = 0;
        EYES(-0.7f, 1.0f, 1.19f, "a little higher");
        EYES(-0.1f, 1.0f, 1.3f - VR_WALL_MARGIN, "no higher than the ceiling");
        EYES(0.0f, 1.0f, 1.3f - VR_WALL_MARGIN, "standing");
        return 0;
    }
    CASE("player") {
        /* the player's own height over the floor, the same way */
        vr_view.eye_height_player = TRUE;
        vr_view.period = 1.0f / 90.0f;
        standing_known = 1;
        EYES(0.0f, 0.0f, 1.63f, "standing, the player's");
        EYES(0.0f, 1.0f, 1.63f * 1.07f / 1.89f, "the button's crouch");
        eyes(0.0f, 0.0f);
        by_head = 1;
        eyes(-0.35f, 0.0f);
        EYES(-0.35f, 1.0f, 1.28f, "the head's own");
        return 0;
    }
    CASE("jump") {
        standing_known = 1;
        EYES(0.25f, 0.0f, 2.14f, "a jump of 25 cm raises the eyes as much");
        EYES(0.0f, 0.0f, 1.89f, "and leaves them where they were");
        EYES(0.05f, 1.0f, 1.12f, "on the toes, the button crouching");
        return 0;
    }
    CASE("up") {
        /* a seated player gets up: a standing height taken at once, unseen; an eased one, no blink */
        standing_known = 1;
        eyes(0.0f, 0.0f);
        blinks = 0;
        standing_height = 0.001f;
        eyes(0.05f, 0.0f);
        CHECK(blinks == 0, "eased, no blink");
        standing_height = 0.4f;
        EYES(0.4f, 0.0f, 1.89f, "the Chief's again");
        CHECK(blinks == 1, "a blink (%d)", blinks);
        eyes(0.4f, 0.0f);
        CHECK(blinks == 1, "one (%d)", blinks);
        return 0;
    }
    CASE("unknown") {
        standing_known = 0;
        EYES(0.7f, 0.0f, 1.89f, "no standing height yet: the head's");
        return 0;
    }
    return 2;
}
