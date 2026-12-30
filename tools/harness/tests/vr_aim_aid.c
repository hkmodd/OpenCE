/* the game's aim aid and a shot of a weapon in a headset's hand: player_aim_projectile_preview, whole
(source/game/aim_assist.c), a foe 4 degrees over the barrel's line */
#include "harness.h"
#include <math.h>
#include <string.h>

enum { MAXIMUM_COLLISION_USER_STACK_DEPTH = 32, _collision_user_aim_assist = 1, _collision_test_for_projectiles_flags = 1 };
static short global_current_collision_user_depth = 1;
static short global_current_collision_users[32];
struct aim_assist_parameters { real autoaim_angle, autoaim_distance, magnetism_angle, magnetism_distance, deviation_angle, unused; };
struct aim_assist_target { long object_index; real_point3d position; real autoaim_level; };
struct player_datum { long unit_index; short team_index; };
struct unit_datum { struct { real_point3d position; } object; };
struct collision_result { real_point3d point; };
static struct player_datum player = { 7, 0 };
static struct unit_datum unit;
static int in_hand, aided;

static struct player_datum *player_get(long index) { (void)index; return &player; }
static struct unit_datum *unit_get(long index) { (void)index; return &unit; }
static long unit_get_aiming_unit_index(long index) { return index; }
static short unit_get_zoom_level(long index) { (void)index; return -1; }
static boolean unit_get_aim_assist_parameters(long index, short zoom, struct aim_assist_parameters *out)
{ (void)index; (void)zoom; memset(out, 0, sizeof(*out)); out->autoaim_angle = out->deviation_angle = 0.1f; return TRUE; }
static void director_camera_deterministic(long index, real_point3d *at, real_vector3d *way)
{ (void)index; at->x = 0.0f; at->y = 0.0f; at->z = 0.4f; way->i = 1.0f; way->j = way->k = 0.0f; }
static int vr_render_shot_from_hand(long index) { return in_hand && index == 7; }
static int vr_render_shot_from_gun(long index) { (void)index; return 0; }
static int vr_render_shot_unaided(long index) { return !aided && vr_render_shot_from_hand(index); }
static real dot(real_vector3d const *a, real_vector3d const *b) { return a->i * b->i + a->j * b->j + a->k * b->k; }
static void vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *out)
{ out->i = b->x - a->x; out->j = b->y - a->y; out->k = b->z - a->z; }
static real magnitude3d(real_vector3d const *v) { return (real)sqrt(dot(v, v)); }
static real normalize3d(real_vector3d *v) { real l = magnitude3d(v); if (l > 0.0f) { v->i /= l; v->j /= l; v->k /= l; } return l; }
static void scale_vector3d(real_vector3d const *v, real s, real_vector3d *out) { out->i = v->i * s; out->j = v->j * s; out->k = v->k * s; }
static void set_real_point3d(real_point3d *p, real x, real y, real z) { p->x = x; p->y = y; p->z = z; }
static real sine(real a) { return (real)sin(a); }
static real cosine(real a) { return (real)cos(a); }
static boolean collision_test_vector(unsigned long flags, real_point3d const *at, real_vector3d const *step, long ignore, struct collision_result *out)
{ (void)flags; (void)ignore; out->point.x = at->x + step->i; out->point.y = at->y + step->j; out->point.z = at->z + step->k; return FALSE; }
static boolean aim_assist(struct aim_assist_parameters const *parameters, real_point3d const *at, real_vector3d const *way, long ignore,
    short team, struct aim_assist_target *out)
{ (void)parameters; (void)way; (void)ignore; (void)team; out->object_index = 42; out->autoaim_level = 1.0f;
  out->position.x = at->x + 5.0f; out->position.y = at->y; out->position.z = at->z + 0.35f; return TRUE; }
static void fast_normals_interpolate(real_vector3d const *a, real_vector3d const *b, real t, real_vector3d *out)
{ out->i = a->i + (b->i - a->i) * t; out->j = a->j + (b->j - a->j) * t; out->k = a->k + (b->k - a->k) * t; normalize3d(out); }
static void pin_normal_to_cone3d(real_vector3d const *wanted, real_vector3d const *middle, real s, real c, real_vector3d *out)
{ (void)s; (void)c; (void)middle; *out = *wanted; }
#undef match_assert
#undef match_assert_valid_real_normal3d
#define match_assert(file, line, condition) ((void)(condition))
#define match_assert_valid_real_normal3d(file, line, normal) ((void)(normal))

#include "under_test.inc"

static real risen(int hand, int aid, long *target)
{
    real_point3d from;
    real_vector3d way;

    from.x = 0.3f; from.y = -0.1f; from.z = 0.2f;
    way.i = 1.0f; way.j = way.k = 0.0f;
    in_hand = hand;
    aided = aid;
    *target = player_aim_projectile_preview(0, &from, &way);
    return way.k;
}

int main(void)
{
    long target;

    CHECK(risen(1, 0, &target) == 0.0f, "a hand's shot goes where the barrel points, to the bit");
    CHECK(target == 42, "what seeks has its target all the same");
    CHECK(risen(1, 1, &target) > 0.05f && target == 42, "with the aid it is turned to the foe");
    CHECK(risen(0, 0, &target) > 0.05f && target == 42, "a shot that is no hand's, as ever");
    CHECK(global_current_collision_user_depth == 1, "the users' stack as it was");
    return 0;
}
