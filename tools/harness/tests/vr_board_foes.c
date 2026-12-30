/* a foe's vehicle boarded by a headset's player (port/linux/game/vr_board.c, whole), in a world of one Banshee or Ghost with
a pilot in it, whose nodes are the vehicle's own and whose seat's marker is where the models have it */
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
struct tag_block { long count; void *address; };
#define REAL_MAX 3.4028235e38f
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(a, low, high) ((a) < (low) ? (low) : (a) > (high) ? (high) : (a))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
#define TAG_BLOCK_GET_ELEMENT(block, index, type) ((type *)(block)->address + (index))
#define csmemset memset
#define _pi 3.14159265f
#define TICKS_PER_SECOND 30
#define square_root(a) sqrtf(a)
#define NUMBEROF(array) (sizeof(array) / sizeof(*(array)))
#define MAXIMUM_TRACKED_PLAYERS 16
#define magnitude_squared3d(v) dot(v, v)
enum { VR_HAND_LEFT, VR_HAND_RIGHT, VR_HAND_COUNT };

/* ---------- the engine's maths */

static real dot(real_vector3d const *a, real_vector3d const *b) { return a->i * b->i + a->j * b->j + a->k * b->k; }
static real magnitude3d(real_vector3d const *v) { return sqrtf(dot(v, v)); }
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
#define dot_product3d(a, b) dot(a, b)
static real normalize3d(real_vector3d *v)
{
    real length = magnitude3d(v);

    if (length < 1e-4f)
        return 0;
    scale_vector3d(v, 1 / length, v);
    return length;
}
static real_point3d *point_from_line3d(real_point3d const *p, real_vector3d const *v, real t, real_point3d *r)
{
    r->x = p->x + v->i * t; r->y = p->y + v->j * t; r->z = p->z + v->k * t;
    return r;
}
static real_vector3d *add_vectors3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *r)
{
    r->i = a->i + b->i; r->j = a->j + b->j; r->k = a->k + b->k;
    return r;
}
static real_vector3d *subtract_vectors3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *r)
{
    r->i = a->i - b->i; r->j = a->j - b->j; r->k = a->k - b->k;
    return r;
}
static real_vector3d const zero3d;
static real_vector3d const *global_zero_vector3d = &zero3d;
static real_vector3d *matrix4x3_transform_vector(real_matrix4x3 const *m, real_vector3d const *a, real_vector3d *r)
{
    real_vector3d v = *a;
    int k;

    for (k = 0; k < 3; k++)
        r->n[k] = m->forward.n[k] * v.i + m->left.n[k] * v.j + m->up.n[k] * v.k;
    return r;
}
static real_point3d *matrix4x3_transform_point(real_matrix4x3 const *m, real_point3d const *a, real_point3d *r)
{
    real_vector3d v = { { a->x, a->y, a->z } };

    matrix4x3_transform_vector(m, &v, &v);
    return point_from_line3d(&m->position, &v, 1, r);
}
static real_point3d *matrix4x3_inverse_transform_point(real_matrix4x3 const *m, real_point3d const *a, real_point3d *r)
{
    real_vector3d v;

    vector_from_points3d(&m->position, a, &v);
    r->x = dot(&v, &m->forward); r->y = dot(&v, &m->left); r->z = dot(&v, &m->up);
    return r;
}

/* ---------- the world: the player, a vehicle, its driver, and a wall */

#define PLAYER 1
#define VEHICLE 2
#define PILOT 3
#define CM (1.0f / 304.8f)
#define METRE 0.328f
#define SPEED (1.0f / (3.048f * TICKS_PER_SECOND))
enum { _object_type_biped, _object_type_vehicle, _object_mask_biped = 1, _object_mask_vehicle };
enum { _object_dead_bit = 2, _biped_airborne_bit = 0, _unit_control_jump_bit = 1, _unit_seat_driver_bit = 2 };
struct biped_physics;
enum { _collision_test_front_facing_surfaces_bit, _collision_test_back_facing_surfaces_bit,
    _collision_test_ignore_two_sided_surfaces_bit, _collision_test_ignore_invisible_surfaces_bit,
    _collision_test_ignore_breakable_surfaces_bit, _collision_test_structure_bit, _collision_test_objects_bit = 7,
    _collision_test_objects_vehicles_bit = 9, _collision_test_try_to_keep_location_valid_bit = 21,
    _collision_test_for_projectiles_flags = 0x1000E9 };
enum { _collision_result_none, _collision_result_structure, _collision_result_object };
#define VEHICLE_DEFINITION_TAG 'vehi'
struct node_block { short size; };
struct object
{
    int type;
    unsigned long damage_flags;
    long parent_object_index, owner_team_index;
    real_point3d position, bounding_sphere_center;
    real bounding_sphere_radius, shield_vitality, body_vitality;
    real_vector3d forward, up, translational_velocity;
    struct node_block node_matrices;
};
struct unit { long driver_object_index, player_index; unsigned long control_flags; real_vector3d desired_facing_vector, throttle; };
struct biped { unsigned long flags; };
struct object_datum { long definition_index; struct object object; struct unit unit; struct biped biped; };
#define unit_datum object_datum
#define biped_datum object_datum
struct unit_seat { unsigned long flags; char marker_name[32]; };
struct unit_definition { struct { struct tag_block seats; } unit; };
struct object_marker { real_matrix4x3 matrix; };
struct object_iterator { long index; };
struct sound_location { real_point3d position; real_vector3d forward; int game_location; };
struct collision_result { short type; real t; real_point3d point; long object_index; short material_type, region_index, node_index; };
struct collision_model_instance { long object_index; int model; };
struct collision_model_test_vector_result { short node_index, region_index; struct { real t; short material_index; } bsp_result; };

static struct object_datum things[4];
static int there[4];
static struct { struct unit_definition unit; unsigned long flags; short type; } vehicle_tag;
static struct unit_seat seats[2] = { { FLAG(_unit_seat_driver_bit), "driver" }, { FLAG(_unit_seat_driver_bit), "elite" } };
static real_matrix4x3 root, pilot_nodes[2];
static real_vector3d marker_from = { { -21.0f * CM, 0, 116.0f * CM } };
static long now_time = 100;
static int allowed = 1, setting = 1, film, client, alone = 1, rules, input_off, can_sit = 1, seated_at = NONE;
static int opened_canopy, softened, released, exited, ai_told, moved_to;
static long hook_at[2] = { NONE, NONE };
static int hook_level[2];
static real wall = 1e9f;

#define object_try_and_get(index) ((struct object_datum *)((index) != NONE && there[(index) & 3] ? &things[(index) & 3] : NULL))
#define object_get(index) object_try_and_get(index)
#define unit_get(index) object_try_and_get(index)
#define unit_try_and_get(index) object_try_and_get(index)
static struct object_datum *object_try_and_get_and_verify_type(long index, int mask)
{
    struct object_datum *object = object_try_and_get(index);

