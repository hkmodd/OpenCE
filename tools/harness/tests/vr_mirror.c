/* the weapon in the left hand (vr_arms_mirror, port/linux/game/vr_view.c): a right hand's animation, mirrored, keeps the
weapon in the hand that holds it */
#include "harness.h"
#include <math.h>

#define MAXIMUM_NODES_PER_ANIMATION 64
#define FIRST_PERSON_WEAPON_OTHER_HAND 4
#define VR_UNITS_PER_METRE 0.32808399f
typedef union { real n[3]; struct { real x, y, z; }; } test_point3d;
typedef union { real n[3]; struct { real i, j, k; }; } test_vector3d;
#define real_point3d test_point3d
#define real_vector3d test_vector3d
typedef struct { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
struct render_camera { real_point3d position; real_vector3d forward, up; };
struct vr_weapon_fit { float muzzle[3]; };
typedef struct { int node; } real_orientation;
struct animation_graph { int unused; };
static struct animation_graph graph_of;
#define first_person_weapon_get_animation_graph(weapon) (&graph_of)
/* the weapon's animations' own rest, and how many nodes they have */
static real_matrix4x3 tagged[MAXIMUM_NODES_PER_ANIMATION];
static short tagged_count;
static short first_person_weapon_rest_orientations(short weapon, real_orientation *orientations)
{ (void)weapon; (void)orientations; return tagged_count; }
static void vr_arms_graph_parents(struct animation_graph *of, short count, short *parents)
{ (void)of; while (count--) parents[count] = NONE; }
static void vr_arms_from_orientations(real_orientation const *orientations, short const *parents, short count, real_matrix4x3 *matrices)
{ (void)orientations; (void)parents; memcpy(matrices, tagged, sizeof(*matrices) * count); }
static float const vr_weapon_grip[3] = { 0.057f, -0.1f, -0.2f };
static struct vr_weapon_fit fit = { { 0.06f, -0.05f, -0.4f } };
static boolean idle;

#define dot_product3d(a, b) ((a)->n[0] * (b)->n[0] + (a)->n[1] * (b)->n[1] + (a)->n[2] * (b)->n[2])
static void cross_product3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *out)
{
    out->i = a->j * b->k - a->k * b->j;
    out->j = a->k * b->i - a->i * b->k;
    out->k = a->i * b->j - a->j * b->i;
}
static real normalize3d(real_vector3d *v)
{
    real length = (real)sqrt(dot_product3d(v, v));
    int k;

    for (k = 0; k < 3; k++)
        v->n[k] /= length;
    return length;
}
static void vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *out)
{
    int k;

    for (k = 0; k < 3; k++)
        out->n[k] = b->n[k] - a->n[k];
}
static void point_from_line3d(real_point3d const *p, real_vector3d const *v, real t, real_point3d *out)
{
    int k;

    for (k = 0; k < 3; k++)
        out->n[k] = p->n[k] + v->n[k] * t;
}
static void matrix4x3_from_point_and_vectors(real_matrix4x3 *m, real_point3d const *p, real_vector3d const *forward,
    real_vector3d const *up)
{
    m->scale = 1.0f;
    m->forward = *forward;
    m->up = *up;
    cross_product3d(up, forward, &m->left);
    m->position = *p;
}
static struct vr_weapon_fit const *vr_weapon_fit(long weapon_index) { (void)weapon_index; return &fit; }
static boolean first_person_weapon_idle(short weapon) { (void)weapon; return idle; }
/* a hand, its weapon, that one's magazine, and the other hand that carries it */
enum { HAND, GUN, MAGAZINE, OFF, NODES };
static short first_person_weapon_arm_nodes(short weapon, boolean *arms, short count)
{
    short index;

    (void)weapon;
    for (index = 0; index < count; index++)
        arms[index] = index == HAND || index == OFF;
    return 2;
}

#include "under_test.inc"

static void turned(real_matrix4x3 *m, float yaw, float pitch, float roll, float x, float y, float z)
{
    float cy = (float)cos(yaw), sy = (float)sin(yaw), cp = (float)cos(pitch), sp = (float)sin(pitch);
    float cr = (float)cos(roll), sr = (float)sin(roll);

    m->scale = 1.0f;
    m->forward.i = cy * cp; m->forward.j = sy * cp; m->forward.k = sp;
    m->up.i = -cy * sp * cr + sy * sr; m->up.j = -sy * sp * cr - cy * sr; m->up.k = cp * cr;
    cross_product3d(&m->up, &m->forward, &m->left);
    m->position.x = x; m->position.y = y; m->position.z = z;
}

