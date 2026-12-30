/* A place found for a biped beside what it gets out of (source/units/bipeds.c, biped_fix_position): the object it leaves
may have no collision model, and is then nothing to be inside of. */
#include "harness.h"
#include <limits.h>

enum { BIPED = 3, SEAT = 5, _collision_user_bipeds = 1, MAXIMUM_COLLISION_USER_STACK_DEPTH = 32,
    _biped_passes_through_bipeds_bit = 0, _biped_pill_centered_at_origin_bit, _collision_test_skip_player_bipeds_bit = 9,
    _collision_test_for_bipeds_passthrough_living_flags = 1, _collision_test_for_bipeds_living_flags = 2 };
struct location { short cluster_index; };
struct structure_leaf { short cluster_index; };
struct tag_block { long count; void *address; };
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&((type *)(block)->address)[index])
struct structure_bsp { struct tag_block leaves; };
struct collision_result { long object_index; };
struct collision_model_test_pill_result { real t; };
/* (`mark`: whether it was filled) */
struct collision_model_instance { long mark; };
struct biped_definition { struct { unsigned long flags; real collision_radius; } biped; };
struct biped_datum
{
    long definition_index;
    struct { real_point3d position; real_vector3d forward, up; } object;
    struct { long player_index; } unit;
};
static struct biped_datum the_biped;
static struct biped_definition the_definition;
static struct structure_leaf leaf;
static struct structure_bsp structure = { { 1, &leaf } };
static short global_current_collision_users[MAXIMUM_COLLISION_USER_STACK_DEPTH], global_current_collision_user_depth = 1;
static boolean biped_fix_ignores_players;
static boolean has_model, inside;
static int model_tests, moves;
static real_vector3d const fudge_vectors[10];
static real_vector3d const up_vector = { 0.0f, 0.0f, 1.0f };
real_vector3d const *const global_up3d = &up_vector;

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))
/* (a biped faces x: its left is y, its vectors whole) */
#define cross_product3d(a, b, out) ((out)->i = 0.0f, (out)->j = 1.0f, (out)->k = 0.0f)
#define normalize3d(vector) 1.0f
#define scale_vector3d(in, by, out) ((out)->i = (in)->i * (by), (out)->j = (in)->j * (by), (out)->k = (in)->k * (by))
#define biped_get(index) (&the_biped)
#define biped_definition_get(index) (&the_definition)
#define network_coop_player_collisions() TRUE
#define global_structure_bsp_get() (&structure)
#define scenario_leaf_index_from_point(point) 0
#define object_get_bounding_sphere(index, center, radius) ((void)(index), *(center) = (&the_biped)->object.position, *(radius) = 1.0f)
#define biped_get_physics_pill(index, base, height, width) (*(base) = (&the_biped)->object.position, *(height) = 0.7f, *(width) = 0.2f)
#define collision_fix_pill(flags, from, reach, height, width, ignored, to) ((void)(flags), *(to) = *(from), TRUE)
#define collision_test_pill(flags, at, height, width, ignored, result) FALSE
#define collision_test_line(flags, from, to, ignored, result) FALSE
#define scenario_location_from_point(location, point) ((location)->cluster_index = 0)
#define object_compute_node_matrices_recursive(index) ((void)(index))
#define object_translate(index, place, location) (moves++)
static boolean collision_model_instance_new(struct collision_model_instance *instance, long index)
{
    CHECK(index == SEAT, "not the seat's: %ld", index);
    if (has_model)
        instance->mark = 1234;
    return has_model;
}
static boolean collision_model_test_pill(struct collision_model_instance const *instance, real_point3d const *point,
    real_vector3d const *vector, real radius, struct collision_model_test_pill_result *result)
{
    CHECK(has_model && instance->mark == 1234, "an instance that nothing filled is read");
    model_tests++;
    return inside;
}
#include "under_test.inc"

int main(int argc, char **argv)
{
    const char *case_name = argc > 1 ? argv[1] : "";

    the_biped.object.forward.i = the_biped.object.up.k = 1.0f;
    the_biped.unit.player_index = NONE;
    CASE("no-model")
    {
        CHECK(biped_fix_position(BIPED, SEAT, NULL, NULL, 2.0f, TRUE, FALSE, TRUE) && moves == 1, "no place found");
        CHECK(global_current_collision_user_depth == 1, "the collision's user stays");
        return 0;
    }
    CASE("model")
    {
        has_model = TRUE;
        CHECK(biped_fix_position(BIPED, SEAT, NULL, NULL, 2.0f, TRUE, FALSE, TRUE) && moves == 1 && model_tests == 1,
            "beside it");
        inside = TRUE;
        CHECK(!biped_fix_position(BIPED, SEAT, NULL, NULL, 2.0f, TRUE, FALSE, TRUE) && moves == 1, "a place inside of it");
        return 0;
    }
    return 2;
}
