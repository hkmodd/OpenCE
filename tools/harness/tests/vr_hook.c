/* the grappling hook in a world of boxes (port/linux/game/vr_hook.c, whole,
with vr_rope.c, vr_rope_bend.c, vr_sling.c and vr_hook_hand.c), its player
moved by the engine's own biped_update_physics and biped_jump
(source/units/bipeds.c), with the campaign's own speeds */
#define real_point3d harness_point3d
#define real_vector3d harness_vector3d
#include "harness.h"
#include <limits.h>
#undef real_point3d
#undef real_vector3d
#include <math.h>
#include <stdarg.h>

typedef unsigned short word;
typedef union real_point3d { struct { real x, y, z; }; real n[3]; } real_point3d;
typedef union real_vector3d { struct { real i, j, k; }; real n[3]; } real_vector3d;
typedef struct { real i, j; } real_vector2d;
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
static real_vector3d const up3d = { { 0, 0, 1 } }, zero3d = { { 0, 0, 0 } }, forward3d = { { 1, 0, 0 } };
static real_vector3d const *global_up3d = &up3d, *global_zero_vector3d = &zero3d, *global_forward3d = &forward3d;
static real magnitude_squared3d(real_vector3d const *v) { return dot_product3d(v, v); }
static real_vector3d *add_vectors3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *r)
{
    set_real_vector3d(r, a->i + b->i, a->j + b->j, a->k + b->k);
    return r;
}
static real_vector3d *subtract_vectors3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *r)
{
    set_real_vector3d(r, a->i - b->i, a->j - b->j, a->k - b->k);
    return r;
}
static real_vector3d *cross_product3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *r)
{
    set_real_vector3d(r, a->j * b->k - a->k * b->j, a->k * b->i - a->i * b->k, a->i * b->j - a->j * b->i);
    return r;
}
static real_vector2d *scale_vector2d(real_vector2d const *v, real s, real_vector2d *r)
{
    r->i = v->i * s; r->j = v->j * s;
    return r;
}
static real normalize2d(real_vector2d *v)
{
    real length = sqrtf(v->i * v->i + v->j * v->j);

    if (length < 1e-4f)
        return 0;
    scale_vector2d(v, 1 / length, v);
    return length;
}
#define square_root(a) sqrtf(a)
#define _real_epsilon 0.0001f

/* ---------- the world: boxes of the level's, one that moves (an object), and
things that stand in it: each a box in a box of leaves, or none */

#define BOXES 12
#define BODY 1
#define MOVER 2
struct box { real low[3], high[3]; };
static struct box boxes[BOXES], mover = { { -0.5f, -0.5f, -0.3f }, { 0.5f, 0.5f, 0.3f } };
static int box_count;
static real_matrix4x3 mover_matrix;
static int mover_there;
#define THINGS 20
#define THING 10
struct thing { struct box solid, leaves; int leafy, out; real_matrix4x3 matrix; };
static struct thing things[THINGS];
static int thing_count;

enum { _collision_test_front_facing_surfaces_bit, _collision_test_ignore_invisible_surfaces_bit = 3,
    _collision_test_structure_bit = 5, _collision_test_media_bit, _collision_test_objects_bit,
    _collision_test_objects_first_type_bit, _collision_test_objects_vehicles_bit, _collision_test_objects_scenery_bit = 14,
    _collision_test_objects_machines_bit,
    _collision_test_objects_projectiles_bit = 13, _collision_test_objects_all_types_flags = 0xFFF00,
    _collision_test_for_projectiles_flags = 0x1000E9, _collision_test_for_bipeds_living_flags = 0x20C3A0 };
enum { _material_snow = 3, _material_wood, _material_water = 28, _material_leaves };
enum { _collision_result_structure = 2, _collision_result_object = 3 };
struct location { long leaf; short cluster; };
struct collision_result { short type; real t; real_point3d point; real_plane3d plane; long object_index; short node_index;
    short material_type, material_index; };
