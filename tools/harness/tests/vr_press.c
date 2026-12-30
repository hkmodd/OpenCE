/* a switch pressed by a finger, and a vehicle on its back turned over by a hand (port/linux/game/vr_press.c) */
#include "harness.h"
#include <math.h>
#include <string.h>

#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef FLAG
#define FLAG(bit) (1UL << (bit))
#endif
enum { _object_mask_control = 1, _collision_test_front_facing_surfaces_bit = 0, _collision_test_structure_bit = 1,
    _collision_test_objects_bit = 2, _collision_test_objects_controls_bit = 3,
    _collision_test_objects_all_types_flags = 8 | 16, _collision_result_object = 3, _player_action_result_reload = 0,
    _player_action_result_touch_device, _player_action_result_flip_vehicle };
struct location { long leaf; };
struct unit_datum { struct { struct location location; long parent_object_index; real_point3d position; } object; struct { long player_index; } unit; };
struct player_datum { short action_result; long action_object_index; };
struct device_datum { struct { real_point3d bounding_sphere_center; real bounding_sphere_radius; } object; };
struct collision_result { short type; long object_index; };
static struct unit_datum unit;
/* another machine's player's unit, and its pose */
enum { _network_vr_pose_left_hand_bit, _network_vr_pose_right_hand_bit };
struct network_vr_pose { unsigned short flags; real_vector3d hands[2]; real_vector3d hand_forwards[2]; };
static struct unit_datum guest;
static struct network_vr_pose guest_pose;
static boolean posed;
static struct network_vr_pose const *network_vr_pose_get(long player) { return player == 3 && posed ? &guest_pose : NULL; }
#define VR_UNITS_PER_METRE 1.0f
#ifndef TEST_FLAG
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#endif
static struct player_datum player;
static long game_time, acts, hums;
/* two switches on a wall, at y = 1 and y = 2; its face is x = 1. The first has a surface, the second none */
static struct device_datum switches[2] = { { { { 1.0f, 1.0f, 0.0f }, 0.4f } }, { { { 1.0f, 2.0f, 0.0f }, 0.4f } } };
static boolean locked, behind;
/* the vehicle: the eyes' ray meets it where x is over 1.5 */
#define VEHICLE 77

static struct unit_datum *unit_try_and_get(long index) { return index == 1 ? &unit : index == 2 ? &guest : NULL; }
static struct player_datum *player_get(long index) { (void)index; return &player; }
static struct device_datum *device_get(long index) { return &switches[index - 10]; }
static long game_time_get(void) { return game_time; }
static void vr_input_act(void) { acts++; }
static void vr_haptic(int hand, float amplitude, float seconds) { (void)hand; (void)amplitude; (void)seconds; hums++; }
static void platform_log(char const *format, ...) { (void)format; }
static boolean device_can_change_position(long index) { (void)index; return !locked; }
static boolean device_frontfacing(long index, real_point3d const *at, real_vector3d const *facing)
{ (void)index; (void)at; (void)facing; return !behind; }
static real distance3d(real_point3d const *a, real_point3d const *b)
{ return (real)sqrt((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y) + (a->z - b->z) * (a->z - b->z)); }
static void vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *out)
{ out->i = b->x - a->x; out->j = b->y - a->y; out->k = b->z - a->z; }
static void scale_vector3d(real_vector3d const *v, real s, real_vector3d *out)
{ out->i = v->i * s; out->j = v->j * s; out->k = v->k * s; }
static real normalize3d(real_vector3d *v)
{ real length = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k); if (length > 0.0f) scale_vector3d(v, 1.0f / length, v); return length; }
static void point_from_line3d(real_point3d const *p, real_vector3d const *v, real t, real_point3d *out)
{ out->x = p->x + v->i * t; out->y = p->y + v->j * t; out->z = p->z + v->k * t; }
static short objects_in_sphere(unsigned long classes, unsigned long types, struct location const *location,
    real_point3d const *center, real radius, long *indices, short most)
{
    short index, count = 0;
    (void)classes; (void)types; (void)location;
    for (index = 0; index < 2; index++)
        if (count < most && distance3d(center, &switches[index].object.bounding_sphere_center) < radius + 0.4f)
            indices[count++] = 10 + index;
    return count;
}
static boolean collision_test_vector(long flags, real_point3d const *from, real_vector3d const *ray, long but, struct collision_result *result)
{
    (void)but;
    /* (as the game's: no kind of object is met without this one, nor any surface without a side) */
    if (!(flags & FLAG(_collision_test_objects_bit)) || !(flags & FLAG(_collision_test_front_facing_surfaces_bit)))
        return FALSE;
    result->type = _collision_result_object;
    if (flags & FLAG(_collision_test_structure_bit))
    {
        result->object_index = VEHICLE;
        return from->x + ray->i > 1.5f && fabs(from->y) < 0.5f;
    }
    result->object_index = 10;
    return from->x < 1.0f && from->x + ray->i >= 1.0f && fabs(from->y - 1.0f) < 0.3f;
}