    return object && FLAG(object->object.type) == mask ? object : NULL;
}
static real_matrix4x3 *object_get_node_matrix(long index, short node)
{
    return index == VEHICLE ? &root : &pilot_nodes[node];
}
static short object_get_marker_by_name(long index, char const *name, struct object_marker *marker, short most)
{
    real_point3d at = { { marker_from.i, marker_from.j, marker_from.k } };

    CHECK(index == VEHICLE && !strcmp(name, "driver") && most == 1, "the first seat's marker");
    marker->matrix = root;
    matrix4x3_transform_point(&root, &at, &marker->matrix.position);
    return 1;
}
#define unit_definition_get(index) ((struct unit_definition const *)&vehicle_tag.unit)
#define tag_get(group, index) (&vehicle_tag)
static void object_iterator_new(struct object_iterator *iterator, int mask, int flags)
{
    CHECK(mask == _object_mask_vehicle && !flags, "vehicles alone");
    iterator->index = NONE;
}
static void *object_iterator_next(struct object_iterator *iterator)
{
    if (iterator->index != NONE || !there[VEHICLE])
        return NULL;
    iterator->index = VEHICLE;
    return &things[VEHICLE];
}
/* the hull: a box about the pilot, with nothing under it */
static boolean box_hit(real_point3d const *from, real_vector3d const *ray, real low_y, real *t)
{
    real_point3d a, b;
    real enter = 0, leave = 1;
    real low[3], high[3];
    int k;

    low[0] = -130 * CM; high[0] = 80 * CM; low[1] = -low_y; high[1] = low_y; low[2] = 60 * CM; high[2] = 230 * CM;
    point_from_line3d(from, ray, 1, &b);
    matrix4x3_inverse_transform_point(&root, from, &a);
    matrix4x3_inverse_transform_point(&root, &b, &b);
    for (k = 0; k < 3; k++)
    {
        real way = b.n[k] - a.n[k], one, two;

        if (fabsf(way) < 1e-9f)
        {
            if (a.n[k] < low[k] || a.n[k] > high[k])
                return FALSE;
            continue;
        }
        one = (low[k] - a.n[k]) / way; two = (high[k] - a.n[k]) / way;
        enter = MAX(enter, MIN(one, two)); leave = MIN(leave, MAX(one, two));
    }
    *t = enter;
    return enter <= leave && enter > 0;
}
static boolean collision_test_vector(unsigned long flags, real_point3d const *from, real_vector3d const *ray, long ignored,
    struct collision_result *collision)
{
    CHECK(TEST_FLAG(flags, _collision_test_objects_vehicles_bit) && ignored == PLAYER, "a hand feels vehicles");
    memset(collision, 0, sizeof(*collision));
    collision->object_index = VEHICLE;
    collision->type = _collision_result_object;
    return there[VEHICLE] && box_hit(from, ray, 60 * CM, &collision->t);
}
static boolean collision_model_instance_new(struct collision_model_instance *instance, long index)
{
    instance->object_index = index;
    return index == PILOT;
}
static boolean collision_model_test_vector(struct collision_model_instance const *instance, unsigned long flags,
    real_point3d const *from, real_vector3d const *ray, struct collision_model_test_vector_result *result)
{
    CHECK(flags == (FLAG(0) | FLAG(3)), "the surfaces of a projectile's vector: %lx", flags);
    memset(result, 0, sizeof(*result));
    result->node_index = 7;
    return box_hit(from, ray, 25 * CM, &result->bsp_result.t);
}
#define collision_model_get_material_type(model, index) 4
#define game_team_is_enemy(a, b) ((a) != (b))
#define game_time_get() now_time
#define vr_active() allowed
#define config_boolean(name) (!strcmp(name, "vr.board_foes") ? setting : 1)
#define network_game_distributed_client() client
#define vr_render_alone() alone
#define vr_rules_active() rules
#define player_input_enabled() (!input_off)
#define cinematic_in_progress() film
#define tag_loaded(group, name) ((void)(name), NONE)
#define scenario_location_from_point(location, point) ((void)(point))
#define unattached_impulse_sound_new(index, location, loud) ((void)(loud))
#define vr_haptic(hand, strong, seconds) ((void)(seconds))
#define biped_riding_clear(biped) ((void)(biped))
#define unit_open(index) (opened_canopy++)
#define ai_handle_exit_vehicle(index, vehicle) (ai_told++)
static void unit_exit_seat_end(long index)
{
    CHECK(ai_told == exited + 1, "the actor is told first");
    exited++;
    things[index].object.parent_object_index = NONE;
    /* (as the game's own: beside a Banshee, to the right) */
    things[index].object.position.y -= 200 * CM;
    things[VEHICLE].unit.driver_object_index = NONE;
    things[index].object.translational_velocity = zero3d;
}
#define object_set_position(index, place, forward, up) (things[index].object.position = *(place), moved_to++)
#define unit_can_enter_seat(index, vehicle, seat, out) ((void)(out), can_sit && things[VEHICLE].unit.driver_object_index == NONE && \
    (seat) == 0)
static boolean unit_enter_seat(long index, long vehicle, short seat)
{
    CHECK(index == PLAYER && vehicle == VEHICLE, "the player");
    things[PLAYER].object.parent_object_index = VEHICLE;
    things[VEHICLE].unit.driver_object_index = PLAYER;
    seated_at = seat;
    return TRUE;
}
#define vr_hook_holds(hand) hook_at[hand]
static long guest_hook = NONE;
#define network_vr_hook_held(index, hand) ((index) == PLAYER && (hand) == 1 ? guest_hook : NONE)
#define vr_hook_holds_level(hand) (hook_level[hand])
#define vr_hook_release() (released++, hook_at[0] = hook_at[1] = NONE)
#define vr_hook_soften(index) (softened++)
/* the network: what is said, and who is told */
enum { _game_connection_local, _game_connection_network_client, _game_connection_network_server };
static int connection;
#define game_connection() connection
static struct { int count, what, value, ride; long vehicle; real_vector3d way; } sent, told;
static int soft_landings, set_seat = NONE;
#define network_vr_hook_lands_softly(index) (soft_landings++)
#define network_objects_set_seat(index, vehicle, seat) (set_seat = (seat))
static void network_vr_board_send(long unit, short what, long vehicle, short value, byte ride, real_vector3d const *way)
{
    CHECK(unit == PLAYER && client, "a client's own player alone");
    sent.count++; sent.what = what; sent.vehicle = vehicle; sent.value = value; sent.ride = ride;
    sent.way = way ? *way : zero3d;
}
static void network_vr_board_tell(long unit, short what, long vehicle, short value, byte ride)
{
    CHECK(unit == PLAYER, "whose");
    if (connection != _game_connection_network_server)
        return;
    told.count++; told.what = what; told.vehicle = vehicle; told.value = value; told.ride = ride;
}
static char last_log[300];
static void platform_log(char const *format, ...)
{
    va_list arguments;

    va_start(arguments, format);
    vsnprintf(last_log, sizeof(last_log), format, arguments);
    va_end(arguments);
    if (getenv("BOARD_LOG"))
        fprintf(stderr, "%ld %s\n", now_time, last_log);
}

static struct { long unit_index; } vr_view = { PLAYER };

/* (the table is written for the game's own compilers) */
#pragma GCC diagnostic ignored "-Wmissing-braces"
#include "under_test.inc"

/* ---------- playing it */

static struct vr_board_hands hands;
/* the eyes on foot, and where the view had them */
static real_point3d foot_eyes, eyes;
static real turned, heading;
static real_point3d drawn;
static int viewed;

static void turn_vehicle(real yaw, real pitch, real roll)
{
    real cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    real_vector3d left = { { -sy, cy, 0 } }, up = { { -sp * cy, -sp * sy, cp } };
    struct object *vehicle = &things[VEHICLE].object;
    int k;

    root.scale = 1;
    root.forward.i = cp * cy; root.forward.j = cp * sy; root.forward.k = sp;
    for (k = 0; k < 3; k++)
    {
        root.left.n[k] = left.n[k] * cr + up.n[k] * sr;
        root.up.n[k] = up.n[k] * cr - left.n[k] * sr;
    }
    vehicle->forward = root.forward;
    vehicle->up = root.up;
}

/* the nodes where the vehicle is, and the pilot's: his pelvis and head */
static void place_nodes(void)
{
    static real_point3d const bones[2] = { { { -21 * CM, 0, 112 * CM } }, { { 59 * CM, 0, 131 * CM } } };
    int k;

    root.position = things[VEHICLE].object.position;
    things[VEHICLE].object.bounding_sphere_center = root.position;
    for (k = 0; k < 2; k++)
        matrix4x3_transform_point(&root, &bones[k], &pilot_nodes[k].position);
    if (things[PILOT].object.parent_object_index == VEHICLE)
        things[PILOT].object.bounding_sphere_center = things[PILOT].object.position = pilot_nodes[0].position;
}

