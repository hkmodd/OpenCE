/* a walk goes where the player looks, whatever the weapon does (vr_player_control_throttle, vr_view.c) */
#include "harness.h"
#include <math.h>

#define _object_type_biped 0
struct game_globals_player_information
{
    float run_forward_speed, run_sideways_speed, sneak_forward_speed, sneak_sideways_speed;
};
struct block { long count; void *address; };
struct game_globals { struct block player_information; };
struct unit_datum { struct { short type; long parent_object_index; } object; };
struct biped_datum { struct unit_datum unit; struct { float crouch; } biped; };
static struct biped_datum body = { { { 0, NONE } }, { 0.0f } };
static struct game_globals_player_information speeds = { 2.7f, 2.4f, 0.9f, 0.6f };
static struct game_globals globals = { { 1, &speeds } };
static struct { int stereo, hand_aiming; } vr_view = { 1, 1 };
static float since;

#define TAG_BLOCK_GET_ELEMENT(block, index, type) ((type *)(block)->address + (index))
static struct game_globals *scenario_get_game_globals(void) { return &globals; }
static long player_control_get_unit_index(short index) { (void)index; return 1; }
static struct unit_datum *unit_try_and_get(long index) { (void)index; return &body.unit; }
static boolean vr_faces_player(short index) { return index == 0; }
static float vr_input_moved_since(void) { return since; }
static float vr_wrap_angle(float angle) { return angle; }

#include "under_test.inc"

int main(int argc, char **argv)
{
    int step, crouched;

    (void)argc;
    (void)argv;
    for (crouched = 0; crouched < 2; crouched++)
    {
        body.biped.crouch = (float)crouched;
        for (step = -17; step <= 17; step++)
        {
            /* the weapon `aim` to the right of the head; the stick was turned by what it was a frame before */
            float aim = (float)step * 0.0872665f, before = aim - 0.2f, push = 0.8f;
            float forward = push * cosf(before), left = push * sinf(before);
            float ahead, side;

            since = aim - before;
            vr_player_control_throttle(0, &forward, &left);
            CHECK(fabsf(sqrtf(forward * forward + left * left) - push) < 1e-5f, "no longer a push than the stick's");
            ahead = forward * (crouched ? 0.9f : 2.7f);
            side = left * (crouched ? 0.6f : 2.4f);
            CHECK(fabsf(atan2f(side, ahead) - aim) < 1e-4f, "the body goes ahead of the head (%d: %f of %f)", step,
                atan2f(side, ahead), aim);
        }
    }
    {
        float forward = 0.0f, left = 0.0f;

        vr_player_control_throttle(0, &forward, &left);
        CHECK(forward == 0.0f && left == 0.0f, "still, still");
        forward = 0.5f;
        left = 0.25f;
        vr_view.hand_aiming = 0;
        vr_player_control_throttle(0, &forward, &left);
        CHECK(forward == 0.5f && left == 0.25f, "where the head aims, the game's own");
        vr_view.hand_aiming = 1;
        body.unit.object.parent_object_index = 3;
        vr_player_control_throttle(0, &forward, &left);
        CHECK(forward == 0.5f && left == 0.25f, "and in a seat");
    }
    return 0;
}