static short thing_type(int index);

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
    for (index = 0; index < thing_count && TEST_FLAG(flags, _collision_test_objects_bit); index++)
    {
        real_point3d local;
        int leaves;

        if (things[index].out || THING + index == ignored || !TEST_FLAG(flags, _collision_test_objects_first_type_bit + thing_type(index)))
            continue;
        vector_from_points3d(&things[index].matrix.position, from, (real_vector3d *)&local);
        for (leaves = 0; leaves <= things[index].leafy; leaves++)
        {
            if (box_ray(leaves ? &things[index].leaves : &things[index].solid, local.n, way->n, &t, normal) && t < hit->t)
            {
                hit->t = t;
                hit->type = _collision_result_object;
                hit->object_index = THING + index;
                hit->material_type = leaves ? _material_leaves : _material_wood;
                memcpy(hit->plane.n.n, normal, sizeof(normal));
                found = 1;
            }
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

enum { _object_type_biped, _object_type_vehicle, _object_type_weapon, _object_type_equipment, _object_type_scenery = 6,
    _object_type_machine };
enum { _object_mask_biped = 1, _object_mask_weapon = 4, _object_mask_equipment = 8 };
enum { _object_invisible_bit, _object_dead_bit = 2, _item_does_not_accelerate_bit = 0 };
struct object_fields { unsigned long flags, damage_flags; short type; long parent_object_index, owner_player_index;
    real_vector3d translational_velocity, up; real_point3d bounding_sphere_center; };
struct object_datum { long definition_index; struct object_fields object; };
struct item_datum { long definition_index; struct object_fields object; struct { unsigned long flags; } item; };
struct unit_fields { unsigned long control_flags; long player_index, swarm_actor_index, actor_index; real body_stun;
    struct { short state; } animation; };
struct device_datum { long definition_index; struct object_fields object; struct { real position_velocity; } device; };
struct biped_datum { long definition_index; struct object_fields object; struct unit_fields unit;
    struct { unsigned long flags; char landing, jump_recovery_timer; long support_surface_index; } biped; };
struct object_iterator { long index; };
struct sound_location { real_point3d position; real_vector3d forward; struct location game_location; };
static struct biped_datum body_object;
static struct item_datum mover_object;
static struct device_datum thing_objects[THINGS];
static short thing_type(int index) { return thing_objects[index].object.type; }
static int seated, dead, film, input_off, brought;
static long now_time, bsp_index;
static unsigned long hook_ended[2];
#define object_try_and_get(index) ((index) == BODY ? (struct object_datum *)&body_object : \
    (index) == MOVER && mover_there ? (struct object_datum *)&mover_object : \
    (index) >= THING && (index) < THING + thing_count && !things[(index) - THING].out ? \
    (struct object_datum *)&thing_objects[(index) - THING] : NULL)
#define device_get(index) (&thing_objects[(index) - THING])
#define object_get(index) object_try_and_get(index)
/* (a thing's with what carries it) */
static void object_get_velocities(long index, real_vector3d *velocity, real_vector3d *angular);
#define object_try_and_get_and_verify_type(index, mask) object_try_and_get(index)
#define object_get_node_matrix(index, node) ((void)(node), (index) >= THING ? &things[(index) - THING].matrix : &mover_matrix)
#define item_get(index) ((struct item_datum *)object_get(index))
static int pushed;
#define item_accelerate(index, push, detonates) ((void)(push), pushed++)
/* how much of the way the foe there comes, and its tick (vr_flung.c's) */
static real foe_comes;
#define vr_flung_share(index) foe_comes
static boolean vr_flung_draws(long index, real_point3d const *chest, real share);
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
static struct { struct tag_block falling_damage, player_information; } game_globals;
/* (the Chief's in the campaign's maps) */
struct biped_definition { struct { real minimum_hard_landing_velocity, jump_velocity; } biped; };
static struct biped_definition biped_definition = { { 5.0f, 0.084f } };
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
static short connection;
#define game_connection() connection
struct unit_datum { struct { long player_index; } unit; };
#define unit_try_and_get(index) ((struct unit_datum *)((void)(index), NULL))
enum { _unit_control_jump_bit = 1 };

/* ---------- what the engine's movement asks for besides */

enum { _biped_airborne_bit, _biped_slipping_bit };
enum { _collision_surface_climbable_bit, _collision_surface_breakable_bit };
enum { _object_mask_scenery = 64 };
enum { _collision_test_for_bipeds_dead_flags, _collision_test_for_bipeds_passthrough_living_flags,
    _collision_test_skip_player_bipeds_bit = 0 };
enum { _unit_state_leap_start = 1, _unit_state_leap_airborne, _material_effect_biped_jump, MCC_EFFECT_SUPER_JUMP };
#define TICKS_PER_SECOND 30
#define match_assert_valid_real_point3d(file, line, point) ((void)0)
#define match_assert_valid_real_vector3d(file, line, vector) ((void)0)
struct collision_plane { real t; real_point3d point; real_plane3d plane; long object_index, surface_index;
    unsigned char flags, breakable_surface_index; short material_index; };
struct vehicle_riding_state { int none; };
struct unit_animation_update_data { int none; };
struct game_globals_player_information { real stun_turning_penalty; };
static real const global_gravity = 0.0035651792f;
static real_plane3d const depths_of_hell;
static struct { boolean super_jump; } cheat;
/* (what a debug view alone reads) */
boolean debug_biped_skip_collision, debug_biped_physics, collision_debug_repeat;
real_point3d collision_debug_point;
real_vector3d collision_debug_vector;
real collision_debug_length, collision_debug_width, collision_debug_height;
static short collision_move_pill(unsigned long flags, real_point3d const *position, real_vector3d const *velocity, real height,
    real width, long ignored, real_point3d *clipped_position, real_vector3d *clipped_velocity, short most,
    struct collision_plane *collisions);
#define biped_get(index) ((struct biped_datum *)object_get(index))
#define object_get_type(index) ((void)(index), 0)
#define biped_build_flying_axes(forward, left, up) (*(left) = *(up) = *(forward))
#define biped_riding_claimed_support(physics, collisions, count, best) (best)
#define biped_riding_support(physics, collision) ((void)(collision))
#define biped_riding_cabin_carrier(physics, collisions, count) ((void)0)
#define biped_riding_get(biped, riding) ((void)(riding))
#define biped_riding_take_off(index, biped, riding) ((void)0)
#define vehicle_riding_jump_frame(riding, frame) (*(frame) = zero3d)
#define mcc_script_effect_enabled(effect) FALSE
#define actor_aim_jump(actor, biped, leap, magnitude, velocity) TRUE
#define biped_make_footstep(biped, effect, foot) ((void)0)
struct vr_hook_hand;
static struct vr_hook_hand const *vr_input_hook(int hand);
struct biped_physics;
/* (on no foe's vehicle: vr_board.c) */
static unsigned long vr_board_biped_pull(struct biped_physics *physics, unsigned long flags) { (void)physics; return flags; }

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
static int grip[2], trigger[2], grip_was[2], trigger_was[2], airborne, jumps;
static real_point3d mover_way;
static real stick[2], lowered;
/* the hands' way from where they are at rest */
static real_vector3d reached;

static void box_add(real x0, real y0, real z0, real x1, real y1, real z1)
{
    struct box *box = &boxes[box_count++];

    box->low[0] = x0 * METRE; box->low[1] = y0 * METRE; box->low[2] = z0 * METRE;
    box->high[0] = x1 * METRE; box->high[1] = y1 * METRE; box->high[2] = z1 * METRE;
}
/* a thing about a place (metres), so wide each way, with so much of leaves about it */
static int thing_add(short type, real x, real y, real z, real wide, real deep, real high, real leaves)
{
    struct thing *thing = &things[thing_count];
    real half[3];
    int k;

    if (thing_count >= THINGS)
        abort();
    half[0] = 0.5f * wide * METRE; half[1] = 0.5f * deep * METRE; half[2] = 0.5f * high * METRE;
    memset(thing, 0, sizeof(*thing));
    memset(&thing_objects[thing_count], 0, sizeof(thing_objects[0]));
    set_real_vector3d((real_vector3d *)&thing->matrix.position, x * METRE, y * METRE, z * METRE);
    for (k = 0; k < 3; k++)
    {
        thing->solid.low[k] = -half[k];
        thing->solid.high[k] = half[k];
        thing->leaves.low[k] = -half[k] - leaves * METRE;
        thing->leaves.high[k] = half[k] + leaves * METRE;
    }
    thing->leafy = leaves > 0;
    thing_objects[thing_count].object.type = type;
    thing_objects[thing_count].object.parent_object_index = NONE;
    return thing_count++;
}
static void object_get_velocities(long index, real_vector3d *velocity, real_vector3d *angular)
{
    struct object_datum *object = object_get(index);

    (void)angular;
    while (object->object.parent_object_index != NONE)
        object = object_get(object->object.parent_object_index);
    *velocity = object->object.translational_velocity;
}
static void world(void)
{
    static struct game_globals_falling_damage falling;

    falling.runtime_minimum_damage_velocity = 0.147f;
    game_globals.falling_damage.address = &falling;
    box_count = thing_count = mover_there = seated = dead = film = input_off = 0;
    memset(&body, 0, sizeof(body));
    memset(&hands, 0, sizeof(hands));
    memset(input, 0, sizeof(input));
    memset(grip, 0, sizeof(grip));
    memset(trigger, 0, sizeof(trigger));
    memset(stick, 0, sizeof(stick));
    jumps = 0;
    memset(&body_object, 0, sizeof(body_object));
    memset(&mover_object, 0, sizeof(mover_object));
    memset(&mover_way, 0, sizeof(mover_way));
    body_object.object.parent_object_index = mover_object.object.parent_object_index = NONE;
    mover_object.object.type = _object_type_vehicle;
    body_object.unit.player_index = body_object.unit.actor_index = body_object.unit.swarm_actor_index = NONE;
    body_object.object.up = up3d;
    body_object.biped.landing = NONE;
    body_object.biped.jump_recovery_timer = 60;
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
        for (int axis = 0; axis < 3; axis++)
            hands.hand[hand].place.n[axis] += reached.n[axis];
        vr_hook_hand_update(&input[hand], grip[hand], grip_was[hand], trigger[hand], trigger_was[hand], 1, 0,
            hook_ended[hand], hands.seconds);
        grip_was[hand] = grip[hand];
        trigger_was[hand] = trigger[hand];
    }
    vr_hook_frame(&hands);
}
/* the level stops the pill an axis at a time, in steps no longer than its
boxes are thick */
static short collision_move_pill(unsigned long flags, real_point3d const *position, real_vector3d const *velocity, real height,
    real width, long ignored, real_point3d *clipped_position, real_vector3d *clipped_velocity, short most,
    struct collision_plane *collisions)
{
    int step, axis, index;
    short count = 0;