static void world(short type)
{
    memset(things, 0, sizeof(things));
    there[PLAYER] = there[VEHICLE] = there[PILOT] = 1;
    vehicle_tag.type = type;
    vehicle_tag.unit.unit.seats.count = 2;
    vehicle_tag.unit.unit.seats.address = seats;
    things[PLAYER].object.type = things[PILOT].object.type = _object_type_biped;
    things[VEHICLE].object.type = _object_type_vehicle;
    things[PLAYER].object.parent_object_index = things[VEHICLE].object.parent_object_index = NONE;
    things[PLAYER].object.owner_team_index = 1;
    things[PILOT].object.owner_team_index = things[VEHICLE].object.owner_team_index = 2;
    things[PILOT].object.parent_object_index = VEHICLE;
    things[PILOT].object.shield_vitality = things[PILOT].object.body_vitality = 1;
    things[PILOT].object.node_matrices.size = sizeof(pilot_nodes);
    things[VEHICLE].unit.driver_object_index = PILOT;
    things[VEHICLE].object.bounding_sphere_radius = 1;
    things[VEHICLE].object.position.z = 10;
    turn_vehicle(0, 0, 0);
    place_nodes();
    hands.unit_index = PLAYER;
    hands.metre = METRE;
    hands.seconds = 1.0f / 90.0f;
    vr_board_reset();
}

/* a hand somewhere of the vehicle's (cm, ahead, to the left, up), empty */
static void hand_at(int hand, real x, real y, real z, int closed)
{
    real_point3d at = { { x * CM, y * CM, z * CM } };

    matrix4x3_transform_point(&root, &at, &hands.hand[hand].palm);
    hands.hand[hand].empty = TRUE;
    hands.hand[hand].closed = closed;
}
static void hands_off(void)
{
    hand_at(0, 0, 400, 200, 0);
    hand_at(1, 0, 400, 200, 0);
}
static void stand(real x, real y, real z)
{
    real_point3d at = { { x * CM, y * CM, z * CM } };

    matrix4x3_transform_point(&root, &at, &things[PLAYER].object.position);
    drawn = things[PLAYER].object.bounding_sphere_center = things[PLAYER].object.position;
}

/* a frame: the view, and what the hands do */
static void frame(void)
{
    /* (what is drawn on foot is a tick behind: render_interpolation.c) */
    foot_eyes = drawn;
    foot_eyes.z += 0.62f;
    viewed = vr_board_view(&foot_eyes, hands.seconds, &eyes, &turned);
    if (!viewed)
        eyes = foot_eyes;
    else
        heading += turned;
    hands.eyes = eyes;
    vr_board_frame(&hands);
}

/* a tick: the ride's, the vehicle's move, and the player's by the hooks that bipeds.c calls */
static void tick(void)
{
    struct biped_physics physics;
    struct object *player = &things[PLAYER].object;
    unsigned long flags;

    now_time++;
    drawn = player->position;
    vr_board_tick();
    if (there[VEHICLE])
        add_vectors3d((real_vector3d *)&things[VEHICLE].object.position, &things[VEHICLE].object.translational_velocity,
            (real_vector3d *)&things[VEHICLE].object.position);
    place_nodes();
    if (player->parent_object_index != NONE)
        return;
    memset(&physics, 0, sizeof(physics));
    physics.biped_index = PLAYER;
    physics.position = player->position;
    physics.width = 0.2f;
    physics.new_velocity = player->translational_velocity;
    physics.new_velocity.k -= 0.0035f;
    vr_board_biped_prepare(&physics);
    flags = vr_board_biped_pull(&physics, FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_vehicles_bit) |
        FLAG(_collision_test_front_facing_surfaces_bit));
    CHECK(TEST_FLAG(flags, _collision_test_structure_bit), "the level stops the player always");
    if (vr_board_rides(PLAYER, NONE))
        CHECK(!TEST_FLAG(flags, _collision_test_objects_vehicles_bit), "the vehicle does not push its rider");
    add_vectors3d((real_vector3d *)&physics.position, &physics.new_velocity, (real_vector3d *)&physics.new_position);
    physics.new_position.x = MIN(physics.new_position.x, wall);
    vr_board_biped_land(&physics);
    player->position = player->bounding_sphere_center = physics.new_position;
    player->translational_velocity = physics.new_velocity;
}
static void ticks(int count)
{
    while (count-- > 0)
    {
        tick();
        frame(); frame(); frame();
    }
}

/* on a Banshee's flank by the hook, settled */
static void hooked(real side)
{
    stand(-60, side * 160, 40);
    frame();
    hook_at[VR_HAND_LEFT] = PILOT;
    tick();
    hands_off();
    ticks(25);
    CHECK(vr_board_riding() && released == 1, "the rope brings them on: %s", last_log);
}
static void grip_tail(void)
{
    stand(-190, 0, 0);
    hands_off();
    frame();
    hand_at(0, -120, 0, 215, 0);
    frame();
    CHECK(vr_render_board_hold(0) && !vr_render_board_hold(1), "the hand feels the hull");
    hand_at(0, -120, 0, 215, 1);
    frame();
    CHECK(vr_board_riding(), "the grip takes it: %s", last_log);
    ticks(25);
}
static void off_and_seated(void)
{
    CHECK(exited == 1 && seated_at == 0, "the pilot is out and the player in, the same tick: %d %d", exited, seated_at);
    CHECK(!vr_board_riding() && things[VEHICLE].unit.driver_object_index == PLAYER, "theirs");
}

/* ---------- the cases */

static void on_by_hand(void)
{
    world(4);
    grip_tail();
    CHECK(strstr(last_log, "tail") != NULL, "%s", last_log);
    /* a friend's is not, nor an empty one, nor one on its side, nor a tank */
    world(4);
    things[PILOT].object.owner_team_index = 1;
    stand(-190, 0, 0);
    hand_at(0, -120, 0, 215, 0); frame(); hand_at(0, -120, 0, 215, 1); frame();
    CHECK(!vr_board_riding() && !vr_render_board_hold(0), "a friend's vehicle");
    world(4);
    things[VEHICLE].unit.driver_object_index = NONE;
    stand(-190, 0, 0);
    hand_at(0, -120, 0, 215, 0); frame(); hand_at(0, -120, 0, 215, 1); frame();
    CHECK(!vr_board_riding(), "an empty one is the game's own to enter");
    world(1);
    stand(-190, 0, 0);
    hand_at(0, -120, 0, 215, 0); frame(); hand_at(0, -120, 0, 215, 1); frame();
    CHECK(!vr_board_riding(), "a tank has no place");
    /* a hand that was closed before it came is no grip */
    world(4);
    stand(-190, 0, 0);
    hand_at(0, -190, 0, 400, 1); frame(); hand_at(0, -120, 0, 215, 1); frame();
    CHECK(!vr_board_riding(), "a closed hand grips nothing");
}

static void where(void)
{
    int kind;

    for (kind = 0; kind < 7; kind++)
    {
        world(4);
        setting = kind != 0; film = kind == 1; client = kind == 2 || kind == 6; alone = kind < 2 || kind == 5; rules = kind == 4 || kind == 6;
        input_off = kind == 5;
        stand(-190, 0, 0);
        hand_at(0, -120, 0, 215, 0); frame(); hand_at(0, -120, 0, 215, 1); frame();
        CHECK(vr_board_riding() == (kind == 4 || kind == 6),
            "off, a film, another's game, an ordinary server, a VR server, no control, another's VR server: %d", kind);
        CHECK(vr_board_target(PLAYER, PILOT) == (kind == 4 || kind == 6), "nor is a blow another's: %d", kind);
        setting = 1; film = client = rules = input_off = 0; alone = 1;
    }
}

