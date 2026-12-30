#include <math.h>
#include <string.h>
#include "harness.h"
/* The player's own body in a headset (port/linux/game/first_person_legs.c's
first_person_legs_node_matrices): in a vehicle's seat its hips and legs are
where the game seats them at any heading of the vehicle; on foot it is
turned and moved under the head. */
#define _USE_MATH_DEFINES
#define TAG_STRING_LENGTH 31
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&(block)->nodes[index])
#define NUMBEROF(a) (sizeof(a) / sizeof((a)[0]))
#define PIN(v, a, b) ((v) < (a) ? (a) : (v) > (b) ? (b) : (v))
enum { FIRST_PERSON_LEGS_MAXIMUM_NODES = 64, FIRST_PERSON_LEGS_MAXIMUM_RIM = 64, NODES = 10 };
typedef struct { real scale; union { real n[3][3]; struct { real_vector3d forward, left, up; }; }; real_point3d position; } real_matrix4x3;
typedef struct { real_vector3d n; real d; } real_plane3d;
struct model_node { char name[32]; short parent_node_index; };
struct nodes_block { long count; struct model_node nodes[NODES]; };
struct model { struct nodes_block nodes; };
struct object_datum { long definition_index; struct { long parent_object_index; struct { long size; } node_matrices; real_vector3d forward; } object; };
struct object_definition { struct { struct { long index; } model; } object; };
struct object_mesh { short node_count; real_matrix4x3 inverse[NODES]; };
static real_vector3d const zero_vector = {0.0f, 0.0f, 0.0f};
static real_vector3d const *global_zero_vector3d = &zero_vector;
static struct { struct { real_vector3d forward; } camera; struct { real_plane3d world_planes[6]; } frustum; } global_window_parameters;
static struct model model_of = {{NODES, {{"frame bip01", -1}, {"bip01 pelvis", 0}, {"bip01 l thigh", 1}, {"bip01 r thigh", 1},
    {"bip01 l foot", 2}, {"bip01 r foot", 3}, {"bip01 spine1", 1}, {"bip01 l clavicle", 6}, {"bip01 r clavicle", 6}, {"bip01 neck", 6}}}};
static struct object_datum body_of;
static struct object_definition definition_of;
static struct object_mesh mesh_of = {NODES};
static real_matrix4x3 first_person_legs_matrices[FIRST_PERSON_LEGS_MAXIMUM_NODES];
static real_point3d first_person_legs_rim[FIRST_PERSON_LEGS_MAXIMUM_RIM];
static short first_person_legs_rim_count;
static struct object_datum *object_try_and_get(long index) { (void)index; return &body_of; }
static struct object_definition *object_definition_get(long index) { (void)index; return &definition_of; }
static struct model *model_definition_get(long index) { (void)index; return &model_of; }
static struct object_mesh const *object_mesh_get(long index) { (void)index; return &mesh_of; }
static boolean first_person_legs_waist(struct object_mesh const *mesh, struct model const *model, short pelvis, real_point3d *middle)
{ (void)mesh; (void)model; (void)pelvis; middle->x = middle->y = 0.0f; middle->z = 0.1f; return TRUE; }
static void matrix4x3_multiply(real_matrix4x3 const *a, real_matrix4x3 const *b, real_matrix4x3 *out) { (void)b; *out = *a; }
static void matrix4x3_transform_point(real_matrix4x3 const *m, real_point3d const *p, real_point3d *out)
{ out->x = m->position.x + p->x; out->y = m->position.y + p->y; out->z = m->position.z + p->z; }
static real dot_product3d(real_vector3d const *a, real_vector3d const *b) { return a->i * b->i + a->j * b->j + a->k * b->k; }
static real plane3d_distance_to_point(real_plane3d const *plane, real_point3d const *p)
{ return plane->n.i * p->x + plane->n.j * p->y + plane->n.k * p->z - plane->d; }
static real normalize3d(real_vector3d *v)
{ real length = (real)sqrt(dot_product3d(v, v)); if (length > 0.0f) { v->i /= length; v->j /= length; v->k /= length; } return length; }
/* the head 10 cm ahead of the body's neck and 5 cm over it, looking the
vehicle's way */
static float head_over[3], head_way[3];
static int vr_render_legs(float under[3], float body[3])
{ memcpy(under, head_over, sizeof(head_over)); memcpy(body, head_way, sizeof(head_way)); return 1; }
/* the body as its headset's player stands (network_vr_body.c), or none */
static real_matrix4x3 stood[NODES];
static int stands;
static real_point3d stood_neck;
static real_matrix4x3 const *network_vr_body_own_legs(long index, real_point3d const *neck)
{ (void)index; stood_neck = *neck; return stands ? stood : NULL; }
static real_point3d *set_real_point3d(real_point3d *p, real x, real y, real z) { p->x = x; p->y = y; p->z = z; return p; }
/* how far a tank's shut hatch lowers the seat */
static float seat_low;
static float vr_render_seat_low(void) { return seat_low; }
static real_matrix4x3 pose[NODES];
static real_matrix4x3 *object_get_node_matrices(long index) { (void)index; return pose; }
static int legs_wanted = 1;
static boolean first_person_legs_wanted(long index) { (void)index; return legs_wanted; }
#include "under_test.inc"

