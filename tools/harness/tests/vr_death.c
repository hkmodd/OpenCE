/* the eyes of a headset's player while dead (port/linux/game/vr_death.c, whole) in a level of one wall and one ceiling */
#include "harness.h"
#include <math.h>
#include <string.h>

#define csmemset memset
#ifndef FLAG
#define FLAG(bit) (1UL << (bit))
#endif
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
typedef struct { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
static void scale_vector3d(real_vector3d const *v, real by, real_vector3d *out) { out->i = v->i * by; out->j = v->j * by; out->k = v->k * by; }
static void point_from_line3d(real_point3d const *from, real_vector3d const *along, real by, real_point3d *out)
{ out->x = from->x + along->i * by; out->y = from->y + along->j * by; out->z = from->z + along->k * by; }
#define METRE 0.328084f
enum { _collision_test_structure_bit = 1, _collision_test_front_facing_surfaces_bit = 2 };
struct collision_result { real t; };
struct object_datum { struct { real_point3d bounding_sphere_center; } object; };

static struct object_datum others[2];
static boolean there[2] = { TRUE, TRUE };
static real_matrix4x3 drawn[2];
static boolean blended;
/* the level is x > wall, z < ceiling */
static real wall = -100.0f, ceiling_at = 100.0f;

static struct object_datum *object_try_and_get(long index) { return index >= 0 && index < 2 && there[index] ? &others[index] : NULL; }
static real_matrix4x3 *render_interpolation_object_node_matrices(long index) { return blended ? &drawn[index] : NULL; }
static boolean collision_test_vector(unsigned long flags, real_point3d const *from, real_vector3d const *ray, long ignored,
    struct collision_result *result)
{
    (void)ignored;
    if (!(flags & FLAG(_collision_test_structure_bit)))
        return FALSE;
    if (from->x + ray->i < wall) { result->t = (wall - from->x) / ray->i; return TRUE; }
    if (from->z + ray->k > ceiling_at) { result->t = (ceiling_at - from->z) / ray->k; return TRUE; }
    return FALSE;
}

#include "under_test.inc"

static boolean at(real_point3d const *p, real x, real y, real z)
{
    return fabsf(p->x - x) < 1e-3f && fabsf(p->y - y) < 1e-3f && fabsf(p->z - z) < 1e-3f;
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    real_point3d const fell = { 4.0f, 5.0f, 6.0f }, far_away = { 40.0f, 50.0f, 60.0f };
    real_point3d eye;
    int frame;

    vr_death_reset();
    CHECK(!vr_death_lives(&fell), "alive from the start: no cut");
    CASE("body") {
        for (frame = 0; frame < 300; frame++) {
            /* the game's camera flies, the body slides, the head looks round */
            eye = far_away;
            eye.x += (real)frame;
            others[0].object.bounding_sphere_center.x = (real)frame;
            CHECK(vr_death_eyes(0, TRUE, frame * 0.05f, METRE, &eye) == (frame == 0), "one cut, as the player falls");
            CHECK(at(&eye, 4.0f - 1.5f * METRE, 5.0f, 6.0f + 0.3f * METRE), "a step behind where they fell, still (%f %f %f)",
                (double)eye.x, (double)eye.y, (double)eye.z);
        }
        CHECK(vr_death_lives(&far_away), "a cut as they live again");
        CHECK(!vr_death_lives(&far_away), "only one");
        eye = fell;
        vr_death_eyes(0, TRUE, 0, METRE, &eye);
        CHECK(at(&eye, 40.0f - 1.5f * METRE, 50.0f, 60.0f + 0.3f * METRE), "the next death where that one is");
    }
    CASE("walls") {
        wall = 4.0f - 0.8f * METRE;
        ceiling_at = 6.0f + 0.3f * METRE;
        vr_death_eyes(0, TRUE, 0, METRE, &eye);
        CHECK(at(&eye, wall + 0.25f * METRE, 5.0f, ceiling_at - 0.25f * METRE), "short of the wall and the ceiling (%f %f)",
            (double)eye.x, (double)eye.z);
        vr_death_lives(&fell);
        wall = 4.0f - 0.1f * METRE;
        ceiling_at = 100.0f;
        vr_death_eyes(0, TRUE, 0, METRE, &eye);
        CHECK(eye.x == 4.0f, "nearer the wall than that already: not moved to it");
    }
    CASE("other") {
        vr_death_eyes(0, TRUE, 0, METRE, &eye);
        others[1].object.bounding_sphere_center = far_away;
        CHECK(vr_death_eyes(1, FALSE, 1.5707963f, METRE, &eye), "a cut to the teammate");
        CHECK(at(&eye, 40.0f, 50.0f - 3.0f * METRE, 60.0f + 0.8f * METRE), "behind them, as the head faces");
        /* the head looks round: the eyes do not go round them */
        others[1].object.bounding_sphere_center.x = 41.0f;
        CHECK(!vr_death_eyes(1, FALSE, 2.0f, METRE, &eye), "no cut");
        CHECK(at(&eye, 41.0f, 50.0f - 3.0f * METRE, 60.0f + 0.8f * METRE), "with them, from the same side");
        blended = TRUE;
        drawn[1].position = far_away;
        vr_death_eyes(1, FALSE, 2.0f, METRE, &eye);
        CHECK(at(&eye, 40.0f, 50.0f - 3.0f * METRE, 60.0f + 0.8f * METRE), "where they are drawn");
        /* gone: back to the body, where the eyes were */
        CHECK(vr_death_eyes(0, TRUE, 1.0f, METRE, &eye), "a cut back");
        CHECK(at(&eye, 4.0f - 1.5f * METRE, 5.0f, 6.0f + 0.3f * METRE), "to the same place");
    }
    CASE("unknown") {
        vr_death_reset();
        eye = far_away;
        vr_death_eyes(0, TRUE, 0, METRE, &eye);
        CHECK(at(&eye, 40, 50, 60), "never alive: the game's camera");
        there[1] = FALSE;
        vr_death_eyes(1, FALSE, 0, METRE, &eye);
        CHECK(at(&eye, 40, 50, 60), "a teammate gone: the game's camera");
    }
    return 0;
}