static void by_hook(void)
{
    world(5);
    things[VEHICLE].object.translational_velocity.i = 20 * SPEED;
    hooked(-1);
    CHECK(vr_board_rides(PLAYER, VEHICLE) && !vr_board_rides(PLAYER, 3) && !vr_board_rides(PILOT, NONE), "whose ride");
    CHECK(fabsf(things[PLAYER].object.translational_velocity.i - 20 * SPEED) < 1e-4f, "with it");
    /* and too far off, the rope goes on pulling; its wing does not run them over */
    world(5);
    stand(-60, -700, 40);
    frame();
    ticks(60);
    CHECK(!vr_board_apart(PLAYER, VEHICLE), "a vehicle in the way does");
    hook_at[0] = PILOT;
    CHECK(vr_board_apart(PLAYER, VEHICLE) && !vr_board_apart(PILOT, VEHICLE), "by its driver");
    hook_at[0] = VEHICLE;
    ticks(3);
    CHECK(vr_board_apart(PLAYER, VEHICLE) && !vr_board_apart(PLAYER, PILOT), "by itself");
    CHECK(!vr_board_riding() && hook_at[0] == VEHICLE, "from too far");
}

static void canopy(void)
{
    struct collision_result met;
    real_point3d from;
    real_vector3d ray = { { 0, 0.5f, -0.2f } };

    world(5);
    hooked(-1);
    /* shut, the hull is met; and beaten twice it opens */
    memset(&met, 0, sizeof(met));
    met.type = _collision_result_object; met.object_index = VEHICLE; met.t = 0.1f;
    from = root.position; from.y -= 80 * CM; from.z += 180 * CM; from.x -= 20 * CM;
    CHECK(!vr_board_meets(PLAYER, &from, &ray, &met) && met.object_index == VEHICLE, "a shut canopy is what a blow meets");
    vr_board_struck(PLAYER, VEHICLE, 1);
    CHECK(!opened_canopy, "one blow is not enough");
    vr_board_struck(PLAYER, VEHICLE, 1);
    CHECK(opened_canopy == 1, "two are");
    CHECK(!vr_board_meets(PLAYER, &from, &ray, &met) && met.object_index == PILOT && met.node_index == 7 && met.t > 0.1f,
        "the driver behind the hull is met");
    ray.j = -0.5f;
    met.object_index = VEHICLE;
    CHECK(vr_board_meets(PLAYER, &from, &ray, &met) && met.object_index == VEHICLE, "the open hull takes no blow");
    /* torn up by the hand: slowly it does not come */
    world(5);
    released = 0;
    hooked(-1);
    hand_at(0, -20, -60, 200, 0); frame();
    hand_at(0, -20, -60, 200, 1); frame();
    {
        int step;

        for (step = 1; step <= 200; step++)
        {
            hand_at(0, -20, -60, 200 + step * 0.2f, 1);
            frame();
        }
        CHECK(opened_canopy == 1, "slowly");
        for (step = 1; step <= 10; step++)
        {
            hand_at(0, -20, -60, 240 + step * 3.0f, 1);
            frame();
        }
    }
    CHECK(opened_canopy == 2, "torn up");
}

static void beaten(void)
{
    world(4);
    grip_tail();
    vr_board_struck(PLAYER, PILOT, 1);
    things[PILOT].object.shield_vitality = 0.3f;
    tick();
    CHECK(vr_board_riding() && !exited, "his shield holds");
    vr_board_struck(PLAYER, PILOT, 1);
    things[PILOT].object.shield_vitality = 0;
    things[VEHICLE].object.translational_velocity.i = 15 * SPEED;
    tick();
    off_and_seated();
    CHECK(things[PILOT].object.translational_velocity.i > 20 * SPEED, "thrown ahead of it: %g m/s",
        things[PILOT].object.translational_velocity.i / SPEED);
    CHECK(TEST_FLAG(things[PILOT].biped.flags, _biped_airborne_bit) && things[PILOT].object.position.z > 10, "through the air");
}

static void killed(void)
{
    world(4);
    grip_tail();
    vr_board_struck(PLAYER, PILOT, 1);
    /* (the game has the dead out of their seats) */
    things[PILOT].object.damage_flags = FLAG(_object_dead_bit);
    things[PILOT].object.parent_object_index = NONE;
    things[VEHICLE].unit.driver_object_index = NONE;
    tick();
    CHECK(!exited && seated_at == 0 && !vr_board_riding(), "the seat of the dead");
    CHECK(things[PILOT].object.translational_velocity.i > 5 * SPEED, "who is thrown all the same");
}

static void tough(void)
{
    int blow;

    world(4);
    grip_tail();
    for (blow = 0; blow < 4; blow++)
    {
        CHECK(!exited, "not yet: %d", blow);
        vr_board_struck(PLAYER, PILOT, 1);
        tick();
    }
    off_and_seated();
}

static void grabbed(void)
{
    int step;

    world(4);
    grip_tail();
    hand_at(1, -21, 0, 130, 0); frame();
    hand_at(1, -21, 0, 130, 1); frame();
    ticks(3);
    CHECK(!exited, "held");
    for (step = 1; step <= 12; step++)
    {
        hand_at(1, -21, step * 3.0f, 130, 1);
        frame();
    }
    tick();
    off_and_seated();
    CHECK(things[PILOT].object.translational_velocity.j > 6 * SPEED && fabsf(things[PILOT].object.translational_velocity.i) < SPEED,
        "the way he was pulled");
}

/* a hand that closed near him and goes at him has not taken hold of him: it is a fist, whose blow is the melee's. One
that goes away from him, up or aside has */
static void jabbed(void)
{
    static struct { real x, y, z; int pulls; } const ways[] = {
        { 1, 0, -0.35f, 0 }, { 0.9f, 0.4f, -0.3f, 0 }, { -1, 0, 0.3f, 1 }, { 0, 1, 0, 1 }, { 0, -1, 0, 1 }, { 0, 0, 1, 1 } };
    size_t which;
    int step;

    for (which = 0; which < sizeof(ways) / sizeof(*ways); which++)
    {
        exited = ai_told = 0; seated_at = NONE;
        world(4);
        grip_tail();
        hand_at(1, -41, 0, 130, 0); frame();
        CHECK(!vr_render_board_pull(1), "open");
        hand_at(1, -41, 0, 130, 1); frame();
        CHECK(vr_render_board_pull(1) && !vr_render_board_pull(0), "it has him: a fist strikes nothing");
        for (step = 1; step <= 12; step++)
        {
            hand_at(1, -41 + step * 4 * ways[which].x, step * 4 * ways[which].y, 130 + step * 4 * ways[which].z, 1);
            frame();
            CHECK(ways[which].pulls || step < 4 || !vr_render_board_pull(1), "%d: the blow is the fist's by 16 cm", (int)which);
        }
        tick();
        CHECK(exited == ways[which].pulls, "%d: %s", (int)which, exited ? "pulled off" : "still there");
    }
}

/* the hook of a hand that struck with its trigger closed bites what they ride, or who drives it: they stay on */
static void shot(void)
{
    int bitten;

    for (bitten = 0; bitten < 2; bitten++)
    {
        world(5);
        released = 0;
        hooked(1);
        hook_at[1] = bitten ? PILOT : VEHICLE;
        ticks(3);
        CHECK(vr_board_riding() && released == 2 && hook_at[1] == NONE, "%d: %s, %d", bitten, last_log, released);
    }
    /* (one that the other hand has elsewhere goes there) */
    hook_at[0] = VEHICLE;
    hook_at[1] = 0;
    there[0] = 1;
    things[0].object.parent_object_index = NONE;
    ticks(1);
    CHECK(!vr_board_riding() && hook_at[1] == 0, "elsewhere: %s", last_log);
    hook_at[0] = hook_at[1] = NONE;
    /* in the level it takes them once it has held: not in the time that a fist takes to land */
    world(5);
    released = 0;
    hooked(1);
    hook_level[0] = 1;
    ticks(8);
    CHECK(vr_board_riding(), "shot by a fist: %s", last_log);
    hook_level[0] = 0;
    ticks(1);
    hook_level[0] = 1;
    ticks(8);
    CHECK(vr_board_riding(), "and by the next: %s", last_log);
    ticks(4);
    CHECK(!vr_board_riding(), "meant: %s", last_log);
    hook_level[0] = 0;
}