#include "vr_press.inc"

static struct vr_press_hands hands;

static void start(void)
{
    int index;

    memset(&hands, 0, sizeof(hands));
    unit.object.parent_object_index = NONE;
    unit.unit.player_index = 0;
    hands.unit_index = 1;
    hands.metre = 1.0f;
    for (index = 0; index < 2; index++)
    {
        hands.hand[index].empty = TRUE;
        hands.hand[index].ahead.i = 1.0f;
        hands.hand[index].palm.x = 0.3f;
        hands.hand[index].palm.y = -3.0f;
    }
    player.action_result = _player_action_result_reload;
    player.action_object_index = NONE;
    game_time = 100;
}

/* a tick of three frames; the game offers what vr_presses_device says */
static void tick(void)
{
    int frame, index;

    for (frame = 0; frame < 3; frame++)
        vr_press_frame(&hands);
    game_time++;
    if (player.action_result != _player_action_result_flip_vehicle)
    {
        player.action_result = _player_action_result_reload;
        for (index = 10; index < 12; index++)
        {
            if (vr_presses_device(1, index))
            {
                player.action_result = _player_action_result_touch_device;
                player.action_object_index = index;
            }
        }
    }
}

static void ticks(int count) { while (count--) tick(); }

int main(int argc, char **argv)
{
    char const *name = argc > 1 ? argv[1] : "";
    int count;

    start();
    if (!strcmp(name, "press"))
    {
        /* (20 cm above its middle: its surface alone is touched) */
        hands.hand[0].palm.y = 1.0f;
        hands.hand[0].palm.z = 0.2f;
        hands.hand[0].palm.x = 0.76f;
        ticks(30);
        CHECK(acts == 0 && hums == 0, "13 cm and more before it is no touch");
        hands.hand[0].palm.x = 0.89f;
        ticks(2);
        CHECK(acts == 1 && hums == 1, "the touch presses it, once (%ld)", acts);
        CHECK(vr_presses_device(1, 10) && !vr_presses_device(1, 11) && !vr_presses_device(2, 10), "that one, that player's");
        ticks(60);
        CHECK(acts == 1, "and a finger left on it no more (%ld)", acts);
        CHECK(!vr_presses_device(1, 10), "nor is it offered for ever");
        for (count = 0; count < 5; count++)
        {
            hands.hand[0].palm.x = 0.70f;
            ticks(3);
            hands.hand[0].palm.x = 0.90f;
            ticks(3);
        }
        CHECK(acts == 1, "a finger that trembles on it presses it once (%ld)", acts);
        hands.hand[0].palm.x = 0.5f;
        ticks(12);
        hands.hand[0].palm.x = 0.95f;
        ticks(2);
        CHECK(acts == 2, "off it, and on it: again (%ld)", acts);
    }
    else if (!strcmp(name, "bodiless"))
    {
        hands.hand[1].palm.y = 2.0f;
        hands.hand[1].palm.x = 0.75f;
        ticks(5);
        CHECK(acts == 0, "14 cm from its middle");
        hands.hand[1].palm.x = 0.80f;
        ticks(5);
        CHECK(acts == 1, "within the finger's reach (%ld)", acts);
    }
    else if (!strcmp(name, "refused"))
    {
        hands.hand[0].palm.y = 1.0f;
        hands.hand[0].palm.x = 0.9f;
        locked = TRUE;
        ticks(5);
        locked = FALSE;
        behind = TRUE;
        ticks(5);
        behind = FALSE;
        hands.hand[0].empty = FALSE;
        ticks(5);
        unit.object.parent_object_index = 5;
        hands.hand[0].empty = TRUE;
        ticks(5);
        CHECK(acts == 0, "locked, from behind, a weapon's hand, in a seat (%ld)", acts);
    }
    else if (!strcmp(name, "unoffered"))
    {
        /* the game offers something else (a vehicle, a weapon): the action would do that */
        hands.hand[0].palm.y = 1.0f;
        hands.hand[0].palm.x = 0.9f;
        player.action_object_index = 10;
        for (count = 0; count < 60; count++)
        {
            vr_press_frame(&hands);
            game_time += count % 3 == 0;
        }
        CHECK(acts == 0, "no action but on it (%ld)", acts);
        player.action_result = _player_action_result_touch_device;
        player.action_object_index = 10;
        vr_press_frame(&hands);
        CHECK(acts == 0, "nor so late");
    }
    else if (!strcmp(name, "back"))
    {
        /* a checkpoint loaded: the clock goes back */
        hands.hand[0].palm.y = 1.0f;
        hands.hand[0].palm.x = 0.9f;
        ticks(2);
        CHECK(acts == 1, "pressed");
        hands.hand[0].palm.x = 0.3f;
        game_time = 10;
        ticks(1);
        CHECK(!vr_presses_device(1, 10), "not offered in the time before");
        hands.hand[0].palm.x = 0.9f;
        ticks(2);
        CHECK(acts == 2, "and pressed there at once (%ld)", acts);
    }
    else if (!strcmp(name, "turn"))
    {
        player.action_result = _player_action_result_flip_vehicle;
        player.action_object_index = VEHICLE;
        hands.hand[1].palm.x = 0.6f;
        hands.hand[1].palm.y = 0.0f;
        hands.hand[1].height = -0.5f;
        ticks(3);
        hands.hand[1].height = 0.2f;
        ticks(3);
        CHECK(acts == 0, "an open hand lifts nothing");
        hands.hand[1].closed = TRUE;
        ticks(2);
        CHECK(hums == 1, "taken hold of");
        hands.hand[1].height = 0.05f;
        ticks(1);
        hands.hand[1].height = 0.15f;
        ticks(2);
        CHECK(acts == 0, "not yet");
        hands.hand[1].height = 0.18f;
        ticks(5);
        CHECK(acts == 1, "13 cm from its lowest: over it goes (%ld)", acts);
        hands.hand[1].height = 0.6f;
        ticks(5);
        CHECK(acts == 1, "once a grip (%ld)", acts);
        /* low, its line from the eyes into the ground, but pointing at it; and pointing away, but over it */
        hands.hand[1].closed = FALSE;
        ticks(2);
        hands.hand[1].palm.x = 0.3f;
        hands.hand[1].palm.z = -2.0f;
        hands.hand[1].height = 0.0f;
        hands.hand[1].closed = TRUE;
        ticks(2);
        hands.hand[1].height = 0.2f;
        ticks(2);
        CHECK(acts == 2, "pointing at it (%ld)", acts);
        hands.hand[1].closed = FALSE;
        ticks(2);
        hands.hand[1].palm.x = 0.6f;
        hands.hand[1].palm.z = 0.0f;
        hands.hand[1].ahead.i = -1.0f;
        hands.hand[1].height = 0.0f;
        hands.hand[1].closed = TRUE;
        ticks(2);
        hands.hand[1].height = 0.2f;
        ticks(2);
        CHECK(acts == 3, "over it (%ld)", acts);
        /* closed elsewhere, then moved to it: not taken hold of */
        hands.hand[1].closed = FALSE;
        hands.hand[1].palm.x = -0.6f;
        ticks(2);
        hands.hand[1].closed = TRUE;
        ticks(2);
        hands.hand[1].palm.x = 0.6f;
        hands.hand[1].height = 1.0f;
        ticks(2);
        CHECK(acts == 3, "a fist closed beside it (%ld)", acts);
    }
    else if (!strcmp(name, "guest"))
    {
        /* a guest's hand beside the first switch: this machine, the host, offers it that one */
        guest.unit.player_index = 3;
        guest.object.position.x = 0.4f;
        guest.object.position.y = 1.0f;
        guest_pose.hands[1].i = 0.3f;
        guest_pose.hand_forwards[1].i = 1.0f;
        guest_pose.flags = FLAG(_network_vr_pose_right_hand_bit);
        CHECK(!vr_presses_device(2, 10), "no pose, no hand");
        posed = TRUE;
        CHECK(vr_presses_device(2, 10) && !vr_presses_device(2, 11), "the one its hand is at");
        behind = TRUE;
        CHECK(!vr_presses_device(2, 10), "not from behind");
        behind = FALSE;
        guest_pose.flags = 0;
        CHECK(!vr_presses_device(2, 10), "a hand not seen");
        guest_pose.flags = FLAG(_network_vr_pose_right_hand_bit);
        guest_pose.hands[1].i = 0.0f;
        CHECK(!vr_presses_device(2, 10), "60 cm off");
        CHECK(!vr_presses_device(9, 10), "no unit");
    }
    else
    {
        CHECK(FALSE, "no such case");
    }
    return 0;
}