/* the body sitting (or standing) in a vehicle that faces `yaw`: its nodes in
the world, square to it */
static void place(real yaw)
{
    static float const at[NODES][3] = {{0, 0, 0}, {0, 0, 1}, {0, .1f, 1}, {0, -.1f, 1}, {.5f, .2f, .5f}, {.5f, -.2f, .5f},
        {0, 0, 1.2f}, {0, .15f, 1.5f}, {0, -.15f, 1.5f}, {0, 0, 1.6f}};
    real c = (real)cos(yaw), s = (real)sin(yaw);
    int index;

    for (index = 0; index < NODES; index++)
    {
        memset(&pose[index], 0, sizeof(pose[index]));
        pose[index].scale = 1.0f;
        pose[index].n[0][0] = pose[index].n[1][1] = c;
        pose[index].n[0][1] = s;
        pose[index].n[1][0] = -s;
        pose[index].n[2][2] = 1.0f;
        pose[index].position.x = 7.0f + at[index][0] * c - at[index][1] * s;
        pose[index].position.y = 3.0f + at[index][0] * s + at[index][1] * c;
        pose[index].position.z = at[index][2];
    }
    head_way[0] = c; head_way[1] = s; head_way[2] = 0.0f;
    head_over[0] = pose[9].position.x + 0.1f * c;
    head_over[1] = pose[9].position.y + 0.1f * s;
    head_over[2] = pose[9].position.z + 0.05f;
    body_of.object.node_matrices.size = sizeof(pose);
}

static real apart(real_point3d const *a, real_point3d const *b)
{ return (real)sqrt((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y) + (a->z - b->z) * (a->z - b->z)); }

int main(int count, char **arguments)
{
    int seated = count > 1 && !strcmp(arguments[1], "seated"), step, index;

    /* on foot, the body as its player stands: drawn so, neither turned nor
    sized again, its arms and head folded */
    if (count > 1 && !strcmp(arguments[1], "stood"))
    {
        real_matrix4x3 const *drawn;

        stands = 1;
        place(1.0f);
        memcpy(stood, pose, sizeof(stood));
        for (index = 0; index < NODES; index++)
            stood[index].position.x += 0.3f;
        body_of.object.parent_object_index = NONE;
        body_of.object.forward.i = 1.0f;
        drawn = first_person_legs_node_matrices(1, pose);
        CHECK(drawn != NULL, "drawn");
        CHECK(apart(&stood_neck, (real_point3d *)head_over) < 1e-6f, "its neck asked under the head");
        for (index = 1; index <= 8; index++)
            CHECK(apart(&drawn[index].position, &stood[index].position) < 1e-6f && drawn[index].scale == 1.0f,
                "node %d is %f from where the player has it", index, apart(&drawn[index].position, &stood[index].position));
        CHECK(drawn[9].scale < 0.01f, "the neck folded");
        /* what hangs on it finds the chest before the body is drawn, and as it is this frame */
        {
            real_matrix4x3 chest;

            first_person_legs_new_frame();
            stood[6].position.x += 1.0f;
            CHECK(first_person_legs_chest(1, &chest) && apart(&chest.position, &stood[6].position) < 1e-6f, "the chest");
            first_person_legs_new_frame();
            legs_wanted = 0;
            CHECK(!first_person_legs_chest(1, &chest), "no body drawn: nothing to hang on");
        }
        return 0;
    }

    for (step = 0; step < 24; step++)
    {
        real yaw = (real)step * 0.5235988f;
        real_matrix4x3 const *drawn;

        /* (once round as it sits, once lowered; on foot nothing lowers it) */
        seat_low = step < 12 ? 0.0f : 0.09f;
        place(yaw);
        /* (an object in a seat has its forward in the seat's frame) */
        body_of.object.parent_object_index = seated ? 5 : NONE;
        body_of.object.forward.i = seated ? 1.0f : (real)cos(yaw);
        body_of.object.forward.j = seated ? 0.0f : (real)sin(yaw);
        first_person_legs_new_frame();
        drawn = first_person_legs_node_matrices(1, pose);
        CHECK(drawn != NULL, "drawn at %d", step * 30);
        CHECK((first_person_legs_chest_node == NONE) == seated, "a chest on foot alone");
        for (index = 1; index <= 5; index++)
        {
            if (seated)
            {
                pose[index].position.z -= seat_low;
                CHECK(apart(&drawn[index].position, &pose[index].position) < 1e-4f && drawn[index].scale == 1.0f &&
                    fabsf(drawn[index].n[0][0] - pose[index].n[0][0]) < 1e-4f && fabsf(drawn[index].n[0][1] - pose[index].n[0][1]) < 1e-4f,
                    "seated facing %d, node %d is %f away", step * 30, index, apart(&drawn[index].position, &pose[index].position));
            }
        }
        if (seated)
            for (index = 6; index < NODES; index++)
                CHECK(drawn[index].scale < 0.01f && fabsf(drawn[index].position.z - (1.1f - seat_low)) < 1e-3f,
                    "no chest over the waist: node %d at %f, %f big", index, drawn[index].position.z, drawn[index].scale);
        else
        {
            CHECK(drawn[6].scale > 0.7f, "on foot the chest is kept (%f)", drawn[6].scale);
            CHECK(fabsf(drawn[9].position.x - head_over[0]) < 1e-3f && fabsf(drawn[9].position.y - head_over[1]) < 1e-3f &&
                fabsf(drawn[9].position.z - head_over[2]) < 1e-3f, "on foot the neck is under the head at %d", step * 30);
        }
    }
    return 0;
}
