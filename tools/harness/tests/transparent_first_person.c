/* What a player holds and the water in the actual transparent queue: the
order they are drawn in, and the depth range each is drawn with. */
#include "harness.h"
#include <stddef.h>
#include <stdlib.h>

typedef unsigned short word;
typedef struct { short x, y; } point2d;
typedef struct { real x, y; } real_point2d;
typedef struct { real i, j; } real_vector2d;
typedef struct { real red, green, blue; } real_rgb_color;
typedef struct { real alpha; real_rgb_color rgb; } real_argb_color;
typedef struct { real_vector3d n; real d; } real_plane3d;
#define TAG_STRING_LENGTH 31
#define __cdecl
#include "types.inc"
#define SHADER_GET_TRANSPARENT_GENERIC(s) (&((struct shader_transparent_generic_definition *)(s))->generic)
#define SHADER_GET_TRANSPARENT_CHICAGO(s) SHADER_GET_TRANSPARENT_GENERIC(s)
#define _shader_transparent_draw_before_water_bit _shader_transparent_flag_draw_before_water_bit

enum { _rasterizer_profile_water, _rasterizer_profile_queued_transparents };
enum { _rasterizer_target_render_primary };

static struct transparent_geometry_group storage[8];
static struct transparent_geometry_group *transparent_geometry_groups = storage;
static short order[8];
static short *transparent_geometry_group_sorted_indices = order;
static short transparent_geometry_group_count, transparent_geometry_group_index;
static struct { short window_index, rasterizer_target; } global_window_parameters;
static struct { boolean transparent_pixel_counter_active; } rasterizer_debug_options;
static struct { real first_person_weapon_near_clip_distance, first_person_weapon_far_clip_distance; }
    rasterizer_globals = { 0.01f, 1.0f };
static struct shader_transparent_generic_definition water, decal, plain;

/* what was drawn: which group, in which pass, with the weapon's depth or not */
static struct { int group, held; boolean in_water; } drawn[16];
static int drawn_count, held, lens;
static boolean in_water;

static void rasterizer_profile_begin(short profile) { in_water = profile == _rasterizer_profile_water; }
static void rasterizer_profile_end(short profile) { (void)profile; }
static void rasterizer_transparent_geometry_groups_begin(void) {}
static void rasterizer_transparent_geometry_groups_end(void) {}
static void rasterizer_transparent_geometry_order_models(short *indices, short count) { (void)indices; (void)count; }
static void rasterizer_set_stencil_mode(short mode) { (void)mode; }
static void rasterizer_set_frustum_z(real z_near, real z_far) { (void)z_near; held = z_far > 0.0f; }
static void viewmodel_projection_begin(void) { ++lens; }
static void viewmodel_projection_end(void) { --lens; }
static void rasterizer_transparent_geometry_group_draw(struct transparent_geometry_group *group, boolean dirty)
{
    (void)dirty;
    drawn[drawn_count].group = (int)(group - storage);
    drawn[drawn_count].held = held;
    drawn[drawn_count++].in_water = in_water;
}

#define SORTED_WITH_THE_WATER(group) (shader_is_water_decal((group)->shader))
#include "under_test.inc"

static void group_add(struct shader_transparent_generic_definition *shader, boolean first_person, real z_sort)
{
    struct transparent_geometry_group *group = &storage[transparent_geometry_group_count++];

    group->shader = (struct shader *)shader;
    group->z_sort = z_sort;
    group->source_object_index = transparent_geometry_group_count;
    if (first_person)
        group->geometry_flags |= FLAG(_rasterizer_geometry_first_person_bit);
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    int index;

    water.shader.type = _shader_type_transparent_water;
    decal.shader.type = plain.shader.type = _shader_type_transparent_generic;
    decal.generic.flags = FLAG(_shader_transparent_flag_draw_before_water_bit);
    CASE("sword")
    {
        /* the hand's sword, an Elite's, the water, some smoke */
        group_add(&decal, TRUE, 1.0f);
        group_add(&decal, FALSE, 9.0f);
        group_add(&water, FALSE, 20.0f);
        group_add(&plain, FALSE, 5.0f);
    }
    CASE("no-water")
    {
        group_add(&decal, TRUE, 1.0f);
        group_add(&decal, FALSE, 9.0f);
        group_add(&plain, FALSE, 5.0f);
    }
    CASE("weapon")
    {
        /* any other weapon, as ever */
        group_add(&plain, TRUE, 1.0f);
        group_add(&decal, FALSE, 9.0f);
        group_add(&water, FALSE, 20.0f);
        group_add(&plain, FALSE, 5.0f);
    }
    rasterizer_transparent_geometry_draw(TRUE);
    rasterizer_transparent_geometry_draw(FALSE);
    CHECK(drawn_count == transparent_geometry_group_count, "all drawn once: %d of %d", drawn_count,
        transparent_geometry_group_count);
    for (index = 0; index < drawn_count; index++)
    {
        struct transparent_geometry_group const *group = &storage[drawn[index].group];
        boolean mine = TEST_FLAG(group->geometry_flags, _rasterizer_geometry_first_person_bit) != 0;

        CHECK(drawn[index].held == mine, "group %d drawn with %s depth", drawn[index].group,
            mine ? "the world's" : "the weapon's");
        CHECK(drawn[index].in_water == (!mine && group->shader != (struct shader *)&plain),
            "group %d in the %s pass", drawn[index].group, drawn[index].in_water ? "water's" : "later");
        CHECK(!mine || index == drawn_count - 1, "what is held is drawn last, not at %d", index);
    }
    CHECK(!held && !lens, "the weapon's depth and lens given back");
    return 0;
}