/* the arms' swing is a run on foot, and two fists that beat on what they ride are none */
static void arms(void)
{
    world(5);
    CHECK(!vr_render_can_run(), "no VR server's");
    rules = 1;
    CHECK(vr_render_can_run(), "on foot");
    hooked(1);
    CHECK(!vr_render_can_run(), "astride");
    rules = 0;
}

/* at a fighter's speed, a hand that only holds on is not taken for one that pulls */
static void steady(void)
{
    world(5);
    things[VEHICLE].object.translational_velocity.i = 20 * SPEED;
    hooked(1);
    vr_board_struck(PLAYER, VEHICLE, 2);
    {
        int step;

        for (step = 0; step < 60; step++)
        {
            tick();
            hand_at(0, -21, 10, 120, step > 2);
            frame(); frame();
        }
    }
    CHECK(vr_board_riding() && !exited, "%s", last_log);
}

/* the driver goes from where they sat, away from the player, and the hull that they lay in does not throw them back */
static void outward(void)
{
    unsigned long all = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_vehicles_bit);
    real side;
    int dead;

    for (side = -1; side <= 1; side += 2)
    {
        for (dead = 0; dead < 2; dead++)
        {
            struct biped_physics physics;
            real_point3d sat;

            world(5);
            exited = ai_told = released = 0; seated_at = NONE;
            hooked(side);
            vr_board_struck(PLAYER, VEHICLE, 3);
            memset(&physics, 0, sizeof(physics));
            physics.biped_index = PILOT;
            CHECK(vr_board_biped_pull(&physics, all) == all, "one who sits there is no matter of it");
            sat = pilot_nodes[0].position;
            vr_board_struck(PLAYER, PILOT, 4);
            if (dead)
            {
                things[PILOT].object.damage_flags = FLAG(_object_dead_bit);
                things[PILOT].object.parent_object_index = NONE;
                things[PILOT].object.position.y -= 200 * CM;
                things[VEHICLE].unit.driver_object_index = NONE;
            }
            tick();
            CHECK(-side * things[PILOT].object.translational_velocity.j > 5 * SPEED, "%d: away from the player", dead);
            CHECK(distance3d(&things[PILOT].object.position, &sat) < 80 * CM &&
                -side * (things[PILOT].object.position.y - sat.y) > 20 * CM, "%d: from the seat: %.2f", dead,
                (things[PILOT].object.position.y - sat.y) / CM);
            CHECK(vr_board_biped_pull(&physics, all) == FLAG(_collision_test_structure_bit), "through the hull, not the level");
        }
    }
}

static void leap(void)
{
    world(5);
    things[VEHICLE].object.translational_velocity.i = 20 * SPEED;
    hooked(1);
    things[PLAYER].unit.control_flags = FLAG(_unit_control_jump_bit);
    tick();
    CHECK(!vr_board_riding() && softened == 1, "off, and the fall is soft");
    CHECK(things[PLAYER].object.translational_velocity.k > 4 * SPEED && things[PLAYER].object.translational_velocity.j > 2 * SPEED &&
        things[PLAYER].object.translational_velocity.i > 19 * SPEED, "up and away, with its speed");
    /* the rope that still holds does not take it at once */
    hook_at[0] = VEHICLE;
    ticks(3);
    CHECK(!vr_board_riding(), "again at once");
    /* a jump that was held as they came on is no leap */
    world(5);
    released = 0;
    things[PLAYER].unit.control_flags = FLAG(_unit_control_jump_bit);
    tick();
    hooked(1);
}

static void opened(void)
{
    int step;

    world(4);
    grip_tail();
    CHECK(vr_board_riding(), "one hand alone may let go");
    ticks(20);
    hand_at(0, -120, 5, 215, 0); hand_at(1, -120, -5, 215, 0); frame();
    hand_at(0, -120, 5, 215, 1); hand_at(1, -120, -5, 215, 1);
    ticks(15);
    /* one opened to strike: still on */
    hand_at(1, -120, -5, 215, 0);
    ticks(20);
    CHECK(vr_board_riding(), "a hand to fight with");
    hand_at(0, -120, 5, 215, 0);
    ticks(20);
    CHECK(vr_board_riding(), "nor by the other after it");
    /* nor both that only touched it */
    hand_at(0, -120, 5, 215, 1); hand_at(1, -120, -5, 215, 1);
    ticks(2);
    hand_at(0, -120, 5, 215, 0); hand_at(1, -120, -5, 215, 0);
    ticks(20);
    CHECK(vr_board_riding(), "a touch is no hold");
    /* nor after one has been at the driver */
    hand_at(0, -120, 5, 215, 1); hand_at(1, -120, -5, 215, 1);
    ticks(15);
    hand_at(1, -21, 0, 130, 0);
    ticks(10);
    hand_at(1, -21, 0, 130, 1);
    ticks(5);
    hand_at(0, -120, 5, 215, 0); hand_at(1, -21, 0, 130, 0);
    ticks(20);
    CHECK(vr_board_riding(), "a fight that ends is no letting go");
    hand_at(0, -120, 5, 215, 1); hand_at(1, -120, -5, 215, 1);
    ticks(15);
    hand_at(0, -120, 5, 215, 0); hand_at(1, -120, -5, 215, 0);
    for (step = 0; step < 12; step++)
        frame();
    CHECK(vr_board_riding(), "not in a moment");
    ticks(6);
    CHECK(!vr_board_riding(), "both opened: %s", last_log);
}

static void ends(void)
{
    /* wrecked, gone, upside down, the player dead, a film, a hook elsewhere, a checkpoint, a new map */
    int kind;

    for (kind = 0; kind < 8; kind++)
    {
        world(5);
        released = 0;
        hooked(1);
        softened = 0;
        switch (kind)
        {
        case 0: things[VEHICLE].object.damage_flags = FLAG(_object_dead_bit); break;
        case 1: there[VEHICLE] = 0; break;
        case 2: turn_vehicle(0, 0, 2.5f); break;
        case 3: things[PLAYER].object.damage_flags = FLAG(_object_dead_bit); break;
        case 4: film = 1; hands.unit_index = NONE; break;
        case 5: hook_at[1] = 0; there[0] = 1; break;
        case 6: now_time -= 50; stand(500, 900, 0); break;
        case 7: vr_board_reset(); there[VEHICLE] = 0; break;
        }
        frame();
        if (kind == 6 || kind == 7)
        {
            CHECK(!vr_board_riding(), "over before a tick: %d", kind);
            CHECK(!viewed || kind == 6, "the view is the game's");
        }
        tick();
        frame();
        CHECK(!vr_board_riding() && seated_at == NONE, "over: %d", kind);
        if (kind == 6)
            CHECK(fabsf(things[PLAYER].object.translational_velocity.i) < SPEED, "nothing of the ride is left");
        CHECK(softened == (kind == 0 || kind == 1 || kind == 2 || kind == 4 || kind == 5), "a fall from it is soft: %d", kind);
        if (kind == 4)
            CHECK(!vr_board->seen && vr_board->glide == 0.0f, "after the film the eyes come from the ride's place");
        film = 0; hook_at[1] = NONE; hands.unit_index = PLAYER;
    }
    /* a checkpoint of this very tick, as a restore that the clock does not show: all of it is over */
    world(5);
    released = 0;
    hooked(1);
    frame();
    CHECK(vr_board_riding() && vr_board->seen, "on it");
    vr_board_checkpoint();
    CHECK(!vr_board_riding() && !vr_board->seen && vr_board->glide == 0.0f && !vr_board->leaves, "told of it");
    frame();
    CHECK(!vr_board_riding(), "and over");
}