static float apart(real_matrix4x3 const *a, real_matrix4x3 const *b)
{
    real_vector3d v;

    vector_from_points3d(&a->position, &b->position, &v);
    return (float)sqrt(dot_product3d(&v, &v));
}

static float unlike(real_matrix4x3 const *a, real_matrix4x3 const *b)
{
    float most = apart(a, b), next;
    int k;

    for (k = 0; k < 3; k++)
    {
        next = (float)fabs(a->forward.n[k] - b->forward.n[k]); most = next > most ? next : most;
        next = (float)fabs(a->left.n[k] - b->left.n[k]); most = next > most ? next : most;
        next = (float)fabs(a->up.n[k] - b->up.n[k]); most = next > most ? next : most;
    }
    return most;
}

int main(int argc, char **argv)
{
    real_matrix4x3 world, moved, rest[NODES], now[NODES], at_rest[NODES], held, was, across;
    struct render_camera camera;
    short index, step;

    (void)argc;
    (void)argv;
    turned(&world, 0.7f, -0.4f, 0.2f, 10.0f, -20.0f, 3.0f);
    camera.position = world.position;
    camera.forward = world.forward;
    camera.up = world.up;
    turned(&rest[HAND], 0.2f, 0.1f, 0.3f, 0.06f, -0.03f, -0.05f);
    turned(&rest[GUN], 0.0f, 0.0f, 0.0f, 0.07f, -0.02f, -0.02f);
    turned(&rest[MAGAZINE], 0.0f, 0.2f, 0.0f, 0.07f, -0.02f, -0.05f);
    turned(&rest[OFF], 0.5f, 0.4f, -0.3f, 0.07f, 0.00f, -0.09f);

    /* no rest known: the weapon as it was */
    vr_rest_reset();
    for (index = 0; index < NODES; index++)
        vr_arms_attach(&world, &rest[index], &now[index]);
    vr_rest_learn(FIRST_PERSON_WEAPON_OTHER_HAND, &camera, 7, now, NODES);
    was = now[GUN];
    CHECK(vr_arms_mirror(now, NODES, FIRST_PERSON_WEAPON_OTHER_HAND, &camera, 7), "mirrored");
    CHECK(unlike(&was, &now[GUN]) < 1e-5f, "the weapon stays while its rest is not known");

    /* at rest it stays, the hands are the other's */
    idle = TRUE;
    for (index = 0; index < NODES; index++)
        vr_arms_attach(&world, &rest[index], &now[index]);
    was = now[GUN];
    held = now[HAND];
    vr_rest_learn(FIRST_PERSON_WEAPON_OTHER_HAND, &camera, 7, now, NODES);
    vr_arms_mirror(now, NODES, FIRST_PERSON_WEAPON_OTHER_HAND, &camera, 7);
    CHECK(unlike(&was, &now[GUN]) < 1e-5f, "the weapon at rest stays (%f)", (double)unlike(&was, &now[GUN]));
    CHECK(unlike(&held, &now[HAND]) > 0.05f, "the hand does not");
    memcpy(at_rest, now, sizeof(at_rest));

    /* an animation carries hand and weapon off together, and the player turns: they stay together */
    idle = FALSE;
    for (step = 1; step < 20; step++)
    {
        float t = 0.05f * step;
        real_matrix4x3 before, after;

        turned(&world, 0.7f + t, -0.4f - t * 0.3f, 0.2f, 10.0f + t, -20.0f, 3.0f);
        camera.position = world.position;
        camera.forward = world.forward;
        camera.up = world.up;
        turned(&moved, 0.9f * t, 0.6f * t, -1.1f * t, 0.05f * t, -0.08f * t, 0.06f * t);
        for (index = 0; index < NODES; index++)
        {
            vr_arms_attach(&moved, &rest[index], &across);
            /* (the other hand takes the magazine out besides) */
            if (index == MAGAZINE || index == OFF)
                across.position.y += 0.1f * t;
            vr_arms_attach(&world, &across, &now[index]);
        }
        was = now[GUN];
        vr_rest_learn(FIRST_PERSON_WEAPON_OTHER_HAND, &camera, 7, now, NODES);
        vr_arms_mirror(now, NODES, FIRST_PERSON_WEAPON_OTHER_HAND, &camera, 7);
        CHECK(unlike(&was, &now[GUN]) > 0.02f, "its movement is mirrored");
        vr_arms_detach(&now[HAND], &now[GUN], &after);
        vr_arms_detach(&at_rest[HAND], &at_rest[GUN], &before);
        CHECK(unlike(&before, &after) < 1e-4f, "the weapon in the hand as at rest (%f)", (double)unlike(&before, &after));
        vr_arms_detach(&now[OFF], &now[MAGAZINE], &after);
        vr_arms_detach(&at_rest[OFF], &at_rest[MAGAZINE], &before);
        CHECK(unlike(&before, &after) < 1e-4f, "the magazine in the other (%f)", (double)unlike(&before, &after));
        cross_product3d(&now[GUN].up, &now[GUN].forward, &across.left);
        CHECK(dot_product3d(&across.left, &now[GUN].left) > 0.999f, "the weapon is not turned inside out");
    }
    /* another weapon's rest is not this one's */
    for (index = 0; index < NODES; index++)
        vr_arms_attach(&world, &rest[index], &now[index]);
    now[GUN].position.x += 0.1f;
    was = now[GUN];
    vr_arms_mirror(now, NODES, FIRST_PERSON_WEAPON_OTHER_HAND, &camera, 8);
    CHECK(unlike(&was, &now[GUN]) < 1e-5f, "another weapon's rest");
    /* one drawn for the first time, never idle: its animations' own rest, so that it is in the hand from its first frame as it
    is from then on */
    memcpy(tagged, rest, sizeof(rest));
    tagged_count = NODES;
    turned(&moved, 0.5f, -0.4f, 0.8f, 0.03f, -0.06f, 0.05f);
    for (step = 0; step < 2; step++)
    {
        real_matrix4x3 first, later;

        for (index = 0; index < NODES; index++)
        {
            vr_arms_attach(&moved, &rest[index], &across);
            vr_arms_attach(&world, step ? &rest[index] : &across, &now[index]);
        }
        idle = step == 1;
        vr_rest_learn(FIRST_PERSON_WEAPON_OTHER_HAND, &camera, 9, now, NODES);
        CHECK(vr_rest_nodes(FIRST_PERSON_WEAPON_OTHER_HAND, 9, NODES), "its rest");
        vr_arms_mirror(now, NODES, FIRST_PERSON_WEAPON_OTHER_HAND, &camera, 9);
        if (!step)
            vr_arms_detach(&now[HAND], &now[GUN], &held);
        else
        {
            first = held;
            vr_arms_detach(&now[HAND], &now[GUN], &later);
            CHECK(unlike(&first, &later) < 1e-4f, "drawn the first time it is not in the hand as later (%f)",
                (double)unlike(&first, &later));
        }
    }
    /* turned in the hand though it is idle (vr_twirl.c, after its rest is learnt): mirrored with the hand, at once */
    for (index = 0; index < NODES; index++)
        vr_arms_attach(&world, &rest[index], &now[index]);
    vr_rest_learn(FIRST_PERSON_WEAPON_OTHER_HAND, &camera, 9, now, NODES);
    turned(&moved, 0.9f, 1.4f, 0.3f, 0.0f, 0.0f, 0.0f);
    vr_arms_attach(&now[HAND], &moved, &now[GUN]);
    was = now[GUN];
    held = now[HAND];
    vr_arms_mirror(now, NODES, FIRST_PERSON_WEAPON_OTHER_HAND, &camera, 9);
    CHECK(unlike(&was, &now[GUN]) > 0.05f, "a twirl in the left hand is the right hand's");
    CHECK(apart(&held, &was) > 0.0f || apart(&now[HAND], &now[GUN]) < 0.05f, "and out of it");
    /* that rest in the world, for where it lies in the palm (vr_weapon_learn) */
    CHECK(vr_rest_pose(FIRST_PERSON_WEAPON_OTHER_HAND, &camera, now, NODES), "posed at rest");
    vr_arms_attach(&world, &rest[GUN], &was);
    CHECK(unlike(&was, &now[GUN]) < 1e-5f, "at rest elsewhere");
    tagged_count = 2;
    CHECK(!vr_rest_pose(FIRST_PERSON_WEAPON_OTHER_HAND, &camera, now, NODES), "animations of other nodes");
    return 0;
}
