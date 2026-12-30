/* the grappling hook in a world of boxes (port/linux/game/vr_hook.c, whole,
with vr_rope.c, vr_rope_bend.c and vr_hook_hand.c) */
#define real_point3d harness_point3d
#define real_vector3d harness_vector3d
#include "harness.h"
#undef real_point3d
#undef real_vector3d
#include <math.h>
#include <stdarg.h>

typedef unsigned short word;
typedef union real_point3d { struct { real x, y, z; }; real n[3]; } real_point3d;
typedef union real_vector3d { struct { real i, j, k; }; real n[3]; } real_vector3d;
typedef struct { real_vector3d n; real d; } real_plane3d;
typedef struct { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
struct tag_reference { long group_tag; char *name; long name_length, index; };
struct tag_block { long count; void *address; };
struct biped_datum;
#define REAL_MAX 3.4028235e38f
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(a, low, high) ((a) < (low) ? (low) : (a) > (high) ? (high) : (a))
#define NUMBEROF(array) (sizeof(array) / sizeof(*(array)))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
#define TAG_BLOCK_GET_ELEMENT(block, index, type) ((type *)(block)->address + (index))
#define csmemset memset
#define csmemcpy memcpy
enum { VR_HAND_LEFT, VR_HAND_RIGHT, VR_HAND_COUNT };

/* ---------- the engine's maths */

static real dot_product3d(real_vector3d const *a, real_vector3d const *b) { return a->i * b->i + a->j * b->j + a->k * b->k; }
static real magnitude3d(real_vector3d const *v) { return sqrtf(dot_product3d(v, v)); }
static real_vector3d *vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *v)
{
    v->i = b->x - a->x; v->j = b->y - a->y; v->k = b->z - a->z;
    return v;
}
static real distance3d(real_point3d const *a, real_point3d const *b)
{
    real_vector3d v;

    return magnitude3d(vector_from_points3d(a, b, &v));
}
static real_vector3d *scale_vector3d(real_vector3d const *v, real s, real_vector3d *r)
{
    r->i = v->i * s; r->j = v->j * s; r->k = v->k * s;
    return r;
}
static real normalize3d(real_vector3d *v)
{
    real length = magnitude3d(v);

    if (length < 1e-4f)
        return 0;
    scale_vector3d(v, 1 / length, v);
    return length;
}
static void set_real_vector3d(real_vector3d *v, real i, real j, real k) { v->i = i; v->j = j; v->k = k; }
static real_point3d *point_from_line3d(real_point3d const *p, real_vector3d const *v, real t, real_point3d *r)
{
    r->x = p->x + v->i * t; r->y = p->y + v->j * t; r->z = p->z + v->k * t;
    return r;
}
static void points_interpolate(real_point3d const *a, real_point3d const *b, real t, real_point3d *r)
{
    int k;

    for (k = 0; k < 3; k++)
        r->n[k] = a->n[k] + (b->n[k] - a->n[k]) * t;
}
static real_vector3d const up3d = { { 0, 0, 1 } }, zero3d = { { 0, 0, 0 } };
static real_vector3d const *global_up3d = &up3d, *global_zero_vector3d = &zero3d;

/* ---------- the world: boxes of the level's, and one that moves (an object) */

#define BOXES 12
#define BODY 1
#define MOVER 2
struct box { real low[3], high[3]; };
static struct box boxes[BOXES], mover = { { -0.5f, -0.5f, -0.3f }, { 0.5f, 0.5f, 0.3f } };
static int box_count;
static real_matrix4x3 mover_matrix;
static int mover_there;

enum { _collision_test_front_facing_surfaces_bit, _collision_test_ignore_invisible_surfaces_bit = 3,
    _collision_test_structure_bit = 5, _collision_test_media_bit, _collision_test_objects_bit,
    _collision_test_objects_projectiles_bit = 13, _collision_test_objects_all_types_flags = 0xFFF00,
    _collision_test_for_projectiles_flags = 0x1000E9, _collision_test_for_bipeds_living_flags = 0x20C3A0 };
enum { _collision_result_structure = 2, _collision_result_object = 3 };
struct location { long leaf; short cluster; };
struct collision_result { short type; real t; real_point3d point; real_plane3d plane; long object_index; short node_index;
    short material_index; };

/* the way into a box through its outside, as the level's one-sided surfaces are */
static int box_ray(struct box const *box, real const *from, real const *way, real *t, real normal[3])
{
    real in = -1, out = 1e9f;
    int k, axis = -1;

    for (k = 0; k < 3; k++)
    {
        real a, b;

        if (fabsf(way[k]) < 1e-12f)
        {
            if (from[k] <= box->low[k] || from[k] >= box->high[k])
                return 0;
            continue;
        }
        a = (box->low[k] - from[k]) / way[k];
        b = (box->high[k] - from[k]) / way[k];
        if (MIN(a, b) > in)
            in = MIN(a, b), axis = k;
        out = MIN(out, MAX(a, b));
    }
    if (axis < 0 || in < 0 || in > 1 || in >= out)
        return 0;
    *t = in;
    normal[0] = normal[1] = normal[2] = 0;
    normal[axis] = way[axis] > 0 ? -1 : 1;
    return 1;
}
static boolean collision_test_vector(unsigned long flags, real_point3d const *from, real_vector3d const *way, long ignored,
    struct collision_result *hit)
{
    int index, found = 0;
    real t, normal[3];