/* who comes off a vehicle that moves is inside its hull: it does not run them over, till they have come down clear of it */
static void apart(void)
{
    int step;

    world(5);
    things[VEHICLE].object.translational_velocity.i = 20 * SPEED;
    hooked(1);
    CHECK(vr_board_apart(PLAYER, VEHICLE) && !vr_board_apart(PLAYER, PILOT) && !vr_board_apart(PILOT, VEHICLE), "as it rides");
    things[VEHICLE].object.damage_flags = FLAG(_object_dead_bit);
    things[VEHICLE].object.translational_velocity.i = 0;
    ticks(1);
    CHECK(!vr_board_riding() && things[PLAYER].object.translational_velocity.i > 19 * SPEED, "a wreck stops, its rider does not");
    SET_FLAG(things[PLAYER].biped.flags, _biped_airborne_bit, TRUE);
    for (step = 0; step < 100; step++)
    {
        CHECK(vr_board_apart(PLAYER, VEHICLE), "in the air: %d", step);
        tick();
    }
    SET_FLAG(things[PLAYER].biped.flags, _biped_airborne_bit, FALSE);
    tick();
    CHECK(!vr_board_apart(PLAYER, VEHICLE), "down and clear");
    /* the driver too; and it is not for ever */
    world(4);
    grip_tail();
    vr_board_struck(PLAYER, PILOT, 9);
    tick();
    CHECK(vr_board_apart(PILOT, VEHICLE) && !vr_board_apart(PLAYER, VEHICLE), "whom it was taken from");
    for (step = 0; step < 151; step++)
        tick();
    CHECK(!vr_board_apart(PILOT, VEHICLE), "for ever");
}

static void leaves(void)
{
    world(5);
    hooked(1);
    things[PILOT].object.parent_object_index = NONE;
    things[VEHICLE].unit.driver_object_index = NONE;
    tick();
    CHECK(!exited && seated_at == 0, "the seat that he left");
    CHECK(magnitude3d(&things[PILOT].object.translational_velocity) < SPEED, "and he is not thrown");
    /* none to take: off */
    world(5);
    released = 0; seated_at = NONE; can_sit = 0;
    hooked(1);
    things[VEHICLE].unit.driver_object_index = NONE;
    things[PILOT].object.parent_object_index = NONE;
    tick();
    CHECK(!vr_board_riding() && seated_at == NONE, "%s", last_log);
}

static void swept(void)
{
    world(5);
    things[VEHICLE].object.translational_velocity.i = 10 * SPEED;
    hooked(1);
    wall = things[PLAYER].object.position.x + 0.1f;
    ticks(3);
    CHECK(vr_board_riding(), "a graze is nothing");
    ticks(12);
    CHECK(!vr_board_riding() && strstr(last_log, "wall"), "%s", last_log);
}

/* the view: level by its making (no roll nor pitch is given), its turn the vehicle's yaw and no faster than the eyes take, no
jump, and a jolt softened */
static void view(void)
{
    real yaw = 0, most_step = 0, most_turn = 0, jolt = 0, z;
    real_point3d was;
    int step, index;

    world(5);
    stand(-60, 160, 40);
    hands_off();
    frame();
    was = eyes;
    hook_at[0] = VEHICLE;
    tick();
    for (step = 0; step < 90; step++)
    {
        frame();
        most_step = MAX(most_step, distance3d(&eyes, &was) / METRE * 90);
        was = eyes;
        if (step % 3 == 2)
            tick();
    }
    CHECK(viewed && most_step < 18, "it glides to its place: %g m/s", most_step);
    CHECK(fabsf(heading) < 1e-3f, "a coming on turns nobody: %g", heading);
    /* a hull that rolls and pitches turns no heading */
    for (step = 0; step < 90; step++)
    {
        turn_vehicle(0, 0.3f * sinf(step * 0.1f), 0.7f * sinf(step * 0.07f));
        place_nodes();
        frame();
        most_turn = MAX(most_turn, fabsf(turned));
    }
    CHECK(most_turn < 0.003f, "level: %g", most_turn);
    /* one that spins: slower, and all of it in the end */
    turn_vehicle(0, 0, 0); place_nodes(); frame();
    heading = 0;
    for (step = 0; step < 30; step++)
    {
        yaw += 0.05f;
        turn_vehicle(yaw, 0, 0); place_nodes(); frame();
        CHECK(fabsf(turned) <= 0.79f / 90, "faster than the eyes take: %g", turned * 90 * 57.3f);
    }
    for (step = 0; step < 300; step++)
        frame();
    CHECK(fabsf(heading - yaw) < 0.01f, "and it comes round: %g of %g", heading, yaw);
    /* a jolt of 6 m/s upward: the first frames give it less than the hull has */
    for (index = 0; index < 60; index++)
        frame();
    z = eyes.z;
    for (index = 0; index < 4; index++)
    {
        things[VEHICLE].object.position.z += 6.0f / 90 / 3.048f;
        place_nodes();
        frame();
    }
    jolt = (eyes.z - z) / (4 * 6.0f / 90 / 3.048f);
    CHECK(jolt < 0.6f, "the legs give: %g of it", jolt);
    /* and off: no jump */
    vr_board_let_go("a test", FALSE);
    was = eyes;
    most_step = 0;
    for (step = 0; step < 60; step++)
    {
        frame();
        most_step = MAX(most_step, distance3d(&eyes, &was) / METRE * 90);
        was = eyes;
    }
    CHECK(!viewed && most_step < 18, "back it glides: %g m/s", most_step);
}

static void steers(void)
{
    struct unit *unit = &things[VEHICLE].unit;
    real yaw, was = 0;
    int step;

    world(5);
    hooked(1);
    for (step = 0; step < 60; step++)
    {
        unit->desired_facing_vector.i = -0.6f; unit->desired_facing_vector.j = 0.2f; unit->desired_facing_vector.k = -0.77f;
        unit->throttle.i = 1;
        vr_board_steers(VEHICLE);
        yaw = atan2f(unit->desired_facing_vector.j, unit->desired_facing_vector.i);
        CHECK(yaw - was < 15.1f / 57.2958f / 30 && yaw >= was, "no faster than 15 degrees a second");
        CHECK(fabsf(unit->desired_facing_vector.k) < 0.181f && fabsf(magnitude3d(&unit->desired_facing_vector) - 1) < 1e-3f, "steep");
        CHECK(unit->throttle.i == 0.5f, "half its throttle");
        was = yaw;
    }
    CHECK(was > 0.45f, "it does turn: %g", was);
    vr_board_let_go("a test", FALSE);
    unit->desired_facing_vector.k = -0.77f;
    vr_board_steers(VEHICLE);
    CHECK(unit->desired_facing_vector.k == -0.77f, "its own again");
}

static void legs(void)
{
    float hips[3], feet[2][3], knees[2][3], forward[3];
    int side;

    for (side = -1; side < 2; side += 2)
    {
        world(5);
        released = 0;
        hooked((real)side);
        CHECK(vr_board_legs(PLAYER, hips, feet, knees, forward) && !vr_board_legs(PILOT, hips, feet, knees, forward), "whose");
        vr_board_legs(PLAYER, hips, feet, knees, forward);
        CHECK((hips[1] - root.position.y) * side > 60 * CM, "on that side");
        CHECK((feet[0][1] - feet[1][1]) > 30 * CM, "the left foot to the left: the legs are not crossed");
        CHECK(hips[2] > feet[0][2] && hips[2] > feet[1][2] && forward[0] > 0.99f, "sitting");
    }
}