    *clipped_position = *position;
    *clipped_velocity = *velocity;
    for (step = 0; step < 16; step++)
    {
        for (axis = 0; axis < 3; axis++)
        {
            real_point3d there = *clipped_position;

            there.n[axis] += clipped_velocity->n[axis] / 16;
            for (index = 0; index < box_count && !pill_in(&boxes[index], &there, height, width); index++)
                ;
            if (index == box_count)
            {
                *clipped_position = there;
                continue;
            }
            if (count < most)
            {
                memset(&collisions[count], 0, sizeof(*collisions));
                collisions[count].point = *clipped_position;
                collisions[count].plane.n.n[axis] = clipped_velocity->n[axis] > 0 ? -1 : 1;
                collisions[count].object_index = NONE;
                collisions[count].surface_index = index * 6 + axis * 2 + (clipped_velocity->n[axis] > 0);
                collisions[count++].material_index = 0;
            }
            clipped_velocity->n[axis] = 0;
        }
    }
    return count;
}
/* a tick as biped_update has it: its own means, the rope's, the level's; the
campaign's run, 2.7 world units a second, and what it gives a player */
static void tick(void)
{
    static struct unit_animation_update_data animation;

    now_time++;
    point_from_line3d(&mover_matrix.position, (real_vector3d *)&mover_way, 1, &mover_matrix.position);
    mover_object.object.translational_velocity = *(real_vector3d *)&mover_way;
    {
        int index;

        for (index = 0; index < thing_count; index++)
            point_from_line3d(&things[index].matrix.position, &thing_objects[index].object.translational_velocity, 1,
                &things[index].matrix.position);
    }
    if (seated)
        return;
    memset(&body.air_frame_velocity, 0, sizeof(body.air_frame_velocity));
    body.in_flags = (airborne ? FLAG(_biped_physics_in_airborne_bit) : 0) | (dead ? FLAG(_biped_physics_in_dead_bit) : 0);
    body.movement_desired.i = stick[0] * 2.7f / 30;
    body.movement_desired.j = stick[1] * 2.4f / 30;
    body.acceleration_maximum = 0.32f / 30;
    body.airborne_acceleration_maximum = 0.035f / 30;
    body.ground_tangential_velocity_max = REAL_MAX;
    body.minimum_normal_k = 0.7f;
    body.downhill_k0 = -0.3f; body.downhill_k1 = -0.6f; body.downhill_velocity_scale = 1;
    body.uphill_k0 = 0.3f; body.uphill_k1 = 0.6f; body.uphill_velocity_scale = 1;
    body.existing_support_surface_index = body.cabin_object_index = NONE;
    /* (a button is down for so many ticks) */
    body_object.unit.control_flags = jumps > 0 ? FLAG(_unit_control_jump_bit) : 0;
    jumps -= jumps > 0;
    vr_hook_biped_prepare(&body);
    biped_update_physics(&body);
    vr_hook_biped_land(&body);
    airborne = TEST_FLAG(body.out_flags, _biped_physics_out_airborne_bit) != 0;
    body.position = body.new_position;
    /* (the rest of biped_update: a hard landing brings one to one's knees) */
    body_object.object.translational_velocity = body.new_velocity;
    SET_FLAG(body_object.biped.flags, _biped_airborne_bit, airborne);
    if (body.landing_velocity > 0)
        body_object.biped.landing = body.landing_velocity * 30 < biped_definition.biped.minimum_hard_landing_velocity ? NONE : 1;
    biped_update_jumping(BODY, &animation);
    airborne = TEST_FLAG(body_object.biped.flags, _biped_airborne_bit) != 0;
    body.velocity = body_object.object.translational_velocity;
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
static int drew, foe_stuck;
static boolean vr_flung_draws(long index, real_point3d const *chest, real share)
{
    real_vector3d way;
    real left = normalize3d(vector_from_points3d(&mover_matrix.position, chest, &way)) - 1.5f * METRE;
    real step = MIN(22.0f * share, 16.0f) * SPEED;
    int axis;

    CHECK(index == MOVER && share == foe_comes, "the foe, by its weight");
    drew++;
    for (axis = 0; axis < 3 && !foe_stuck; axis++)
        mover_matrix.position.n[axis] += way.n[axis] * MIN(step, MAX(left, 0.0f));
    mover_object.object.bounding_sphere_center = mover_matrix.position;
    return left < 0.1f * METRE;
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
/* along the ground, metres a second */
static real across(void)
{
    return sqrtf(body.velocity.i * body.velocity.i + body.velocity.j * body.velocity.j) / SPEED;
}
/* feet over the ground, metres */
static real feet(void) { return (body.position.z - body.width) / METRE; }
/* a plain 800 m long, the player standing on it, the stick pushed ahead */
static void plain(void)
{
    world();
    box_add(-100, -100, -2, 700, 100, 0);
    stand(0, 0, 0);
    airborne = 0;
    stick[0] = 1;
    play(2);
}
/* the right hand's hook in the ground so many metres ahead, its trigger held;
the ticks from the shot to where the rope has let go by itself */
static int throw_ahead(real metres)
{
    int ticks;

    grip[1] = trigger[1] = 0;
    play(1);
    grip[1] = 1;
    play(5);
    aim_at(1, body.position.x / METRE + metres, body.position.y / METRE, 0);
    trigger[1] = 1;
    for (ticks = 0; ticks < 12 && !holds(1); ticks++)
        play(1);
    return holds(1);
}
/* (the same on every machine) */
static unsigned int random_state;
static real chance(void)
{
    random_state = random_state * 1664525 + 1013904223;
    return (random_state >> 8) / 16777216.0f;
}
static real within(real low, real high) { return low + (high - low) * chance(); }

/* a boulder: a convex body of many faces about the origin */
#define FACES 220
static real rock_faces[FACES][4];
static int rock_count;
static void rock_make(void)
{
    int k;

    for (k = 0; k < rock_count; k++)
    {
        real z = 1 - 2 * (k + 0.5f) / rock_count, turn = k * 2.3999632f, flat = sqrtf(1 - z * z);

        rock_faces[k][0] = flat * cosf(turn);
        rock_faces[k][1] = flat * sinf(turn);
        rock_faces[k][2] = z;
        rock_faces[k][3] = METRE * within(1.8f, 2.0f);
    }
}
/* the engine's numbers are no better than this a few hundred metres from the middle of a level: another error for each
ray, the same for the same one */
static real rock_error(float const from[3], float const to[3], int face)
{
    unsigned long hash = 2166136261u + face, bits;
    int k;

    for (k = 0; k < 6; k++)
    {
        memcpy(&bits, k < 3 ? &from[k] : &to[k - 3], sizeof(bits));
        hash = (hash ^ bits) * 16777619u;
        hash ^= hash >> 15;
    }
    return 2e-5f * ((hash >> 8 & 0xffff) / 32767.5f - 1);
}
static int rock_ray(float const from[3], float const to[3], struct vr_rope_met *met)
{
    real in = -1, out = 1e9f, next = -1;
    int k, face = -1;

    for (k = 0; k < rock_count; k++)
    {
        real *f = rock_faces[k], at = f[0] * from[0] + f[1] * from[1] + f[2] * from[2] - f[3] + rock_error(from, to, k);
        real way = f[0] * (to[0] - from[0]) + f[1] * (to[1] - from[1]) + f[2] * (to[2] - from[2]);

        if (way == 0)
        {
            if (at > 0)
                return 0;
        }
        else if (way < 0 && -at / way > in)
            next = in, in = -at / way, face = k;
        else if (way < 0)
            next = MAX(next, -at / way);
        else if (way > 0)
            out = MIN(out, -at / way);
    }
    /* (and it does not see a face hit by its edge, which the same ray the other way may) */
    if (face < 0 || in < 0 || in > 1 || in >= out || in - next < 2e-3f)
        return 0;
    memset(met, 0, sizeof(*met));
    met->thing = VR_ROPE_LEVEL;
    for (k = 0; k < 3; k++)
    {
        met->point[k] = from[k] + (to[k] - from[k]) * in;
        met->normal[k] = rock_faces[face][k];
    }
    return 1;
}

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
    CASE("trunk")
    {
        /* swung fast by a trunk 30 cm thick, in leaves: caught by the wood and by no leaf, though a tick goes by it whole */
        int leaves, met[2] = { 0, 0 };

        for (k = 0; k < 12; k++)
        {
            leaves = k & 1;
            world();
            box_add(-10, -10, 20, 10, 10, 22);
            thing_add(_object_type_scenery, 2, 0, 9, 0.3f, 0.3f, 6, leaves ? 1.5f : 0);
            if (leaves == 1)
                things[0].solid = (struct box){ { 9, 9, 9 }, { 9.1f, 9.1f, 9.1f } };
            stand(-6, -9, 7);
            fire(1, 0, 0, 20);
            CHECK(holds(1), "it bites");
            set_real_vector3d(&body.velocity, 0, 26 * SPEED, 0);
            body.position.x = 3 * METRE;
            body.position.y = (-9 + 0.07f * k) * METRE;
            body.position.z = 3 * METRE;
            vr_hook.chest = body.position;
            vr_hook.line[1].laid = 0;
            vr_hook.line[1].rope.length = 0;
            hands.hand[1].place = body.position;
            met[leaves] = 0;
            for (index = 0; index < 40; index++)
            {
                play(1);
                met[leaves] = MAX(met[leaves], vr_hook.line[1].path.count);
            }
            CHECK(leaves || met[0] >= 1, "%d: the trunk catches it", k);
            CHECK(!leaves || met[1] == 0, "%d: leaves do not (%d)", k, met[1]);
        }
        /* and a bend for each of its edges as one goes round it: more than the network is told of */
        {
            struct vr_rope_path path;
            struct network_vr_hook told;
            struct vr_hook_cable cable;
            real_point3d claw = { { -4 * METRE, 0, 0 } }, at;
            real most = 0;

            world();
            thing_add(_object_type_scenery, 0, 0, 0, 0.6f, 0.6f, 20, 0);
            at.x = -4 * METRE; at.y = -4 * METRE; at.z = 0;
            vr_rope_path_begin(&path, claw.n, at.n);
            for (index = 0; index <= 700; index++)
            {
                real angle = 3.926991f + index * 0.0174533f;

                at.x = 5.6f * METRE * cosf(angle);
                at.y = 5.6f * METRE * sinf(angle);
                vr_rope_path_tick(&path, claw.n, at.n, vr_hook_between);
                most = MAX(most, path.count);
            }
            CHECK(path.count >= 7 && path.count <= VR_ROPE_BENDS, "nearly twice round it (%d)", path.count);
            CHECK(path.wrapped < 9 * METRE, "close about it (%f)", path.wrapped / METRE);
            vr_hook.line[1].path = path;
            vr_hook.line[1].laid = 1;
            vr_hook.line[1].state = _vr_hook_holds;
            vr_hook.line[1].bite.kind = _vr_hook_level;
            vr_hook.line[1].bite.point = claw;
            hands.hand[1].place = at;
            vr_hook.hands = hands;
            CHECK(vr_hook_cable(1, &cable) && cable.point_count == path.count + 1, "all of it seen (%d)", cable.point_count);
            vr_hook_told(1, &told);
            CHECK(told.bend_count == NETWORK_VR_HOOK_BENDS, "and told in short (%d)", told.bend_count);
            for (; index >= 0; index--)
            {
                real angle = 3.926991f + index * 0.0174533f;

                at.x = 5.6f * METRE * cosf(angle);
                at.y = 5.6f * METRE * sinf(angle);
                vr_rope_path_tick(&path, claw.n, at.n, vr_hook_between);
            }
            CHECK(path.count == 0, "and off it again, all the way back (%d)", path.count);
        }
    }
    CASE("boulder")
    {
        /* most of a turn round one of 220 faces, or of few and wide, at three heights, by many boulders: never through it */
        int rock, height, through = 0, most = 0, left = 0, inside = 0;

        for (rock = 0; rock < 120; rock++)
        {
            random_state = rock * 7919 + 1;
            rock_count = rock < 40 ? FACES : 12 + rock % 20;
            rock_make();
            for (height = -1; height < 2; height++)
            {
                real_point3d claw = { { -5 * METRE, 0, height * 0.9f * METRE } }, at = { { 0, 0, height * -0.4f * METRE } };
                struct vr_rope_path path;
                struct vr_rope_met met;

                for (index = 0; index <= 1100; index++)
                {
                    real angle = 3.4f + 0.0065f * (index <= 550 ? index : 1100 - index);

                    at.x = 5 * METRE * cosf(angle);
                    at.y = 5 * METRE * sinf(angle);
                    if (!index)
                        vr_rope_path_begin(&path, claw.n, at.n);
                    vr_rope_path_tick(&path, claw.n, at.n, rock_ray);
                    through += rock_ray(vr_rope_path_pivot(&path), at.n, &met);
                    most = MAX(most, path.count);
                    for (k = 0; k < path.count; k++)
                    {
                        real over = -1;
                        int f;

                        for (f = 0; f < rock_count; f++)
                            over = MAX(over, dot_product3d((real_vector3d *)rock_faces[f], (real_vector3d *)path.bends[k].place) - rock_faces[f][3]);
                        inside += over < 0;
                    }
                }
                left += path.count;
            }
        }
        CHECK(most >= 5, "it lies on many (%d)", most);
        CHECK(most < VR_ROPE_BENDS, "and has room for all (%d)", most);
        CHECK(inside == 0, "no bend is in it (%d)", inside);
        CHECK(through == 0, "never through (%d)", through);
        CHECK(left == 0, "and comes off again (%d)", left);
    }
    CASE("things")
    {
        /* hung from a beam, over the edge of what stands there; then that goes */
        static struct { short type; real speed, door; int bends, stays; } const kinds[] =
        {
            /* a crate; a cart that stands, rolls slowly, drives off */
            { _object_type_scenery, 0, 0, 1, 1 }, { _object_type_vehicle, 0, 0, 1, 1 }, { _object_type_vehicle, 0.4f, 0, 1, 1 },
            { _object_type_vehicle, 6, 0, 1, 0 },
            /* a door that stands, and one that begins to move */
            { _object_type_machine, 0, 0, 1, 1 }, { _object_type_machine, 0, 0.1f, 1, 0 },
        };
        int kind;

        for (kind = 0; kind < 6; kind++)
        {
            struct vr_rope_path *path = &vr_hook.line[1].path;
            real_point3d was;
            real rope;

            world();
            box_add(-10, -10, 20, 10, 10, 22);
            thing_add(kinds[kind].type, 3.8f, 0, 12.5f, 6, 6, 1, 0);
            stand(-9, 0, 9);
            body.velocity.i = 2 * SPEED;
            fire(1, 0, 0, 20);
            for (index = 0; index < 200 && !path->count; index++)
                play(1);
            CHECK(path->count == kinds[kind].bends && path->bends[0].thing == THING, "%d: it lies on it (%d)", kind, path->count);
            rope = whole(1);
            was = *(real_point3d *)path->bends[0].place;
            thing_objects[0].object.translational_velocity.j = kinds[kind].speed * SPEED;
            thing_objects[0].device.position_velocity = kinds[kind].door;
            play(3);
            CHECK(path->count == kinds[kind].stays, "%d: then (%d)", kind, path->count);
            CHECK(fabsf(whole(1) - rope) < 0.02f, "%d: as long as it was (%f, %f)", kind, whole(1), rope);
            if (path->count)
                CHECK(fabsf(path->bends[0].place[1] - was.y - 3 * kinds[kind].speed * SPEED) < 0.001f, "%d: it goes along (%f)", kind,
                    (path->bends[0].place[1] - was.y) / METRE);
            things[0].out = 1;
            play(2);
            CHECK(path->count == 0 && holds(1), "%d: off what is gone", kind);
        }
        /* a cart rolls slowly to a rope that hangs still: it lies on that; a fast one goes through */
        for (kind = 0; kind < 2; kind++)
        {
            struct vr_rope_path path;
            real_point3d claw = { { 0, 0, 5 * METRE } }, at = { { 0, 0, -5 * METRE } };
            int most = 0;

            world();
            thing_add(_object_type_vehicle, 0, 2.2f, 0, 4, 4, 2, 0);
            thing_objects[0].object.translational_velocity.j = kind ? -8 * SPEED : -0.4f * SPEED;
            vr_rope_path_begin(&vr_hook.line[1].path, claw.n, at.n);
            vr_hook.lays = 1;
            for (index = 0; index < 60; index++)
            {
                things[0].matrix.position.y += thing_objects[0].object.translational_velocity.j;
                vr_hook_ride(&vr_hook.line[1]);
                vr_rope_path_tick(&vr_hook.line[1].path, claw.n, at.n, vr_hook_between);
                vr_hook_ride(&vr_hook.line[1]);
                path = vr_hook.line[1].path;
                most = MAX(most, path.count);
            }
            CHECK(kind ? !most : path.count == 2, "%d: about it (%d)", kind, path.count);
            if (!kind)
                CHECK(path.bends[0].place[1] < -0.55f * METRE && path.bends[0].place[1] > -0.75f * METRE, "pushed so far (%f)",
                    path.bends[0].place[1] / METRE);
        }
        /* and the hull of what its claw holds is not in its way */
        world();
        thing_add(_object_type_vehicle, 0, 0, 3, 4, 4, 2, 0);
        vr_hook.line[1].bite.kind = _vr_hook_object;
        vr_hook.line[1].bite.object_index = THING;
        vr_hook.lays = 1;
        {
            float const from[3] = { -9 * METRE, 0, 3 * METRE }, to[3] = { 9 * METRE, 0, 3 * METRE };
            struct vr_rope_met met;

            CHECK(!vr_hook_between(from, to, &met), "through what it holds");
            vr_hook.line[1].bite.kind = _vr_hook_level;
            CHECK(vr_hook_between(from, to, &met) && met.thing == THING, "and not through another");
            /* one that drives across before it does not hide it; carried by what flies, it is none to lie on */
            thing_add(_object_type_vehicle, -5, 0, 3, 2, 2, 2, 0);
            thing_objects[1].object.translational_velocity.j = 8 * SPEED;
            CHECK(vr_hook_between(from, to, &met) && met.thing == THING, "nor what drives before it");
            thing_objects[0].object.parent_object_index = THING + 1;
            CHECK(!vr_hook_between(from, to, &met), "nor on what is carried off");
            /* more leaves than it looks through, and the wall behind them */
            world();
            for (index = 0; index < 18; index++)
                thing_add(_object_type_scenery, -8 + 0.8f * index, 0, 3.2f, 0.1f, 0.1f, 0.1f, 0.3f);
            CHECK(!vr_hook_between(from, to, &met), "through leaves");
            box_add(7, -3, 0, 8, 3, 6);
            CHECK(vr_hook_between(from, to, &met) && met.thing == VR_ROPE_LEVEL, "the wall behind the leaves");
        }
        /* what it lies on put elsewhere: off it, and the rope no shorter */
        world();
        box_add(-10, -10, 20, 10, 10, 22);
        thing_add(_object_type_vehicle, 3.8f, 0, 12.5f, 6, 6, 1, 0);
        stand(-9, 0, 9);
        body.velocity.i = 2 * SPEED;
        fire(1, 0, 0, 20);
        for (index = 0; index < 200 && !vr_hook.line[1].path.count; index++)
            play(1);
        CHECK(vr_hook.line[1].path.count == 1, "it lies on it");
        {
            real speed = magnitude3d(&body.velocity), rope = whole(1);

            things[0].matrix.position.y += 5 * METRE;
            play(1);
            CHECK(!vr_hook.line[1].path.count && fabsf(whole(1) - rope) < 0.2f * METRE, "off it (%d, %.2f, not %.2f m)",
                vr_hook.line[1].path.count, whole(1) / METRE, rope / METRE);
            CHECK(magnitude3d(&body.velocity) < speed + 3 * SPEED, "and no yank (%.1f m/s)", magnitude3d(&body.velocity) / SPEED);
            /* (one that says it stands, a platform or a turret, and moves on: not on it again) */
            CHECK(!vr_hook_lies_on(&vr_hook.line[1], THING, VR_HOOK_LIES), "nor on it again");
            trigger[1] = grip[1] = 0;
            play(20);
            fire(1, 0, 0, 20);
            CHECK(holds(1) && vr_hook_lies_on(&vr_hook.line[1], THING, VR_HOOK_LIES), "but by the next throw");
        }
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
        int hauled = 0;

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
            hauled += vr_hook.vault > 0 && vr_hook.line[1].path.count;
        }
        CHECK(hauled > 3, "by the edge that the rope lies on (%d ticks)", hauled);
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
    CASE("arm-kept")
    {
        /* the hand not seen, kept where it was, then seen 11 cm lower: the leap draws nothing in */
        world();
        box_add(-20, -10, -1, 20, 10, 0);
        box_add(3, -10, 0, 20, 10, 8);
        stand(-3, 0, 0);
        body.position.z += 9 * METRE;
        fire(1, 12, 0, 8);
        play(90);
        vr_hook.line[1].pulled = 0;
        hands.hand[1].kept = 1;
        frame();
        hands.hand[1].kept = 0;
        lowered = 0.11f * METRE;
        frame();
        CHECK(holds(1) && vr_hook.line[1].pulled == 0, "the leap pulled (%f)", vr_hook.line[1].pulled);
        lowered = 0.19f * METRE;
        frame();
        CHECK(vr_hook.line[1].pulled > 0, "seen, the arm pulls");
        lowered = 0;
    }
    CASE("steer")
    {
        /* drawn 40 m along a hall, the arm moved half a second after the start: held still, a hand's breadth aside, raised,
        aside to either side, both at once, and with the setting off; then a turn of the view in the middle */
        static struct { real right, up; int on, leap; real rise_least, rise_most, side_least, side_most; } const arms[] =
        {
            { 0, 0, 1, 0, -0.05f, 0.05f, -0.05f, 0.05f }, { 0.3f, 0.17f, 1, 0, -0.05f, 0.05f, -0.05f, 0.05f },
            { 0, 0.45f, 1, 0, 2, 12, -0.05f, 0.05f }, { 0.6f, 0, 1, 0, -0.05f, 0.05f, 2, 12 },
            { -0.6f, 0, 1, 0, -0.05f, 0.05f, -12, -2 }, { 0.6f, 0.45f, 1, 0, 1, 12, 1, 12 },
            { 0.6f, 0.45f, 0, 0, -0.05f, 0.05f, -0.05f, 0.05f }, { 0.6f, 0.45f, 1, 1, -0.05f, 0.05f, -0.05f, 0.05f },
        };
        real_point3d plain[45];
        real most = 0;
        int arm;

        for (arm = 0; arm < 8; arm++)
        {
            real rise = 0, side = 0, fastest = 0;
            int part;

            world();
            box_add(-60, -40, -1, 60, 40, 0);
            box_add(40, -40, 0, 60, 40, 60);
            stand(0, 0, 0);
            body.position.z += 12 * METRE;
            hands.steers = arms[arm].on;
            fire(1, 40, 0, 13);
            CHECK(holds(1), "%d: it bites", arm);
            trigger[1] = 1;
            for (index = 0; index < 150; index++)
            {
                for (part = 0; part < 3; part++)
                {
                    real t = arms[arm].leap ? index >= 10 : PIN((index * 3 + part - 30) / 18.0f, 0, 1);

                    /* (it flies along x: its right is -y) */
                    set_real_vector3d(&reached, 0, -arms[arm].right * t * METRE, arms[arm].up * t * METRE);
                    frame();
                }
                tick();
                if (!arm && index < 45)
                    plain[index] = body.position;
                if (index < 45 && (body.position.z - plain[index].z) / METRE > fabsf(rise))
                    rise = (body.position.z - plain[index].z) / METRE;
                if (fabsf(body.position.y / METRE) > fabsf(side))
                    side = -body.position.y / METRE;
                fastest = MAX(fastest, magnitude3d(&body.velocity));
            }
            most = arm ? most : fastest;
            reached = *global_zero_vector3d;
            CHECK(rise >= arms[arm].rise_least && rise <= arms[arm].rise_most, "%d: it rises %.2f m", arm, rise);
            CHECK(side >= arms[arm].side_least && side <= arms[arm].side_most, "%d: it goes %.2f m aside", arm, side);
            CHECK(fastest <= most * 1.001f, "%d: no faster (%.2f, not %.2f m/s)", arm, fastest / SPEED,
                most / SPEED);
            CHECK(holds(1) && whole(1) < 1.6f * METRE, "%d: and comes in to the claw (%.2f m of rope left)", arm, whole(1) / METRE);
            if (logged)
                printf("steer %d: %.2f m up, %.2f m aside, %.1f m/s\n", arm, rise, side, fastest / SPEED);
        }
    }
    CASE("steer-in")
    {
        /* to a claw with nothing behind it: the arm out for a while and back, or held; flying across as it bites. It comes
        in, and does not go round it */
        static struct { real far, across, right, up; int from, to; } const flights[] =
        {
            { 40, 0, 0.6f, 0, 10, 40 }, { 40, 0, 0.6f, 0, 10, 30 }, { 40, 0, 0.6f, 0, 10, 400 }, { 30, 0, 0.6f, 0, 10, 40 },
            { 20, 0, 0.6f, 0, 5, 30 }, { 40, 0, 0, 0.45f, 10, 40 }, { 25, 12, 0, 0.45f, 5, 400 }, { 25, 12, -0.6f, 0, 5, 40 },
        };
        int flight;

        for (flight = 0; flight < 8; flight++)
        {
            real_point3d claw = { { flights[flight].far * METRE, 0, 13 * METRE } };
            real most = 0;

            world();
            box_add(flights[flight].far, -0.5f, 12.5f, flights[flight].far + 1, 0.5f, 13.5f);
            stand(0, 0, 0);
            body.position.z += 12 * METRE;
            hands.steers = 1;
            fire(1, flights[flight].far, 0, 13);
            CHECK(holds(1), "%d: it bites", flight);
            body.velocity.j = flights[flight].across * SPEED;
            trigger[1] = 1;
            for (index = 0; index < 200 && distance3d(&body.position, &claw) > 3 * METRE; index++)
            {
                int part, out = index >= flights[flight].from && index < flights[flight].to;

                for (part = 0; part < 3; part++)
                {
                    reached.j += PIN(-flights[flight].right * out * METRE - reached.j, -0.03f * METRE, 0.03f * METRE);
                    reached.k += PIN(flights[flight].up * out * METRE - reached.k, -0.03f * METRE, 0.03f * METRE);
                    frame();
                }
                tick();
                most = MAX(most, magnitude3d(&body.velocity));
            }
            reached = *global_zero_vector3d;
            /* (two ticks a metre) */
            CHECK(index < 2 * flights[flight].far, "%d: it comes in (%d ticks, %.2f m off)", flight, index,
                distance3d(&body.position, &claw) / METRE);
            CHECK(most < 30.5f * SPEED, "%d: no faster than a rope goes (%.1f m/s)", flight, most / SPEED);
        }
        /* and the view turned by the stick, a quarter turn in a second and by snaps, the hand half a metre ahead */
        for (flight = 0; flight < 2; flight++)
        {
            world();
            box_add(40, -40, 0, 60, 40, 60);
            stand(0, 0, 0);
            body.position.z += 12 * METRE;
            hands.steers = 1;
            reached.i = 0.5f * METRE;
            fire(1, 40, 0, 13);
            trigger[1] = 1;
            for (index = 0; index < 120; index++)
            {
                hands.heading = flight ? 0.26f * MIN(index / 3 / 5, 6) : PIN((index - 9) / 90.0f, 0, 1) * 1.57f;
                reached.i = 0.5f * METRE * cosf(hands.heading);
                reached.j = 0.5f * METRE * sinf(hands.heading);
                frame();
                if (index % 3 == 2)
                    tick();
            }
            reached = *global_zero_vector3d;
            hands.heading = 0;
            CHECK(fabsf(body.position.y) < 0.05f * METRE, "%d: a turn steers nothing (%.2f m)", flight, body.position.y / METRE);
        }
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
    CASE("weights")
    {
        /* a foe 12 m off: one that comes does and the player stays on their feet; of two of a weight each goes half the
        way; to a hunter the player goes; and a client's own machine moves no foe */
        for (index = 0; index < 4; index++)
        {
            real start, came;

            world();
            connection = index == 3 ? _game_connection_network_client : _game_connection_local;
            stand(0, 0, 0);
            airborne = 0;
            box_add(-90, -90, -1, 90, 90, 0);
            mover_there = 1;
            mover_object.object.type = _object_type_biped;
            foe_comes = index == 1 ? 0.5f : index == 2 ? 0.0f : 1.0f;
            drew = 0;
            mover_matrix.position = mover_object.object.bounding_sphere_center = (real_point3d){ { 12 * METRE, 0, 1.2f * METRE } };
            start = body.position.x;
            fire(1, 12, 0, 1.2f);
            CHECK(holds(1) && vr_hook.line[1].bite.kind == _vr_hook_foe, "it holds it (%d)", index);
            play(index == 3 ? 10 : 60);
            came = (body.position.x - start) / METRE;
            if (index == 3)
            {
                CHECK(!drew && holds(1) && fabsf(came) < 0.1f && !airborne, "its host's to move (%d, %f)", drew, came);
                continue;
            }
            CHECK(!holds(1), "let go of as they meet (%d: %f m apart, the anchor %f, %d bends, went %f)", index,
                distance3d(&vr_hook.chest, &mover_matrix.position) / METRE,
                distance3d(&vr_hook.chest, (real_point3d const *)vr_hook.line[1].rope.anchor) / METRE, vr_hook.line[1].path.count, came);
            CHECK(index == 0 ? fabsf(came) < 0.1f && !vr_hook.flying && drew > 10 : index == 1 ? came > 3.5f && came < 8.0f && drew > 5 :
                came > 8.5f && !drew, "the player went %f m (%d)", came, index);
        }
        /* and one that cannot come is let go of */
        world();
        connection = _game_connection_local;
        stand(0, 0, 0);
        airborne = 0;
        box_add(-90, -90, -1, 90, 90, 0);
        mover_there = foe_stuck = 1;
        mover_object.object.type = _object_type_biped;
        foe_comes = 1.0f;
        mover_matrix.position = mover_object.object.bounding_sphere_center = (real_point3d){ { 12 * METRE, 0, 1.2f * METRE } };
        fire(1, 12, 0, 1.2f);
        play(15);
        CHECK(holds(1), "it is given a while");
        play(15);
        CHECK(!holds(1), "and let go of");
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
    CASE("sling")
    {
        /* the hook in the ground ahead, the stick pushed on: along it and past it, never slower on the way, then a slide */
        static real const throws[4] = { 8, 15, 24, 45 };

        for (index = 0; index < 4; index++)
        {
            real fastest = 0, before = 0, last_up = 0, passed, began, up = 0;

            plain();
            began = body.position.x;
            CHECK(throw_ahead(throws[index]), "it bites at %.0f m", throws[index]);
            for (k = 0; k < 200 && holds(1); k++)
            {
                before = across();
                last_up = body.velocity.k / SPEED;
                play(1);
                CHECK(across() > before - 1.2f, "%.0f m, tick %d: held back (%.1f to %.1f m/s)", throws[index], k, before, across());
                CHECK(k < 2 || fabsf(body.velocity.k / SPEED - last_up) < 2.1f, "%.0f m, tick %d: a jerk (%.1f to %.1f m/s up)",
                    throws[index], k, last_up, body.velocity.k / SPEED);
                CHECK(k < 8 || feet() > 0.1f, "%.0f m, tick %d: on the ground (%.2f m)", throws[index], k, feet());
                fastest = MAX(fastest, across());
            }
            passed = across();
            up = body.velocity.k / SPEED;
            CHECK(!holds(1) && !vr_hook.vault, "%.0f m: past it", throws[index]);
            CHECK(passed > (index ? 19 : 14) && passed > fastest - 1.0f, "%.0f m: %.1f m/s of %.1f", throws[index], passed, fastest);
            CHECK(up > 2 && up < 6, "%.0f m: and up (%.1f m/s)", throws[index], up);
            for (k = 0; k < 90 && airborne; k++)
                play(1);
            printf("a throw of %.0f m: past the claw at %.1f m/s, feet down after %.1f m at %.1f m/s\n", throws[index], passed,
                (body.position.x - began) / METRE, across());
            CHECK(!airborne && across() > passed - 0.5f, "%.0f m: lands as fast (%.1f m/s)", throws[index], across());
        }
    }
    CASE("slide")
    {
        /* landed at 22 m/s with no jump: slower and slower, to rest, and in no tick more than the game's own ground holds back.
        The stick pulled back, it holds at once */
        for (index = 0; index < 2; index++)
        {
            real began, before, most = 0, first = 0;

            plain();
            CHECK(throw_ahead(24), "it bites");
            for (k = 0; k < 200 && (holds(1) || airborne); k++)
                play(1);
            stick[0] = index ? -1 : 0;
            began = body.position.x;
            for (k = 0; k < 90 && across() > 0.05f && body.velocity.i > 0; k++)
            {
                before = across();
                play(1);
                CHECK(airborne || body.velocity.i <= 0 || across() < before + 0.01f, "it slows down");
                most = MAX(most, before - across());
                if (k < 5)
                    first = MAX(first, before - across());
            }
            printf("a slide of %.1f m in %.2f s, the stick %s\n", (body.position.x - began) / METRE, k / 30.0f, index ? "back" : "let go");
            CHECK(most < 1.1f, "%.2f m/s in a tick", most);
            CHECK(index ? first > 0.8f : first < 0.25f, "at first %.2f m/s", first);
            CHECK(body.position.x - began < (index ? 9.5f : 17) * METRE && body.position.x - began > (index ? 5 : 9) * METRE,
                "%.1f m", (body.position.x - began) / METRE);
        }
    }
    CASE("hop")
    {
        /* a jump about the landing: from 8 ticks before the feet touch the ground to 8 after, on at the same speed; and as high
        as the game's own */
        int late;

        for (late = -8; late <= 8; late++)
        {
            real down, high = 0, began;
            int land, ticks = 0;

            plain();
            CHECK(throw_ahead(24), "it bites");
            while (holds(1))
                play(1);
            for (k = 0; k < 20; k++)
                play(1);
            /* (when it lands: the same flight, tried first) */
            {
                real_point3d position = body.position;
                real_vector3d velocity = body.velocity;

                for (land = 0; airborne && land < 90; land++)
                {
                    velocity.k -= VR_ROPE_GRAVITY;
                    position.z += velocity.k;
                    if (position.z - body.width < 0)
                        break;
                }
            }
            CHECK(land > 8, "a flight");
            for (k = 0; k < land + late; k++)
                play(1);
            down = across();
            jumps = 3;
            for (k = 0; k < 12 && !(airborne && body.velocity.k > 0); k++)
                play(1);
            CHECK(airborne && body.velocity.k / SPEED > 6, "%d ticks: it jumps", late);
            CHECK(across() > 20.5f, "%d ticks: as fast (%.1f of %.1f m/s)", late, across(), down);
            began = body.position.x;
            for (k = 0; k < 120 && airborne && !(!late && k > 24 && feet() < 1); k++)
            {
                play(1);
                high = MAX(high, feet());
            }
            CHECK(high > 2.5f && high < 3.6f, "%d ticks: %.2f m high", late, high);
            CHECK(across() > 20, "%d ticks: and lands so (%.1f m/s)", late, across());
            /* (and again as it lands, with no wait for the legs: a little slower each time) */
            if (!late)
            {
                real before = across();

                while (body.position.z - body.width + 3 * body.velocity.k > 0)
                    play(1);
                jumps = 3;
                for (k = 0; k < 5 && body.velocity.k <= 0; k++)
                    play(1);
                CHECK(k < 5 && across() < before - 1 && across() > before - 3, "again, %.1f m/s after %.1f", across(), before);
            }
            if (late % 4 == 0)
                printf("a jump %d ticks from the landing: %.1f m/s, %.1f m high, %.1f m further\n", late, across(), high,
                    (body.position.x - began) / METRE);
        }
        /* (not one pressed long before) */
        plain();
        CHECK(throw_ahead(24), "it bites");
        while (holds(1))
            play(1);
        for (k = 0; k < 15; k++)
            play(1);
        jumps = 2;
        CHECK(airborne, "it flies");
        play(1);
        CHECK(body.velocity.k / SPEED < 3, "past half a second no leap");
        for (k = 0; k < 90 && airborne; k++)
            play(1);
        play(3);
        CHECK(!airborne, "it lands, and stays");
    }
    CASE("leap")
    {
        /* a jump as the rope draws: that lets go, no speed is lost and the jump's is on top; and one within half a second of an
        open hand, once */
        for (index = 0; index < 3; index++)
        {
            real before, up;

            plain();
            CHECK(throw_ahead(45), "it bites");
            play(20);
            if (index)
            {
                grip[1] = trigger[1] = 0;
                /* (from higher up, so as to be still in the air) */
                body.position.z += index == 2 ? 2.8f * METRE : 0;
                play(index == 1 ? 6 : 18);
            }
            CHECK(airborne, "%d: in the air", index);
            before = across();
            up = body.velocity.k / SPEED;
            jumps = 3;
            play(1);
            if (index == 2)
            {
                CHECK(body.velocity.k / SPEED < up, "too late");
                continue;
            }
            frame();
            CHECK(!holds(1) && !input[1].out, "%d: let go of", index);
            CHECK(across() > before + 1 && across() < before + 3, "%d: faster (%.1f to %.1f m/s)", index, before, across());
            CHECK(body.velocity.k / SPEED > 5 && body.velocity.k / SPEED < 9.8f, "%d: and up (%.1f)", index, body.velocity.k / SPEED);
            play(4);
            up = body.velocity.k / SPEED;
            jumps = 3;
            play(1);
            CHECK(body.velocity.k / SPEED < up, "%d: not twice", index);
        }
        /* hardly drawn yet: it hops, and is drawn on */
        plain();
        CHECK(throw_ahead(45), "it bites");
        jumps = 2;
        play(2);
        CHECK(holds(1) && body.velocity.k > 4 * SPEED, "hops, the rope in the hand (%.1f)", body.velocity.k / SPEED);
        play(12);
        CHECK(holds(1) && across() > 15, "and drawn (%.1f m/s)", across());
        /* on the way over a ledge, once over its edge */
        world();
        box_add(-60, -60, -1, 60, 60, 0);
        box_add(20, -20, 0, 60, 20, 6);
        stand(0, 0, 0);
        airborne = 0;
        stick[0] = 1;
        grip[1] = 1;
        play(5);
        aim_at(1, 20, 0, 5);
        trigger[1] = 1;
        for (k = 0; k < 90 && !vr_hook.vault; k++)
            play(1);
        CHECK(vr_hook.vault > 0 && feet() < 6, "over the ledge");
        jumps = 3;
        for (k = 0; k < 40 && vr_hook.vault; k++)
        {
            play(1);
            CHECK(feet() > 5.9f || vr_hook.vault, "not from under it (%.1f m)", feet());
        }
        CHECK(body.velocity.k > 5 * SPEED && feet() > 5.9f, "it jumps at the top (%.1f m/s, %.1f m)", body.velocity.k / SPEED, feet());
        for (k = 0; k < 90 && airborne; k++)
            play(1);
        CHECK(feet() > 5.9f, "and stands up there");
    }
    CASE("chain")
    {
        /* hook, jump, hook, jump: each faster than the last, up to the fastest; the hops alone lose some */
        real began, last = 0;

        plain();
        began = body.position.x;
        for (index = 0; index < 4; index++)
        {
            CHECK(throw_ahead(30), "%d: it bites", index);
            for (k = 0; k < 200 && holds(1); k++)
                play(1);
            play(4);
            jumps = 3;
            play(2);
            printf("hook %d: %.1f m/s, %.0f m from where it began\n", index + 1, across(), (body.position.x - began) / METRE);
            CHECK(across() > last + 1 || across() > 29, "%d: %.1f m/s after %.1f", index, across(), last);
            CHECK(across() < 30.1f, "%d: no faster than that (%.1f)", index, across());
            last = across();
            for (k = 0; k < 14; k++)
                play(1);
        }
        for (index = 0; index < 8; index++)
        {
            for (k = 0; k < 120 && airborne && (body.velocity.k > 0 || feet() > 1); k++)
                play(1);
            jumps = 2;
            for (k = 0; k < 12 && body.velocity.k <= 0; k++)
                play(1);
        }
        CHECK(across() < 18, "hops alone do not keep it (%.1f)", across());
    }
    CASE("stops")
    {
        /* where it stands by the claw as ever: the stick let go of, or pulled back on the way; from high over it; a wall behind it */
        for (index = 0; index < 6; index++)
        {
            plain();
            /* (a still thing's top is ground as any other, one that moves is stood on) */
            if (index >= 4)
            {
                mover_there = 1;
                mover_matrix.position = (real_point3d){ { 20 * METRE, 0, -0.29f } };
                mover_way.x = index == 5 ? 0.3f * SPEED : 0;
            }
            if (index == 2)
            {
                stand(0, 0, 20);
                airborne = 1;
                box_add(-3, -3, 19, 1, 3, 20);
            }
            if (index == 3)
                box_add(26, -20, 0, 27, 20, 20);
            if (!index)
                stick[0] = 0;
            CHECK(throw_ahead(20), "%d: it bites", index);
            if (index >= 4)
            {
                play(3);
                CHECK(vr_hook.line[1].bite.kind == _vr_hook_object, "a thing");
                CHECK(vr_hook.line[1].sling.on == (index == 4), "%d: slung past it or not", index);
                continue;
            }
            if (index == 1)
            {
                play(10);
                CHECK(vr_hook.line[1].sling.on, "slung");
                stick[0] = -1;
            }
            for (k = 0; k < 120 && (holds(1) || vr_hook.vault); k++)
                play(1);
            if (index >= 2)
                stick[0] = 0;
            play(20);
            CHECK(fabsf(body.position.x / METRE - 20) < 3.0f, "%d: by it (%.1f m)", index, body.position.x / METRE);
        }
    }
    CASE("own")
    {
        /* without the hook the movement is the game's, to the last bit: runs, jumps, a jump held or pressed as it lands */
        static real_point3d places[2][240];

        for (index = 0; index < 2; index++)
        {
            real high = 0;

            plain();
            if (index)
                vr_hook.unit_index = NONE;
            /* (it hopped off a hook, and stopped, less than a second ago) */
            vr_hook.soft = VR_HOOK_SOFT_TICKS;
            vr_hook.hops = 1;
            for (k = 0; k < 240; k++)
            {
                if (k == 20 || k == 62 || k == 69 || k == 120)
                    jumps = k == 120 ? 40 : 3;
                stick[0] = k < 200;
                stick[1] = k > 60 && k < 100 ? 0.5f : 0;
                if (!index)
                    frame();
                tick();
                places[index][k] = body.position;
                high = MAX(high, feet());
            }
            CHECK(high > 2.8f && high < 3.2f, "the game's jump (%.2f m)", high);
        }
        CHECK(!memcmp(places[0], places[1], sizeof(places[0])), "the same");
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
            /* (and three of four halls have trees, crates and carts in them) */
            for (k = 0; k < seed % 4; k++)
            {
                real wide = within(0.3f, 3), high = within(2, 20);
                int thing = thing_add(k == 2 ? _object_type_vehicle : _object_type_scenery, within(-25, 25), within(-25, 25), high / 2,
                    wide, wide, high, k == 1 ? within(0.5f, 2) : 0);

                if (k == 2)
                    thing_objects[thing].object.translational_velocity.i = within(-0.4f, 0.4f) * SPEED;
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
                /* (jumps, as the ones before them are done) */
                if (chance() < 0.04f)
                    jumps = 1 + (int)within(0, 5);
                for (hand = 0; hand < 2; hand++)
                    reels |= holds(hand) && trigger[hand];
                reels |= jumps > 0 || vr_hook.wished > 0;
                before = energy();
                steered = stick[0] != 0 || stick[1] != 0;
                play(1);
                for (k = 0; k < 3; k++)
                    CHECK(body.position.n[k] == body.position.n[k] && body.velocity.n[k] == body.velocity.n[k],
                        "seed %d tick %d: a number", seed, index);
                CHECK(across() < 30.1f && fabsf(body.velocity.k) < 31.5f * SPEED, "seed %d tick %d: too fast (%f, %f)", seed, index,
                    across(), body.velocity.k / SPEED);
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
                        struct vr_rope_met met;

                        through += line->path.count < VR_ROPE_BENDS && vr_hook.vault <= 0 && line->bite.kind == _vr_hook_level &&
                            (vr_hook.lays = hand, vr_hook_between(line->path.count ? line->rope.anchor : line->path.claw, chest.n, &met));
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