    memset(hit, 0, sizeof(*hit));
    hit->t = 2;
    for (index = 0; index < box_count; index++)
    {
        if (box_ray(&boxes[index], from->n, way->n, &t, normal) && t < hit->t)
        {
            hit->t = t;
            hit->type = _collision_result_structure;
            memcpy(hit->plane.n.n, normal, sizeof(normal));
            found = 1;
        }
    }
    if (TEST_FLAG(flags, _collision_test_objects_bit) && mover_there)
    {
        real_point3d local;

        vector_from_points3d(&mover_matrix.position, from, (real_vector3d *)&local);
        if (box_ray(&mover, local.n, way->n, &t, normal) && t < hit->t)
        {
            hit->t = t;
            hit->type = _collision_result_object;
            hit->object_index = MOVER;
            memcpy(hit->plane.n.n, normal, sizeof(normal));
            found = 1;
        }
    }
    if (found)
        point_from_line3d(from, way, hit->t, &hit->point);
    return found;
}
/* the pill as its box */
static int pill_in(struct box const *box, real_point3d const *p, real height, real width)
{
    return p->x > box->low[0] - width && p->x < box->high[0] + width && p->y > box->low[1] - width &&
        p->y < box->high[1] + width && p->z > box->low[2] - width - height && p->z < box->high[2] + width;
}
static boolean collision_test_pill(unsigned long flags, real_point3d const *p, real_vector3d const *up, real width, long ignored,
    struct collision_result *hit)
{
    int index;

    for (index = 0; index < box_count; index++)
        if (pill_in(&boxes[index], p, up->k, width))
            return 1;
    return 0;
}

/* ---------- objects, and what the hook asks of the game */

enum { _object_type_biped, _object_type_vehicle, _object_type_weapon, _object_type_equipment };
enum { _object_mask_biped = 1, _object_mask_weapon = 4, _object_mask_equipment = 8 };
enum { _object_invisible_bit, _object_dead_bit = 2, _item_does_not_accelerate_bit = 0 };
struct object_fields { unsigned long flags, damage_flags; short type; long parent_object_index;
    real_vector3d translational_velocity; real_point3d bounding_sphere_center; };
struct object_datum { long definition_index; struct object_fields object; };
struct item_datum { long definition_index; struct object_fields object; struct { unsigned long flags; } item; };
struct biped_datum { long definition_index; struct object_fields object; };
struct object_iterator { long index; };
struct sound_location { real_point3d position; real_vector3d forward; struct location game_location; };
static struct item_datum body_object, mover_object;
static int seated, dead, film, input_off, brought;
static long now_time, bsp_index;
static unsigned long hook_ended[2];
#define object_try_and_get(index) ((index) == BODY ? (struct object_datum *)&body_object : \
    (index) == MOVER && mover_there ? (struct object_datum *)&mover_object : NULL)
#define object_get(index) object_try_and_get(index)
#define object_try_and_get_and_verify_type(index, mask) object_try_and_get(index)
#define object_get_node_matrix(index, node) ((void)(index), (void)(node), &mover_matrix)
#define item_get(index) ((struct item_datum *)object_get(index))
static int pushed;
#define item_accelerate(index, push, detonates) ((void)(push), pushed++)
#define object_iterator_new(iterator, mask, flags) ((iterator)->index = NONE)
#define object_iterator_next(iterator) ((iterator)->index == NONE && mover_there && \
    mover_object.object.type >= _object_type_weapon && ((iterator)->index = MOVER))
#define unit_can_use_weapon(unit, weapon) TRUE
#define tag_loaded(group, name) ((void)(name), NONE)
#define scenario_location_from_point(location, point) ((void)(point))
#define unattached_impulse_sound_new(index, location, loud) ((void)(loud))
#define vr_haptic(hand, strong, seconds) ((void)(seconds))
#define vr_input_hook_end(hand) (hook_ended[hand]++)
#define game_time_get() now_time
#define vr_active() TRUE
#define vr_render_alone() TRUE
#define player_input_enabled() (!input_off)
#define cinematic_in_progress() film
#define global_structure_bsp_index bsp_index
#define matrix4x3_transform_point(m, a, b) point_from_line3d(a, (real_vector3d const *)&(m)->position, 1, b)
#define matrix4x3_transform_normal(m, a, b) (*(b) = *(a))
#define matrix4x3_inverse_transform_point(m, a, b) point_from_line3d(a, (real_vector3d const *)&(m)->position, -1, b)
#define matrix4x3_inverse_transform_normal(m, a, b) (*(b) = *(a))
static struct { struct tag_block falling_damage; } game_globals;
static struct { struct { real minimum_hard_landing_velocity; } biped; } biped_definition = { { 0.19f * 30 } };
#define scenario_get_game_globals() (&game_globals)
#define biped_definition_get(index) ((void)(index), &biped_definition)
static int logged;
static void platform_log(char const *format, ...)
{
    if (logged)
    {
        va_list arguments;

        va_start(arguments, format);
        fprintf(stderr, "%ld ", now_time);
        vfprintf(stderr, format, arguments);
        fputc(10, stderr);
        va_end(arguments);
    }
}
/* (a game of this machine alone: test_network_vr_hook.py has the others) */
enum { _game_connection_local, _game_connection_network_client };
#define game_connection() _game_connection_local
struct unit_datum { struct { long player_index; } unit; };
#define unit_try_and_get(index) ((struct unit_datum *)((void)(index), NULL))
struct vr_hook_hand;
static struct vr_hook_hand const *vr_input_hook(int hand);