/* a client's own player: the hands are here, the vehicle and its driver the host's */
static void asks(void)
{
    struct network_vr_board word = { 0 };
    int step, rides;

    client = 1; connection = _game_connection_network_client; alone = 0; rules = 1;
    world(5);
    sent.count = 0;
    hooked(-1);
    CHECK(sent.count == 1 && sent.what == _network_vr_board_on && sent.vehicle == VEHICLE && sent.value == 0, "told: the right side");
    rides = sent.ride;
    vr_board_struck(PLAYER, VEHICLE, 2);
    CHECK(sent.what == _network_vr_board_open && !opened_canopy && vr_board->open, "its canopy is the host's to open");
    vr_board_struck(PLAYER, PILOT, 4); tick();
    CHECK(!exited && vr_board_riding(), "nor is he beaten off here");
    vr_board->thrown = TRUE; vr_board->throw_way.i = 0; vr_board->throw_way.j = 3; vr_board->throw_speed = 8; tick();
    CHECK(!exited && sent.what == _network_vr_board_throw && fabsf(sent.way.j / SPEED - 8) < 0.01f && sent.ride == rides, "nor thrown");
    word.what = _network_vr_board_on; word.vehicle_index = VEHICLE; word.count = (byte)rides;
    vr_board_told(0, PLAYER, TRUE, &word);
    /* he is off, there: a while to be seated in */
    things[PILOT].object.parent_object_index = NONE; things[VEHICLE].unit.driver_object_index = NONE;
    ticks(50);
    CHECK(vr_board_riding() && seated_at == NONE, "the seat is the host's to give");
    word.what = _network_vr_board_seat; word.count = (byte)(rides - 1); word.value = 1;
    vr_board_told(0, PLAYER, TRUE, &word);
    CHECK(vr_board_riding() && set_seat == NONE, "a word of another ride");
    word.count = (byte)rides; step = sent.count;
    vr_board_told(0, PLAYER, TRUE, &word);
    CHECK(!vr_board_riding() && set_seat == 1 && sent.count == step, "the host seats them");
    /* off by a leap, told how fast; and no word of the host's holds for a while */
    things[PLAYER].object.parent_object_index = NONE; things[PILOT].object.parent_object_index = VEHICLE;
    things[VEHICLE].unit.driver_object_index = PILOT; released = 0;
    ticks(60); hooked(1);
    CHECK(sent.value == 1 && sent.ride == ((rides + 1) & 255), "the left side, another ride: %d", sent.ride);
    things[PLAYER].unit.control_flags = FLAG(_unit_control_jump_bit); tick(); things[PLAYER].unit.control_flags = 0;
    CHECK(!vr_board_riding() && sent.what == _network_vr_board_off && sent.way.k > 4.9f * SPEED && sent.way.j > 2 * SPEED, "off");
    CHECK(vr_board_settles(PLAYER) && !vr_board_rides(PLAYER, NONE), "where they are is theirs yet");
    ticks(40);
    CHECK(!vr_board_settles(PLAYER), "and then the host's");
    /* a host that says nothing, and one that says no */
    world(5); released = 0; hooked(1); ticks(100);
    CHECK(!vr_board_riding(), "not for ever: %s", last_log);
    world(5); released = 0; hooked(1);
    word.what = _network_vr_board_off; word.count = (byte)sent.ride;
    vr_board_told(0, PLAYER, TRUE, &word);
    CHECK(!vr_board_riding(), "refused");
    /* the host has a ride that this machine ended, its word lost */
    word.what = _network_vr_board_on; word.count = 77; sent.count = 0;
    vr_board_told(0, PLAYER, TRUE, &word);
    CHECK(sent.count == 1 && sent.what == _network_vr_board_off && sent.ride == 77 && sent.vehicle == VEHICLE, "said again");
    /* a friend has the seat */
    world(5); released = 0; hooked(1); things[PILOT].object.owner_team_index = 1; tick();
    CHECK(!vr_board_riding() && sent.what == _network_vr_board_off, "a friend's now");
}

/* the same on the host: another machine's player, by its words */
static boolean says(short what, short value, byte ride, real speed)
{
    struct network_vr_board word;

    word.what = what; word.value = value; word.count = ride; word.vehicle_index = VEHICLE;
    word.way.i = word.way.k = 0; word.way.j = speed * SPEED;
    return vr_board_guest(3, PLAYER, &word);
}
static void guest_on(void)
{
    world(5);
    hands.unit_index = NONE; released = 0; exited = ai_told = 0; seated_at = NONE; opened_canopy = 0; told.count = 0; soft_landings = 0;
    stand(-60, -160, 40);
    CHECK(says(_network_vr_board_on, 0, 9, 0), "taken: %s", last_log);
    tick();
    CHECK(told.count == 1 && told.what == _network_vr_board_on && told.ride == 9 && !told.value && !released, "and everybody told, once");
}
static void guest(void)
{
    float hips[3], feet[2][3], knees[2][3], forward[3];
    int step;

    connection = _game_connection_network_server; alone = 0; rules = 1;
    guest_on();
    ticks(25);
    CHECK(told.count == 1, "no more of it");
    ticks(90);
    CHECK(told.count == 2 && told.what == _network_vr_board_on && told.ride == 9, "but to who came later: %d", told.count);
    CHECK(vr_board_rides(PLAYER, VEHICLE) && !vr_board_riding() && vr_board_anyone(), "theirs, not this machine's");
    CHECK(vr_board_legs(PLAYER, hips, feet, knees, forward) && (hips[1] - root.position.y) < -60 * CM, "on the right side");
    CHECK(distance3d(&things[PLAYER].object.position, &vr_boards[4].wanted) < 5 * CM, "held there");
    /* no word of another ride; no throw before it is open */
    CHECK(!says(_network_vr_board_throw, 0, 8, 7), "of another ride");
    says(_network_vr_board_throw, 0, 9, 7); tick(); CHECK(!exited, "through a shut canopy");
    CHECK(says(_network_vr_board_open, 0, 9, 0) && opened_canopy == 1, "opened");
    says(_network_vr_board_open, 0, 9, 0); CHECK(opened_canopy == 1, "once");
    says(_network_vr_board_throw, 0, 9, 7); tick();
    CHECK(exited == 1 && seated_at == 0 && things[PILOT].object.translational_velocity.j > 5 * SPEED, "thrown their way, and they are seated");
    CHECK(told.what == _network_vr_board_seat && !told.value && told.ride == 9, "and told so");
    step = told.count; tick(); CHECK(told.count == step, "once");
    /* on, open and thrown at once, from where they stood: they are not there yet */
    world(5); hands.unit_index = NONE; stand(-60, -800, 40); exited = ai_told = 0; seated_at = NONE;
    CHECK(says(_network_vr_board_on, 0, 1, 0) && says(_network_vr_board_open, 0, 1, 0), "taken"); says(_network_vr_board_throw, 0, 1, 9);
    tick(); CHECK(!exited, "thrown from afar"); ticks(40); CHECK(!exited, "nor later");
    says(_network_vr_board_throw, 0, 1, 9); tick(); CHECK(exited == 1, "but from their place");
    /* the tick may find it over: they were told that it began, and are told that it ended */
    world(5); hands.unit_index = NONE; stand(-60, -160, 40); told.count = 0; says(_network_vr_board_on, 0, 1, 0);
    CHECK(told.count == 1 && told.what == _network_vr_board_on, "told at once"); there[VEHICLE] = 0; tick();
    CHECK(told.count == 2 && told.what == _network_vr_board_off, "and of its end");
    /* a second one not taken: the first is over for all */
    guest_on(); setting = 0; CHECK(!says(_network_vr_board_on, 0, 10, 0), "the host's setting is off"); setting = 1; tick();
    CHECK(told.what == _network_vr_board_off && told.vehicle == VEHICLE && !vr_board_anyone(), "not on the first for ever");
    /* the other rider has the seat: a friend's vehicle */
    guest_on(); things[PILOT].object.owner_team_index = 1; says(_network_vr_board_open, 0, 9, 0); ticks(20);
    exited = 0; says(_network_vr_board_throw, 0, 9, 7); tick();
    CHECK(!exited && told.what == _network_vr_board_off && !vr_board_rides(PLAYER, NONE), "a friend is not thrown");
    /* beaten: by the blows that the host deals for them */
    guest_on(); vr_board_struck(PLAYER, PILOT, 3); tick(); CHECK(!exited, "his shield holds");
    vr_board_struck(PLAYER, PILOT, 1); tick(); CHECK(exited == 1 && seated_at == 0, "beaten off");
    guest_on(); vr_board_struck(PLAYER, VEHICLE, 9); CHECK(!opened_canopy, "a canopy opens by their word alone");
    /* off by their word, no faster than one can */
    guest_on(); things[VEHICLE].object.translational_velocity.i = 0; says(_network_vr_board_off, 0, 9, 5); tick();
    CHECK(told.what == _network_vr_board_off && soft_landings == 1 && fabsf(things[PLAYER].object.translational_velocity.j / SPEED - 5) < 0.1f,
        "off at their speed: %f", things[PLAYER].object.translational_velocity.j / SPEED);
    CHECK(vr_board_apart(PLAYER, VEHICLE), "and not run over");
    guest_on(); says(_network_vr_board_off, 0, 9, 90); tick();
    CHECK(fabsf(things[PLAYER].object.translational_velocity.j / SPEED) < 0.1f, "but not at any");
    /* what ends it here is told */
    guest_on(); turn_vehicle(0, 0, 3); tick(); CHECK(told.what == _network_vr_board_off && !vr_board_rides(PLAYER, NONE), "turned over");
    guest_on(); film = 1; tick(); film = 0; CHECK(told.what == _network_vr_board_off, "a film");
    guest_on(); SET_FLAG(things[PLAYER].object.damage_flags, _object_dead_bit, TRUE); tick(); CHECK(told.what == _network_vr_board_off, "dead");
    /* on their rope, before they are on */
    world(5); hands.unit_index = NONE; stand(-60, -700, 40); ticks(60);
    CHECK(!vr_board_apart(PLAYER, VEHICLE), "run over"); guest_hook = VEHICLE;
    CHECK(vr_board_apart(PLAYER, VEHICLE), "their rope's"); guest_hook = NONE;
    /* back at a checkpoint, their machine is told that they are on nothing */
    guest_on(); now_time -= 30; tick(); CHECK(told.what == _network_vr_board_off && !vr_board_rides(PLAYER, NONE), "a checkpoint");
    /* refused */
    world(5); stand(-60, -160, 40); things[PILOT].object.owner_team_index = 1; CHECK(!says(_network_vr_board_on, 0, 1, 0), "a friend's");
    world(5); stand(-60, -1100, 40); CHECK(!says(_network_vr_board_on, 0, 1, 0), "from afar");
    world(5); stand(-60, -700, 40); CHECK(says(_network_vr_board_on, 0, 1, 0), "a vehicle flies on in the word's way");
    world(1); stand(-60, -160, 40); CHECK(!says(_network_vr_board_on, 0, 1, 0), "a tank");
    CHECK(!says(_network_vr_board_off, 0, 1, 0) && !vr_board_anyone(), "nor off what they are not on");
}

/* and on a third machine: a body on a vehicle, no more */
static void others(void)
{
    struct network_vr_board word = { _network_vr_board_on, 1, 4, VEHICLE };
    float hips[3], feet[2][3], knees[2][3], forward[3];

    client = 1; connection = _game_connection_network_client; alone = 0; rules = 1;
    world(5); hands.unit_index = NONE; stand(-60, 160, 40); sent.count = 0;
    vr_board_told(6, PLAYER, FALSE, &word);
    ticks(25);
    CHECK(vr_board_settles(PLAYER) && vr_board_legs(PLAYER, hips, feet, knees, forward) && hips[1] - root.position.y > 60 * CM, "on it");
    /* it is steered on from where it faces, and a word again changes nothing of that */
    {
        struct unit *unit = &things[VEHICLE].unit;
        int k;

        turn_vehicle(2.0f, 0, 0); vr_board_told(6, PLAYER, FALSE, &word); word.count++; vr_board_told(6, PLAYER, FALSE, &word);
        for (k = 0; k < 30; k++)
        {
            unit->desired_facing_vector.i = cosf(2.4f); unit->desired_facing_vector.j = sinf(2.4f); unit->desired_facing_vector.k = 0;
            vr_board_steers(VEHICLE);
        }
        CHECK(fabsf(atan2f(unit->desired_facing_vector.j, unit->desired_facing_vector.i) - 2.26f) < 0.02f, "from its own way: %f",
            atan2f(unit->desired_facing_vector.j, unit->desired_facing_vector.i));
        vr_board_told(6, PLAYER, FALSE, &word); unit->desired_facing_vector.i = cosf(2.4f); unit->desired_facing_vector.j = sinf(2.4f);
        vr_board_steers(VEHICLE);
        CHECK(atan2f(unit->desired_facing_vector.j, unit->desired_facing_vector.i) > 2.25f, "told again");
        turn_vehicle(0, 0, 0); place_nodes(); ticks(2);
    }
    vr_board_struck(PLAYER, PILOT, 9); tick();
    CHECK(!exited && !sent.count, "nothing of the fight is decided here");
    word.what = _network_vr_board_off; vr_board_told(6, PLAYER, FALSE, &word);
    CHECK(!vr_board_settles(PLAYER) && !vr_board_anyone(), "off, and where the host has them at once");
    word.what = _network_vr_board_on; vr_board_told(6, PLAYER, FALSE, &word); there[VEHICLE] = 0; tick();
    CHECK(!vr_board_anyone(), "it is no more");
}

/* many a play by chance: whatever comes, it ends, and nobody is in two places */
static void fuzz(void)
{
    int play, step;

    srand(5);
    for (play = 0; play < 400; play++)
    {
        world(play & 1 ? 5 : 4);
        released = 0; hook_at[0] = hook_at[1] = NONE; exited = ai_told = 0; seated_at = NONE; can_sit = play % 7 != 0; film = 0;
        wall = play % 5 ? 1e9f : 1.5f;
        stand(-100, 60 - play % 120, 20);
        for (step = 0; step < 200 && seated_at == NONE; step++)
        {
            int roll = rand() % 100, hand = rand() & 1;

            things[VEHICLE].object.translational_velocity.i = ((rand() % 100) / 5.0f) * SPEED;
            hand_at(hand, (real)(rand() % 240 - 140), (real)(rand() % 160 - 80), (real)(rand() % 200 + 60), rand() & 1);
            if (roll < 4) hook_at[hand] = rand() & 1 ? VEHICLE : PILOT;
            if (roll == 5) film = !film;
            if (roll == 6) things[PLAYER].unit.control_flags ^= FLAG(_unit_control_jump_bit);
            if (roll > 80) vr_board_struck(PLAYER, rand() & 1 ? VEHICLE : PILOT, (rand() % 30) / 10.0f);
            if (roll == 7) now_time -= 30;
            if (roll == 8) there[VEHICLE] = 0;
            turn_vehicle(step * 0.01f, 0.2f, (rand() % 100) / 300.0f);
            tick(); frame(); frame();
            CHECK(isfinite(eyes.x + eyes.y + eyes.z + turned) && isfinite(things[PLAYER].object.position.x +
                things[PLAYER].object.translational_velocity.k), "play %d", play);
            CHECK(magnitude3d(&things[PLAYER].object.translational_velocity) < 100 * SPEED, "play %d: %g m/s", play,
                magnitude3d(&things[PLAYER].object.translational_velocity) / SPEED);
            CHECK(!vr_board_riding() || (there[VEHICLE] && things[PLAYER].object.parent_object_index == NONE), "play %d", play);
        }
        film = 0;
    }
}

int main(int count, char **arguments)
{
    static struct { char const *name; void (*play)(void); } const cases[] = {
        { "hand", on_by_hand }, { "where", where }, { "hook", by_hook }, { "canopy", canopy }, { "beaten", beaten },
        { "killed", killed }, { "tough", tough }, { "grabbed", grabbed }, { "steady", steady }, { "leap", leap },
        { "opened", opened }, { "ends", ends }, { "apart", apart }, { "leaves", leaves }, { "swept", swept }, { "view", view },
        { "steers", steers }, { "jabbed", jabbed }, { "shot", shot }, { "outward", outward }, { "arms", arms }, { "legs", legs },
        { "asks", asks }, { "guest", guest }, { "others", others }, { "fuzz", fuzz },
    };
    size_t index;

    for (index = 0; index < sizeof(cases) / sizeof(*cases); index++)
    {
        if (count > 1 && !strcmp(arguments[1], cases[index].name))
        {
            cases[index].play();
            return 0;
        }
    }
    return 2;
}