#include "under_test.inc"

static struct vr_hook_hand input[2];
static struct vr_hook_hand const *vr_input_hook(int hand) { return &input[hand]; }
boolean vr_hook_brings(long weapon, int hand) { return brought; }
boolean network_vr_hook_rules(void) { return FALSE; }
void network_vr_hook_send(long player, struct network_vr_hook const hooks[2]) { }
void network_vr_hook_biped_prepare(struct biped_physics *physics) { }
void network_vr_hook_biped_land(struct biped_physics *physics) { }

/* ---------- a player in it */

#define METRE VR_ROPE_METRE
#define SPEED VR_ROPE_SPEED
static struct biped_physics body;
static struct vr_hook_hands hands;
static int grip[2], trigger[2], grip_was[2], trigger_was[2], airborne;
static real_point3d mover_way;
static real stick[2], lowered;

static void box_add(real x0, real y0, real z0, real x1, real y1, real z1)
{
    struct box *box = &boxes[box_count++];

    box->low[0] = x0 * METRE; box->low[1] = y0 * METRE; box->low[2] = z0 * METRE;
    box->high[0] = x1 * METRE; box->high[1] = y1 * METRE; box->high[2] = z1 * METRE;
}
static void world(void)
{
    static struct game_globals_falling_damage falling;

    falling.runtime_minimum_damage_velocity = 0.2f;
    game_globals.falling_damage.address = &falling;
    box_count = mover_there = seated = dead = film = input_off = 0;
    memset(&body, 0, sizeof(body));
    memset(&hands, 0, sizeof(hands));
    memset(input, 0, sizeof(input));
    memset(grip, 0, sizeof(grip));
    memset(trigger, 0, sizeof(trigger));
    memset(stick, 0, sizeof(stick));
    memset(&body_object, 0, sizeof(body_object));
    memset(&mover_object, 0, sizeof(mover_object));
    memset(&mover_way, 0, sizeof(mover_way));
    body_object.object.parent_object_index = mover_object.object.parent_object_index = NONE;
    mover_object.object.type = _object_type_vehicle;
    body.biped_index = hands.unit_index = BODY;
    body.width = 0.2f;
    body.height = 0.3f;
    body.forward.i = 1;
    hands.metre = METRE;
    hands.seconds = 1.0f / 90;
    hands.hand[0].valid = hands.hand[1].valid = 1;
    hands.hand[0].aim.i = hands.hand[1].aim.i = 1;
    airborne = 1;
    now_time = 0;
    vr_hook_reset();
}
static void stand(real x, real y, real z)
{
    body.position.x = x * METRE;
    body.position.y = y * METRE;
    body.position.z = z * METRE + body.width + 0.001f;
}
static void aim_at(int hand, real x, real y, real z)
{
    real_point3d to = { { x * METRE, y * METRE, z * METRE } }, from = body.position;

    from.z += 0.4f;
    vector_from_points3d(&from, &to, &hands.hand[hand].aim);
    normalize3d(&hands.hand[hand].aim);
}
static void frame(void)
{
    int hand;

    hands.head = body.position;
    hands.head.z += VR_HOOK_HEAD;
    for (hand = 0; hand < 2; hand++)
    {
        hands.hand[hand].place = body.position;
        hands.hand[hand].place.z += 0.4f - lowered;
        vr_hook_hand_update(&input[hand], grip[hand], grip_was[hand], trigger[hand], trigger_was[hand], 1, 0,
            hook_ended[hand], hands.seconds);
        grip_was[hand] = grip[hand];
        trigger_was[hand] = trigger[hand];
    }
    vr_hook_frame(&hands);
}
/* a tick as biped_update has it: its own means, the rope's, the level's */
static void tick(void)
{
    real change[2], far, left = 1;
    int index, axis, step;

    now_time++;
    point_from_line3d(&mover_matrix.position, (real_vector3d *)&mover_way, 1, &mover_matrix.position);
    if (seated)
        return;
    memset(&body.air_frame_velocity, 0, sizeof(body.air_frame_velocity));
    body.in_flags = (airborne ? FLAG(_biped_physics_in_airborne_bit) : 0) | (dead ? FLAG(_biped_physics_in_dead_bit) : 0);
    body.movement_desired.i = stick[0] * 0.075f;
    body.movement_desired.j = stick[1] * 0.075f;
    body.airborne_acceleration_maximum = 0.0025f;
    vr_hook_biped_prepare(&body);
    airborne = TEST_FLAG(body.in_flags, _biped_physics_in_airborne_bit);
    body.new_velocity = body.velocity;
    change[0] = body.movement_desired.i + body.air_frame_velocity.i - body.velocity.i;
    change[1] = body.movement_desired.j + body.air_frame_velocity.j - body.velocity.j;
    far = sqrtf(change[0] * change[0] + change[1] * change[1]);
    if (far > (airborne ? body.airborne_acceleration_maximum : 0.03f))
        far = (airborne ? body.airborne_acceleration_maximum : 0.03f) / far;
    else
        far = 1;
    body.new_velocity.i += change[0] * far;
    body.new_velocity.j += change[1] * far;
    body.new_velocity.k -= VR_ROPE_GRAVITY;
    vr_hook_biped_pull(&body);
    /* (the level stops an axis at a time, in steps no longer than its boxes are thick) */
    body.new_position = body.position;
    body.landing_velocity = 0;
    body.out_flags = FLAG(_biped_physics_out_airborne_bit);
    for (step = 0; step < 16; step++)
    {
        for (axis = 0; axis < 3; axis++)
        {
            real_point3d there = body.new_position;

            there.n[axis] += body.new_velocity.n[axis] / 16;
            for (index = 0; index < box_count; index++)
            {
                if (!pill_in(&boxes[index], &there, body.height, body.width))
                    continue;
                if (axis == 2 && body.new_velocity.k <= 0)
                {
                    body.landing_velocity = MAX(body.landing_velocity, -body.new_velocity.k);
                    body.out_flags = 0;
                }
                body.new_velocity.n[axis] = 0;
                break;
            }
            if (index == box_count)
                body.new_position = there;
        }
    }
    vr_hook_biped_land(&body);
    airborne = TEST_FLAG(body.out_flags, _biped_physics_out_airborne_bit);
    body.position = body.new_position;
    body.velocity = body.new_velocity;
}
static void play(int ticks)
{
    while (ticks--)
    {
        frame();
        frame();
        frame();
        tick();
    }
}
static real energy(void)
{
    return 0.5f * dot_product3d(&body.velocity, &body.velocity) + VR_ROPE_GRAVITY * body.position.z;
}
static real whole(int hand)
{
    return vr_hook.line[hand].rope.length + vr_hook.line[hand].path.wrapped;
}
static int holds(int hand) { return vr_hook.line[hand].state == _vr_hook_holds; }
/* a hand's hook in the anchor at so many metres, the trigger let go of */
static void fire(int hand, real x, real y, real z)
{
    int ticks;

    aim_at(hand, x, y, z);
    grip[hand] = 1;
    play(4);
    aim_at(hand, x, y, z);
    trigger[hand] = 1;
    frame();
    trigger[hand] = 0;
    for (ticks = 0; ticks < 12 && !holds(hand); ticks++)
        play(1);
}
/* (the same on every machine) */
static unsigned int random_state;
static real chance(void)
{
    random_state = random_state * 1664525 + 1013904223;
    return (random_state >> 8) / 16777216.0f;
}
static real within(real low, real high) { return low + (high - low) * chance(); }

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    int index, hand, k;

    logged = argc == 3;
    CASE("corner")
    {
        /* hung under a beam 20 m up, a wall's top edge 8 m under it: the swing goes over the edge, round it, and back */
        int most = 0, changes = 0, was = 0, count;
        real rope, began, least = 1e9f;

        world();
        box_add(-10, -10, 20, 10, 10, 22);
        box_add(0.8f, -10, 12, 6, 10, 13);
        stand(-9, 0, 9);
        body.velocity.i = 2 * SPEED;
        fire(1, 0, 0, 20);
        CHECK(holds(1), "it bites");
        play(1);
        rope = whole(1);
        began = energy();
        for (index = 0; index < 400; index++)
        {
            struct vr_hook_cable cable;

            play(1);
            CHECK(vr_hook_cable(1, &cable) && cable.state == _vr_hook_cable_holds, "there is a cable");
            count = cable.point_count - 1;
            CHECK(count == vr_hook.line[1].path.count, "with its bends (%d)", count);
            if (count)
            {
                CHECK(fabsf(cable.points[0].x - 0.8f * METRE) < 0.02f, "at the edge (%f m)", cable.points[0].x / METRE);
                CHECK(fabsf(cable.points[0].z - 12 * METRE) < 0.02f || fabsf(cable.points[0].z - 13 * METRE) < 0.02f,
                    "of the slab (%f m)", cable.points[0].z / METRE);
            }
            CHECK(fabsf(cable.points[count].z - 20 * METRE) < 0.01f, "the claw's last");
            most = MAX(most, count);
            changes += count != was;
            was = count;
            least = MIN(least, vr_hook.line[1].rope.length);
            CHECK(whole(1) < rope + 0.01f, "never longer (%f of %f)", whole(1), rope);
            CHECK(energy() < began + 0.0002f, "nor of more energy, tick %d (%f, %f)", index, energy(), began);
        }
        CHECK(most >= 1, "round it");
        CHECK(least < 0.75f * rope, "the swing is about it (%f of %f)", least, rope);
        CHECK(changes >= 4 && changes < 60, "and off it, and on again: %d", changes);
    }
    CASE("close")
    {
        /* a slab's edge that catches the rope a metre over the player: what is left of it is that metre, not the metre and a half
        that a rope is drawn in to */
        real rope, least = 1e9f;

        world();
        box_add(-10, -10, 20, 10, 10, 22);
        box_add(0.8f, -10, 11, 6, 10, 11.6f);
        stand(-6, 0, 11);
        fire(1, 0, 0, 20);
        CHECK(holds(1), "it bites");
        play(1);
        rope = whole(1);
        for (index = 0; index < 200; index++)
        {
            play(1);
            CHECK(whole(1) < rope + 0.02f, "tick %d: no longer (%f of %f)", index, whole(1), rope);
            if (vr_hook.line[1].path.count)
                least = MIN(least, vr_hook.line[1].rope.length);
        }
        CHECK(least < 1.4f * METRE, "it was caught so near (%.2f m)", least / METRE);
    }
    CASE("still")
    {
        /* hung a hair from where the rope would touch the corner, rocked by that hair */
        real_point3d claw = { { 0, 0, 10 } };
        struct vr_rope_path path;
        int changes = 0, was = 0;

        world();
        box_add(-2, -2, 10.2f, 2, 2, 11);
        box_add(1, -2, 3, 3, 2, 4);
        claw.z = 10 * METRE;
        {
            /* (the line through the corner 1, 3) */
            real_point3d at = { { 10.0f / 7 * METRE, 0, 0 } };

            at.x -= 0.02f;
            vr_rope_path_begin(&path, claw.n, at.n);
            for (index = 0; index < 600; index++)
            {
                at.x = 10.0f / 7 * METRE + (index & 1 ? 0.004f : -0.004f);
                vr_rope_path_tick(&path, claw.n, at.n, vr_hook_between);
                changes += path.count != was;
                was = path.count;
            }
        }
        CHECK(changes == 1, "it lies on it, and stays (%d)", changes);
    }
    CASE("over")
    {
        /* drawn in under a floor's edge that the rope bends over: up, over, and on to the claw */
        world();
        box_add(-20, -10, -1, 20, 10, 0);
        box_add(3, -10, 0, 20, 10, 8);
        stand(-3, 0, 0);
        body.position.z += 9 * METRE;
        fire(1, 12, 0, 8);
        CHECK(holds(1), "it bites the upper floor");
        play(90);
        CHECK(vr_hook.line[1].path.count == 1 && vr_hook.line[1].path.bends[0].ledge, "hung on its edge (%d)",
            vr_hook.line[1].path.count);
        trigger[1] = 1;
        for (index = 0, k = 0; index < 100; index++)
        {
            play(1);
            k += vr_hook.vault > 0;
        }
        CHECK(k > 3 && k < 40, "over the edge in one curve (%d ticks)", k);
        CHECK(body.position.x > 9 * METRE && body.position.z > 8 * METRE, "by the claw (%f %f)", body.position.x / METRE,
            body.position.z / METRE);
        /* (and by the arm alone: pulls of 30 cm, till it is over) */
        world();
        box_add(-20, -10, -1, 20, 10, 0);
        box_add(3, -10, 0, 20, 10, 8);
        stand(-3, 0, 0);
        body.position.z += 9 * METRE;
        fire(1, 12, 0, 8);
        play(90);
        CHECK(body.position.z < 7 * METRE, "hung under it (%f)", body.position.z / METRE);
        for (index = 0, k = 0; index < 900 && body.position.z < 8 * METRE; index++)
        {
            lowered = 0.3f * METRE * (index % 30) / 30;
            frame();
            if (index % 3 == 2)
                tick();
        }
        CHECK(body.position.z > 8 * METRE && index < 600, "hauled over it (%d frames, %f)", index, body.position.z / METRE);
        lowered = 0;
    }
    CASE("round")
    {
        /* drawn in round a pillar: past its corner, not held at it */
        world();
        box_add(-30, -30, -1, 30, 30, 0);
        box_add(0, 0, 0, 8, 8, 30);
        box_add(0, 20, 0, 8, 21, 30);
        stand(-1.5f, -6, 0);
        fire(1, -1.5f + 2, 20, 9);
        CHECK(!holds(1) || body.position.x < 0, "fired past it");
        world();
        box_add(-30, -30, -1, 30, 30, 0);
        box_add(0, 0, 0, 8, 8, 30);
        box_add(-10, 20, 0, 8, 21, 30);
        stand(-1.5f, -2, 0);
        fire(1, -1, 20, 9);
        CHECK(holds(1), "it bites");
        body.position.x = 1 * METRE;
        body.position.y = -1.5f * METRE;
        play(1);
        CHECK(vr_hook.line[1].path.count == 1, "round its corner");
        trigger[1] = 1;
        play(60);
        CHECK(body.position.y > 16 * METRE, "past it (%f %f %f)", body.position.x / METRE, body.position.y / METRE,
            body.position.z / METRE);
    }
    CASE("lets-go")
    {
        for (index = 0; index < 6; index++)
        {
            world();
            box_add(-20, -20, 20, 20, 20, 21);
            stand(0, 0, 5);
            fire(1, 3, 0, 20);
            CHECK(holds(1), "it holds");
            play(3);
            if (index == 0) grip[1] = 0;
            if (index == 1) body_object.object.damage_flags = FLAG(_object_dead_bit), dead = 1;
            if (index == 2) body_object.object.parent_object_index = MOVER, seated = 1;
            if (index == 3) film = 1;
            if (index == 4) input_off = 1;
            if (index == 5) bsp_index++;
            frame();
            CHECK(!holds(1), "%d: let go of", index);
            CHECK(!input[1].out || index, "%d: and its hand", index);
            play(2);
            CHECK(!input[1].out, "%d: and its hand", index);
        }
    }
    CASE("checkpoint")
    {
        /* back at a checkpoint, the clock as it was: not drawn to where it hung, and the next fall is the game's own */
        world();
        box_add(-20, -20, 20, 20, 20, 21);
        stand(0, 0, 5);
        fire(1, 3, 0, 20);
        CHECK(holds(1), "it holds");
        play(3);
        CHECK(vr_hook.flying && vr_hook.soft, "it flies");
        body.position.x -= 12 * METRE;
        memset(&body.velocity, 0, sizeof(body.velocity));
        vr_hook_checkpoint();
        CHECK(!holds(1) && !vr_hook.flying && !vr_hook.soft, "nothing left of it");
        play(1);
        CHECK(!input[1].out && magnitude3d(&body.velocity) < 1 * SPEED, "no pull (%f)", magnitude3d(&body.velocity) / SPEED);
    }
    CASE("seat")
    {
        /* a flight that ends in a seat: the fall after the ride is the game's own */
        world();
        box_add(-20, -20, 20, 20, 20, 21);
        stand(0, 0, 5);
        fire(1, 3, 0, 20);
        play(3);
        CHECK(holds(1) && vr_hook.flying && vr_hook.soft, "it flies");
        body_object.object.parent_object_index = MOVER;
        seated = 1;
        play(2);
        CHECK(!holds(1) && !vr_hook.flying && !vr_hook.soft, "in the seat it does not");
        body_object.object.parent_object_index = NONE;
        seated = 0;
        grip[1] = 0;
        play(1);
        CHECK(!vr_hook.flying && !vr_hook.soft, "nor out of it again");
        /* (a film, or another part of the level, in mid-flight: still no harm) */
        for (index = 0; index < 2; index++)
        {
            world();
            box_add(-20, -20, 20, 20, 20, 21);
            stand(0, 0, 5);
            fire(1, 3, 0, 20);
            play(3);
            film = !index;
            bsp_index += index;
            frame();
            CHECK(!holds(1) && vr_hook.flying && vr_hook.soft, "%d: it falls unhurt", index);
        }
    }
    CASE("teleported")
    {
        /* twelve metres aside in a tick, well within the longest rope: let go of, not drawn back */
        world();
        box_add(-40, -20, 20, 20, 20, 21);
        stand(0, 0, 5);
        fire(1, 3, 0, 20);
        play(3);
        CHECK(holds(1), "it holds");
        body.position.x -= 12 * METRE;
        memset(&body.velocity, 0, sizeof(body.velocity));
        play(1);
        frame();
        CHECK(!holds(1) && !input[1].out, "let go of");
        CHECK(magnitude3d(&body.velocity) < 1 * SPEED, "no pull (%f)", magnitude3d(&body.velocity) / SPEED);
    }
    CASE("item")
    {
        /* a weapon on its way comes, but not from past the longest rope */
        for (index = 0; index < 2; index++)
        {
            world();
            stand(0, 0, 0);
            airborne = 0;
            box_add(-90, -90, -1, 90, 90, 0);
            mover_there = 1;
            mover_object.object.type = _object_type_weapon;
            mover_matrix.position = (real_point3d){ { 15 * METRE, 0, 1.5f * METRE } };
            fire(1, 15, 0, 1.5f);
            CHECK(holds(1) && vr_hook.line[1].bite.kind == _vr_hook_item, "it holds it");
            pushed = 0;
            play(1);
            CHECK(holds(1) && pushed == 1, "it comes");
            mover_matrix.position.x = (index ? 62 : 55) * METRE;
            play(1);
            CHECK(holds(1) == !index, "%s", index ? "too far: let go of" : "still held at 55 m");
        }
    }
    CASE("reach")
    {
        /* the ground so many metres ahead: held to 50 m and no further; and in a world seen at 70%, where 50 of its metres
        are 71, no further than a host takes */
        static real const metres[3] = { 48, 52, 55 };

        for (index = 0; index < 3; index++)
        {
            world();
            stand(0, 0, 0);
            airborne = 0;
            box_add(-90, -90, -1, 90, 90, 0);
            if (index == 2)
                hands.metre = METRE / 0.7f;
            fire(1, metres[index], 0, 0);
            play(6);
            CHECK(holds(1) == !index, "%.0f m", metres[index]);
        }
        /* a weapon by the line, so far off, is not what is aimed at */
        for (index = 0; index < 2; index++)
        {
            world();
            stand(0, 0, 0);
            airborne = 0;
            box_add(-90, -90, -1, 90, 90, 0);
            mover_there = 1;
            mover_object.object.type = _object_type_weapon;
            mover_object.object.bounding_sphere_center = mover_matrix.position =
                (real_point3d){ { (index ? 38 : 20) * METRE, (index ? 1.65f : 0.8f) * METRE, 0.2f * METRE } };
            fire(1, index ? 40 : 21, 0, 0);
            play(6);
            CHECK(holds(1) && vr_hook.line[1].bite.kind == (index ? _vr_hook_level : _vr_hook_item), "%d: what it holds", index);
        }
    }
    CASE("again")
    {
        /* let go of and fired again while the claw comes back: no shot is lost, and it is out as soon as it is back */
        world();
        box_add(-20, -20, 20, 20, 20, 21);
        stand(0, 0, 5);
        fire(1, 3, 0, 20);
        CHECK(holds(1), "it holds");
        grip[1] = 0;
        frame();
        grip[1] = 1;
        for (index = 0; index < 9; index++)
            frame();
        CHECK(input[1].ready && vr_hook.line[1].state == _vr_hook_returns, "aimed again, the claw on its way");
        aim_at(1, -3, 0, 20);
        trigger[1] = 1;
        for (index = 0; index < 30 && !holds(1); index++)
            frame();
        CHECK(holds(1) && index < 26, "it holds again, soon (%d frames)", index);
        CHECK(fabsf(vr_hook.line[1].bite.point.x + 3 * METRE) < 0.05f, "where it was aimed (%f)", vr_hook.line[1].bite.point.x);
        /* and one whose hand opened before that is none */
        grip[1] = trigger[1] = 0;
        frame();
        grip[1] = 1;
        for (index = 0; index < 9; index++)
            frame();
        trigger[1] = 1;
        frame();
        grip[1] = trigger[1] = 0;
        frame();
        grip[1] = 1;
        for (index = 0; index < 30; index++)
            frame();
        CHECK(vr_hook.line[1].state == _vr_hook_none, "none is fired");
    }
    CASE("falls")
    {
        /* let go of at its fastest, and a fall of 55 m after it: unhurt */
        real fastest = 0, landed = 0;

        world();
        box_add(-90, -90, -1, 90, 90, 0);
        box_add(-20, -20, 70, 20, 20, 71);
        stand(-8, 0, 56);
        fire(1, 0, 0, 70);
        play(20);
        grip[1] = 0;
        for (index = 0; index < 300 && airborne; index++)
        {
            play(1);
            fastest = MAX(fastest, -body.velocity.k);
            landed = MAX(landed, body.landing_velocity);
        }
        CHECK(!airborne, "it lands");
        CHECK(fastest > 25 * SPEED && fastest < 30.1f * SPEED, "fast, but not as fast as the game kills (%f)", fastest / SPEED);
        CHECK(landed < 0.19f, "and not hard (%f)", landed);
        /* (nor from 250 m up; but over a pit that has no ground it falls as the game has it) */
        for (k = 0; k < 2; k++)
        {
            world();
            if (!k)
                box_add(-90, -90, -1, 90, 90, 0);
            box_add(-20, -20, 270, 20, 20, 271);
            stand(-8, 0, 256);
            fire(1, 0, 0, 270);
            play(20);
            grip[1] = 0;
            for (index = 0, fastest = 0; index < 240; index++)
            {
                play(1);
                fastest = MAX(fastest, -body.velocity.k);
            }
            CHECK((fastest < 30.1f * SPEED) == !k, "%s ground: %f m/s", k ? "no" : "far", fastest / SPEED);
        }
    }
    CASE("fuzz")
    {
        int plays = argc > 3 ? atoi(argv[3]) : 60, play_index, seed, through = 0, bends = 0, most = 0, held = 0, vaults = 0, both = 0;

        for (play_index = argc > 3 ? atoi(argv[2]) : 0; play_index < plays; play_index++)
        {
            real rope[2] = { 0, 0 }, before;

            seed = play_index;
            random_state = seed * 7919;
            world();
            /* a hall, closed, with what stands and hangs in it */
            box_add(-40, -40, -2, 40, 40, 0);
            box_add(-40, -40, 30, 40, 40, 32);
            box_add(-42, -40, 0, -40, 40, 30);
            box_add(40, -40, 0, 42, 40, 30);
            box_add(-40, -42, 0, 40, -40, 30);
            box_add(-40, 40, 0, 40, 42, 30);
            while (box_count < BOXES)
            {
                real x = within(-30, 24), y = within(-30, 24), z = chance() < 0.4f ? 0 : within(4, 20);

                box_add(x, y, z, x + within(0.6f, 12), y + within(0.6f, 12), z + within(0.6f, 14));
            }
            mover_there = seed % 3 == 0;
            mover_matrix.position.x = within(-30, 30) * METRE;
            mover_matrix.position.y = within(-30, 30) * METRE;
            mover_matrix.position.z = within(2, 26) * METRE;
            do
            {
                stand(within(-38, 38), within(-38, 38), within(0, 25));
            } while (collision_test_pill(0, &body.position, &(real_vector3d){ { 0, 0, body.height } }, body.width, BODY, NULL));
            for (index = 0; index < 2500; index++)
            {
                real_vector3d way;
                struct collision_result hit;
                real_point3d was = body.position, chest;
                int reels = 0, count = 0, moved = 0, flying = airborne, steered;

                for (hand = 0; hand < 2; hand++)
                {
                    if (chance() < 0.03f)
                        grip[hand] = !grip[hand] || chance() < 0.7f;
                    if (chance() < (trigger[hand] ? 0.15f : 0.02f))
                        trigger[hand] = !trigger[hand];
                    if (chance() < 0.1f)
                    {
                        set_real_vector3d(&hands.hand[hand].aim, within(-1, 1), within(-1, 1), within(-0.3f, 1));
                        if (!(normalize3d(&hands.hand[hand].aim) > 0))
                            hands.hand[hand].aim = up3d;
                    }
                }
                if (chance() < 0.05f)
                    stick[0] = within(-1, 1), stick[1] = within(-1, 1);
                if (chance() < 0.05f)
                    stick[0] = stick[1] = 0;
                if (mover_there && chance() < 0.02f)
                {
                    for (k = 0; k < 3; k++)
                        mover_way.n[k] = -mover_matrix.position.n[k] * 0.004f + within(-6, 6) * SPEED;
                }
                before = energy();
                steered = stick[0] != 0 || stick[1] != 0;
                play(1);
                for (k = 0; k < 3; k++)
                    CHECK(body.position.n[k] == body.position.n[k] && body.velocity.n[k] == body.velocity.n[k],
                        "seed %d tick %d: a number", seed, index);
                CHECK(magnitude3d(&body.velocity) < 31.5f * SPEED, "seed %d tick %d: too fast (%f)", seed, index,
                    magnitude3d(&body.velocity) / SPEED);
                CHECK(!collision_test_pill(0, &body.position, &(real_vector3d){ { 0, 0, body.height } }, body.width, BODY, NULL),
                    "seed %d tick %d: in the level", seed, index);
                vector_from_points3d(&was, &body.position, &way);
                CHECK(!collision_test_vector(0, &was, &way, BODY, &hit), "seed %d tick %d: through the level", seed, index);
                chest = body.position;
                chest.z += VR_HOOK_CHEST;
                for (hand = 0; hand < 2; hand++)
                {
                    struct vr_hook_line *line = &vr_hook.line[hand];
                    struct vr_hook_cable cable;

                    if (!grip[hand])
                        CHECK(!holds(hand), "seed %d tick %d: held by an open hand", seed, index);
                    if (vr_hook_cable(hand, &cable))
                        CHECK(cable.point_count >= 1 && cable.point_count <= VR_HOOK_CABLE_POINTS, "%d points", cable.point_count);
                    if (!holds(hand) || !(line->rope.length > 0))
                    {
                        rope[hand] = 0;
                        continue;
                    }
                    held++;
                    count++;
                    reels |= line->rope.reel;
                    moved |= line->bite.kind != _vr_hook_level;
                    bends += line->path.count > 0;
                    {
                        float at[3], normal[3];

                        through += line->path.count < VR_ROPE_BENDS && vr_hook.vault <= 0 && line->bite.kind == _vr_hook_level &&
                            vr_hook_between(line->path.count ? line->rope.anchor : line->path.claw, chest.n, at, normal);
                    }
                    most = MAX(most, line->path.count);
                    if (rope[hand] > 0 && !moved && flying && !line->rope.reel)
                    {
                        real slipped = MAX(whole(hand) - rope[hand], 0);

                        /* (no faster than the body falls: 30 m/s) */
                        CHECK(slipped < 0.36f, "seed %d tick %d: longer by %f", seed, index, slipped);
                    }
                    if (!moved && flying && vr_hook.vault <= 0 && !(holds(0) && holds(1)))
                    {
                        real over = distance3d(&chest, (real_point3d *)line->rope.anchor) - line->rope.length;

                        CHECK(over < 0.12f || line->rope.reel, "seed %d tick %d: %f beyond its rope of %f", seed, index, over,
                            line->rope.length);
                    }
                    rope[hand] = whole(hand);
                }
                both += count > 1;
                vaults += vr_hook.vault > 0;
                if (!reels && !moved && !steered && flying && airborne && vr_hook.vault <= 0)
                    CHECK(energy() < before + 0.0006f, "seed %d tick %d: energy from nowhere (%f to %f, %d ropes)", seed, index,
                        before, energy(), count);
            }
        }
        printf("%d ticks held, %d bent (%d at most), %d on two, %d over ledges, %d through\n", held, bends, most, both, vaults, through);
        CHECK(held > 20000 && bends > 300 && most >= 2 && both > 1000 && vaults > 50, "it played");
        CHECK(through < held / 200, "and hardly ever through the level: %d", through);
    }
    return 0;
}
