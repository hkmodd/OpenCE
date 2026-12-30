/* the first-person arms in the headset (port/linux/game/vr_arms.c) and the magazine in the free hand
(vr_magazine.c), all of them, on a made-up model of two arms and an animation graph that holds a gun */
#include "harness.h"
#include <math.h>

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(value, low, high) MIN(MAX(value, low), high)
#define TAG_STRING_LENGTH 31
#define MAXIMUM_NODES_PER_ANIMATION 64
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&((type *)(block)->address)[index])
typedef unsigned short word;
typedef union { real n[3]; struct { real x, y, z; }; } test_point3d;
typedef union { real n[3]; struct { real i, j, k; }; } test_vector3d;
#define real_point3d test_point3d
#define real_vector3d test_vector3d
typedef struct { real n[4]; } real_quaternion;
/* (its axes in a union, as the engine's: an initializer that names them one by one fills the first only) */
typedef struct
{
    real scale;
    union { real n[4][3]; struct { real_vector3d forward, left, up; real_point3d position; }; };
} real_matrix4x3;
static real_matrix4x3 const identity = { 1.0f, { { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } } } };
static real_matrix4x3 const *global_identity4x3 = &identity;
typedef struct { real_quaternion rotation; real_point3d translation; real scale; } real_orientation;
struct tag_block { long count; void *address; };
struct animation_graph { struct tag_block nodes; };
enum { _animation_base };
struct animation { short type, frame_count, node_count; short carried; };
struct model { struct tag_block nodes; };
struct model_node
{
    char name[TAG_STRING_LENGTH + 1];
    short parent_node_index;
    real_point3d default_translation;
    real_quaternion default_rotation;
};

/* (the model's nodes are made unturned) */
static void matrix4x3_from_orientation(real_matrix4x3 *matrix, real_orientation const *orientation)
{
    memset(matrix, 0, sizeof(*matrix));
    matrix->scale = orientation->scale;
    matrix->forward.i = matrix->left.j = matrix->up.k = 1.0f;
    matrix->position = orientation->translation;
}

#define csmemset memset
#define csmemcpy memcpy
static real_vector3d *vector_from_points3d(real_point3d const *from, real_point3d const *to, real_vector3d *vector)
{
    vector->i = to->x - from->x;
    vector->j = to->y - from->y;
    vector->k = to->z - from->z;
    return vector;
}
static real_point3d *point_from_line3d(real_point3d const *point, real_vector3d const *vector, real distance,
    real_point3d *result)
{
    result->x = point->x + distance * vector->i;
    result->y = point->y + distance * vector->j;
    result->z = point->z + distance * vector->k;
    return result;
}

static void animation_get_node_orientations(struct model const *of, struct animation const *animation, short frame,
    real_orientation *orientations);

/* what the weapon learnt, for the log */
void platform_log(char const *format, ...)
{
    (void)format;
}

#include "under_test.inc"

/* ---------- the model: a root, two arms, a gun in the graph's right hand */

#define UPPER 0.10f
#define LOWER 0.09f
#define KNUCKLE 0.035f
#define SECONDS (1.0f / 90.0f)
#define DEGREES 0.0174532925f

static struct model_node model_nodes[MAXIMUM_NODES_PER_ANIMATION];
static struct vr_arms_node graph_nodes[MAXIMUM_NODES_PER_ANIMATION];
static struct model model = { { 0, model_nodes } };
static struct animation_graph graph = { { 0, graph_nodes } };
static short root, uppers[2], lowers[2], wrists[2], tips[2][5], gun, magazine, bolt, shell;

static short node(char const *name, short parent, real x, real y, real z, boolean in_model)
{
    short index = (short)graph.nodes.count++;

    strcpy(graph_nodes[index].name, name);
    graph_nodes[index].parent_node_index = parent;
    if (in_model)
    {
        struct model_node *made = &model_nodes[model.nodes.count++];

        strcpy(made->name, name);
        made->parent_node_index = parent;
        made->default_translation.x = x;
        made->default_translation.y = y;
        made->default_translation.z = z;
    }
    return index;
}

static void make(boolean root_is_its_own)
{
    static char const *const fingers[5] = { "index", "middle", "ring", "pinky", "thumb" };
    static char const *const joints[3] = { "low", "mid", "tip" };
    char name[32];
    int arm, finger, joint;

    root = node("frame bone24", NONE, 0, 0, 0, TRUE);
    for (arm = 0; arm < 2; arm++)
    {
        char side = arm ? 'l' : 'r';
        real out = arm ? 1.0f : -1.0f;

        sprintf(name, "frame %c upperarm", side);
        uppers[arm] = node(name, root, 0, out * 0.05f, 0, TRUE);
        sprintf(name, "frame %c forearm", side);
        lowers[arm] = node(name, uppers[arm], UPPER, 0, 0, TRUE);
        sprintf(name, "frame %c wriste", side);
        wrists[arm] = node(name, lowers[arm], LOWER, 0, 0, TRUE);
        for (finger = 0; finger < 5; finger++)
        {
            short parent = wrists[arm];

            for (joint = 0; joint < 3; joint++)
            {
                sprintf(name, "frame %c %s %s", side, fingers[finger], joints[joint]);
                parent = node(name, parent, joint ? 0.01f : finger == 4 ? 0.01f : KNUCKLE, 0,
                    joint ? 0.0f : finger == 4 ? 0.012f : 0.009f - 0.006f * finger, TRUE);
            }
            tips[arm][finger] = parent;
        }
    }
    gun = node("frame gun", wrists[0], 0.03f, 0.005f, 0, FALSE);
    magazine = node("frame magazine", gun, 0, 0, 0, FALSE);
    bolt = node("frame bolt", gun, 0, 0, 0, FALSE);
    node("frame round", magazine, 0, 0, 0, FALSE);
    shell = node("frame bullet", gun, 0, 0, 0, FALSE);
    if (root_is_its_own)
        graph_nodes[root].parent_node_index = root;
}

/* ---------- its poses */

static real length_of(real const *a, real const *b)
{
    real x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];

    return (real)sqrt(x * x + y * y + z * z);
}

static real angle_of(real_vector3d const *a, real_vector3d const *b)
{
    real dot = a->i * b->i + a->j * b->j + a->k * b->k;

    return (real)acos(PIN(dot, -1.0f, 1.0f)) / DEGREES;
}

static void about(real_vector3d *v, real x, real y, real z, real degrees)
{
    float axis[4], turned[3], half = degrees * DEGREES * 0.5f;

    axis[0] = x * (float)sin(half);
    axis[1] = y * (float)sin(half);
    axis[2] = z * (float)sin(half);
    axis[3] = (float)cos(half);
    vr_rotate(axis, v->n, turned);
    memcpy(v->n, turned, sizeof(turned));
}

/* the magazine in the gun and the round on it; where the hand has the magazine in the reload; how far back the bolt */
static real_orientation const in_gun = { { { 0, 0, 0, 1 } }, { { 0.02f, 0, -0.02f } }, 1.0f };
static real_orientation const on_top = { { { 0, 0, 0, 1 } }, { { 0, 0, 0.004f } }, 1.0f };
static real const in_hand[3] = { 0.030f, -0.010f, 0.012f };
static real bolt_back;

/* the reload: the hand comes to the magazine, still for a while with that in the gun (frames 5 to 9), carries it off
(10 to 14, slipping but from 11 to 12), and holds still while it lies far away (20 to 24) */
static void animation_get_node_orientations(struct model const *of, struct animation const *animation, short frame,
    real_orientation *orientations)
{
    static real const slips[5] = { 0.0f, 0.0008f, 0.0008f, 0.0f, 0.0008f };
    real hand[3], place[3], wrist[3];
    short index;
    int k;

    (void)of;
    for (index = 0; index < graph.nodes.count; index++)
    {
        memset(&orientations[index], 0, sizeof(orientations[index]));
        orientations[index].rotation.n[3] = orientations[index].scale = 1.0f;
        if (index < gun)
            orientations[index].translation = model_nodes[index].default_translation;
    }
    orientations[gun].translation.x = 0.03f;
    orientations[magazine] = orientations[shell] = in_gun;
    orientations[magazine + 2] = on_top;
    memset(hand, 0, sizeof(hand));
    hand[0] = -0.01f * (frame < 5 ? 5 - frame : frame < 10 ? 0 : frame < 20 ? frame - 9 : 4);
    hand[2] = -0.02f * (frame < 10 ? 0 : frame < 20 ? frame - 9 : 4);
    for (k = 0; k < 3; k++)
    {
        orientations[wrists[1]].translation.n[k] += hand[k];
        wrist[k] = (k == 0 ? UPPER + LOWER : k == 1 ? 0.05f : 0.0f) + hand[k];
        place[k] = (k == 0 ? UPPER + LOWER + 0.03f : k == 1 ? -0.05f : 0.0f);
    }
    /* (another, 40 frames of the whole of it: out with the hand from frame 10 to 20, and in again by 30) */
    if (animation->frame_count == 40)
    {
        real down = -0.012f * (frame < 10 ? 0 : frame < 20 ? frame - 10 : frame < 30 ? 30 - frame : 0);

        orientations[wrists[1]].translation = model_nodes[wrists[1]].default_translation;
        orientations[wrists[1]].translation.y -= 0.07f;
        orientations[wrists[1]].translation.z += down;
        for (k = 0; k < 3; k++)
        {
            wrist[k] = (k == 0 ? UPPER + LOWER : k == 1 ? -0.02f : 0.0f) + (k == 2 ? down : 0.0f);
            if (frame >= 10 && frame < 30)
                orientations[magazine].translation.n[k] = wrist[k] + in_hand[k] - place[k];
        }
        return;
    }
    if (animation->carried != NONE && frame >= 10 && frame < 15)
    {
        for (k = 0; k < 3; k++)
            orientations[animation->carried].translation.n[k] = wrist[k] + in_hand[k] - place[k] + (k == 0 ? slips[frame - 10] : 0.0f);
    }
    else if (frame >= 15)
    {
        orientations[magazine].translation.z = orientations[shell].translation.z = -1.0f;
    }
}

/* the model as an animation has it: the gun held ahead, both wrists turned by `turned` */
static void animate(real_matrix4x3 *matrices, real turned)
{
    int index;

    vr_arms_neutral(matrices, &model);
    for (index = 0; index < 2; index++)
    {
        about(&matrices[wrists[index]].forward, 0, 0, 1, turned);
        about(&matrices[wrists[index]].left, 0, 0, 1, turned);
    }
    matrices[gun] = matrices[wrists[0]];
    {
        real_matrix4x3 place;

        matrix4x3_from_orientation(&place, &in_gun);
        vr_arms_attach(&matrices[gun], &place, &matrices[magazine]);
        matrices[shell] = matrices[magazine];
        place.position.z = 0.01f + bolt_back;
        vr_arms_attach(&matrices[gun], &place, &matrices[bolt]);
        matrix4x3_from_orientation(&place, &on_top);
        vr_arms_attach(&matrices[magazine], &place, &matrices[magazine + 2]);
    }
    for (index = 0; index < graph.nodes.count; index++)
    {
        matrices[index].position.x += 0.02f;
        matrices[index].position.z += 1.8f;
    }
}

static void hand_at(struct vr_arms_hand *hand, real x, real y, real z)
{
    memset(hand, 0, sizeof(*hand));
    hand->valid = TRUE;
    hand->grip.x = x;
    hand->grip.y = y;
    hand->grip.z = z;
    /* (a fist ahead, its thumb up) */
    hand->forward.k = 1.0f;
    hand->up.i = -1.0f;
}

static void pose_of(struct vr_arms_pose *pose)
{
    memset(pose, 0, sizeof(*pose));
    pose->head.z = 2.0f;
    pose->head_forward.i = pose->body_forward.i = 1.0f;
    pose->head_up.k = 1.0f;
    pose->seconds = SECONDS;
    hand_at(&pose->main, 0.13f, -0.06f, 1.88f);
    hand_at(&pose->off, 0.13f, 0.06f, 1.88f);
}

static void run_frames(real_matrix4x3 *matrices, struct animation_graph *with, struct vr_arms_pose const *pose, real turned,
    int frames)
{
    while (frames-- > 0)
    {
        if (with)
            animate(matrices, turned);
        else
            vr_arms_neutral(matrices, &model);
        vr_arms_pose(matrices, (short)(with ? with->nodes.count : model.nodes.count), with, &model, pose);
    }
}

/* the middle of the closed palm, from the wrist */
static void palm_at(real_matrix4x3 const *wrist, boolean left, real out[3])
{
    int k;

    for (k = 0; k < 3; k++)
    {
        out[k] = wrist->position.n[k] + wrist->forward.n[k] * KNUCKLE * VR_ARMS_PALM_ALONG +
            wrist->left.n[k] * (left ? -1.0f : 1.0f) * VR_ARMS_PALM_OFF * VR_UNITS_PER_METRE;
    }
}

static void mirror(real_matrix4x3 *matrices, int count)
{
    while (count-- > 0)
    {
        matrices[count].forward.j *= -1.0f;
        matrices[count].left.j *= -1.0f;
        matrices[count].up.j *= -1.0f;
        matrices[count].position.y *= -1.0f;
    }
}

/* one frame of a weapon with a magazine, as vr_view.c has it: posed by the game turned by `turned`, then the arms */
static void magazine_frame(real_matrix4x3 *matrices, struct vr_magazine_frame *frame, struct vr_arms_pose *pose, real turned,
    boolean mirrored)
{
    short count = (short)graph.nodes.count;

    animate(matrices, turned);
    vr_magazine_weapon(matrices, count, frame);
    if (mirrored)
    {
        real_matrix4x3 kept[5];

        memcpy(kept, &matrices[gun], sizeof(kept));
        mirror(matrices, count);
        memcpy(&matrices[gun], kept, sizeof(kept));
    }
    pose->main_left = mirrored;
    pose->hold = vr_magazine_hold();
    pose->off_holds = frame->held;
    pose->off_on_weapon = frame->reloading && !vr_magazine_by_hand();
    vr_arms_pose(matrices, count, &graph, &model, pose);
    vr_magazine_place(matrices, count);
}

/* the free hand is the magazine's, not the fore-end's */
static boolean near_now(void)
{
    struct vr_magazine_reload reload;

    vr_magazine_reload(&reload);
    return reload.near;
}

int main(int argc, char **argv)
{
    static struct animation carried = { _animation_base, 30 }, uncarried = { _animation_base, 30 };
    struct vr_magazine_frame weapon;
    char const *case_name = argc > 1 ? argv[1] : "";
    static real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION], other[MAXIMUM_NODES_PER_ANIMATION];
    struct vr_arms_pose pose;
    real palm[3];
    int step, axis, arm, index;

    make(TRUE);
    vr_arms_reset();
    vr_magazine_reset();
    pose_of(&pose);
    carried.node_count = uncarried.node_count = (short)graph.nodes.count;
    carried.carried = magazine;
    uncarried.carried = NONE;
    memset(&weapon, 0, sizeof(weapon));
    weapon.weapon_index = 7;
    weapon.graph = &graph;
    weapon.hands = &model;
    weapon.animations[0] = &uncarried;
    weapon.animations[1] = &carried;
    weapon.camera.scale = weapon.camera.forward.i = weapon.camera.left.j = weapon.camera.up.k = 1.0f;
    weapon.idle = TRUE;
    weapon.seconds = SECONDS;
    CASE("magazine-held")
    {
        /* the magazine in the free hand is where the reload has it in the hand, wherever that is; not in the gun too */
        real_matrix4x3 const *drawn;
        real expected[3];

        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!vr_magazine_drawn() && matrices[magazine].scale == 1.0f, "a magazine in the hand before one is taken");
        CHECK(vr_magazine_hold() != NULL, "no hold found in the reload");
        weapon.held = TRUE;
        about(&pose.off.forward, 0, 1, 0, 50);
        about(&pose.off.up, 0, 1, 0, 50);
        for (step = 0; step < 30; step++)
            magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        drawn = vr_magazine_drawn();
        CHECK(drawn != NULL, "no magazine in the hand");
        for (axis = 0; axis < 3; axis++)
        {
            real_matrix4x3 const *wrist = &matrices[wrists[1]];

            expected[axis] = wrist->position.n[axis] + wrist->forward.n[axis] * (in_hand[0] + 0.0008f) +
                wrist->left.n[axis] * in_hand[1] + wrist->up.n[axis] * in_hand[2];
        }
        CHECK(length_of(drawn[magazine].position.n, expected) < 1e-4f, "the magazine %f from its place in the hand",
            length_of(drawn[magazine].position.n, expected));
        CHECK(drawn[magazine].scale == 1.0f && drawn[magazine + 2].scale == 1.0f, "the magazine not drawn whole");
        CHECK(fabs(length_of(drawn[magazine + 2].position.n, drawn[magazine].position.n) - 0.004f) < 1e-5f, "its round not on it");
        CHECK(drawn[gun].scale == 0.0f && drawn[bolt].scale == 0.0f && drawn[wrists[1]].scale == 0.0f, "more than it drawn");
        CHECK(matrices[magazine].scale == 0.0f && matrices[magazine + 2].scale == 0.0f && matrices[gun].scale == 1.0f &&
            matrices[bolt].scale == 1.0f, "the gun still has it, or lost more");
        /* (the fingers the reload's: straight there) */
        CHECK(angle_of(&matrices[tips[1][1]].forward, &matrices[wrists[1]].forward) < 0.5f, "the fingers not closed about it");
        weapon.held = FALSE;
        for (step = 0; step < 30; step++)
            magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!vr_magazine_drawn() && matrices[magazine].scale == 1.0f, "a magazine let go of is still held");
        CHECK(angle_of(&matrices[tips[1][1]].forward, &matrices[wrists[1]].forward) > 5.0f, "the fingers still about it");
    }
    else CASE("magazine-mirrored")
    {
        /* in the right hand of a left-handed player: at the other side, itself not mirrored */
        struct vr_arms_pose left = pose;
        real_matrix4x3 right_hand[MAXIMUM_NODES_PER_ANIMATION];

        weapon.held = TRUE;
        for (step = 0; step < 30; step++)
            magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        memcpy(right_hand, vr_magazine_drawn(), sizeof(right_hand[0]) * graph.nodes.count);
        vr_arms_reset();
        left.main.grip.y *= -1.0f;
        left.off.grip.y *= -1.0f;
        for (step = 0; step < 30; step++)
            magazine_frame(matrices, &weapon, &left, 0, TRUE);
        right_hand[magazine].position.y *= -1.0f;
        CHECK(length_of(vr_magazine_drawn()[magazine].position.n, right_hand[magazine].position.n) < 1e-4f,
            "not where the other hand has it");
        CHECK(vr_arms_winding(&vr_magazine_drawn()[magazine]) > 0.0f && vr_arms_winding(&vr_magazine_drawn()[magazine + 2]) > 0.0f,
            "the magazine is mirrored");
    }
    else CASE("magazine-in")
    {
        /* brought to the gun: from the hand into its place; the gun and the free hand the player's while the game reloads, its
        bolt the animation's */
        real_matrix4x3 rest[MAXIMUM_NODES_PER_ANIMATION];
        real before, last, held[3];

        /* (the hand off the gun, where it begins) */
        for (step = 0; step < 30; step++)
            magazine_frame(rest, &weapon, &pose, 0, FALSE);
        weapon.held = TRUE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        memcpy(held, vr_magazine_drawn()[magazine].position.n, sizeof(held));
        weapon.held = FALSE;
        weapon.reloads++;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(vr_magazine_by_hand() && !vr_magazine_drawn(), "not a reload by hand");
        CHECK(length_of(matrices[magazine].position.n, held) < 1e-4f && matrices[magazine].scale == 1.0f,
            "the magazine jumped by %f", length_of(matrices[magazine].position.n, held));
        weapon.idle = FALSE;
        weapon.reloading = TRUE;
        bolt_back = 0.005f;
        last = length_of(held, rest[magazine].position.n);
        before = last;
        for (step = 0; step < 30; step++)
        {
            real left;

            magazine_frame(matrices, &weapon, &pose, 40, FALSE);
            left = length_of(matrices[magazine].position.n, rest[magazine].position.n);
            CHECK(left <= last + 1e-5f, "frame %d: the magazine goes back", step);
            CHECK(last - left < before * 0.25f, "frame %d: it jumps by %f of %f", step, last - left, before);
            last = left;
            CHECK(length_of(matrices[gun].position.n, rest[gun].position.n) < 1e-5f && angle_of(&matrices[gun].forward,
                &rest[gun].forward) < 0.2f, "the gun turned with the animation");
            palm_at(&matrices[wrists[1]], TRUE, palm);
            CHECK(length_of(palm, pose.off.grip.n) < 1e-4f, "the free hand taken by the animation");
        }
        CHECK(last < 1e-5f, "the magazine never in its place: %f", last);
        CHECK(fabs(length_of(matrices[bolt].position.n, rest[bolt].position.n) - 0.005f) < 1e-5f, "the bolt not drawn back");
        weapon.idle = TRUE;
        weapon.reloading = FALSE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!vr_magazine_by_hand(), "the reload by hand never ends");
        /* (a reload at the button after it is the game's) */
        weapon.idle = FALSE;
        weapon.reloading = TRUE;
        for (step = 0; step < 30; step++)
            magazine_frame(matrices, &weapon, &pose, 40, FALSE);
        CHECK(angle_of(&matrices[gun].forward, &rest[gun].forward) > 30.0f, "the button's reload is not animated");
        palm_at(&matrices[wrists[1]], TRUE, palm);
        CHECK(length_of(palm, pose.off.grip.n) > 0.005f, "the button's reload without the hand");
        /* (a gesture the game does nothing at: over soon) */
        weapon.idle = TRUE;
        weapon.reloading = FALSE;
        weapon.reloads++;
        for (step = 0; step < 60; step++)
            magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!vr_magazine_by_hand(), "waiting for ever for the game to reload");
    }
    else CASE("magazine-steps")
    {
        /* the weapon's own steps: the hand takes the magazine out of the gun, lets it fall, brings a new one */
        static struct animation whole = { _animation_base, 40 };
        struct vr_magazine_reload reload;
        struct vr_reload_step const *steps;
        real_matrix4x3 at;
        unsigned long bits;
        real apart;

        whole.node_count = (short)graph.nodes.count;
        whole.carried = magazine;
        weapon.animations[0] = weapon.animations[1] = &whole;
        weapon.steps = weapon.wanted = weapon.palm_valid = weapon.hand_free = TRUE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        vr_magazine_reload(&reload);
        CHECK(reload.steps && !reload.near && !reload.begun, "no steps found, or begun by themselves");
        steps = vr_magazine.scripts[1].steps;
        CHECK(vr_magazine.scripts[1].count == 2, "%d steps", vr_magazine.scripts[1].count);
#define PALM(index, field, down) (at = *global_identity4x3, at.position = steps[index].field, at.position.z -= (down), \
        vr_arms_attach(&matrices[gun], &at, &at), weapon.palm = at.position)
        PALM(0, palm, 0.0f);
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        vr_magazine_reload(&reload);
        CHECK(reload.near && !reload.begun && !vr_magazine_by_hand(), "an open hand by it");
        weapon.hand_closed = TRUE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(vr_magazine_by_hand() && matrices[magazine].scale == 1.0f && !vr_magazine_drawn(), "taken, and in the gun yet");
        PALM(0, palm, 0.03f * VR_UNITS_PER_METRE);
        bits = vr_magazine_weapon(matrices, (short)graph.nodes.count, &weapon);
        CHECK(bits & (1UL << _vr_reload_press_bit), "the game's button not pressed (%lx)", bits);
        weapon.idle = FALSE;
        weapon.game_reloads = weapon.reloading = TRUE;
        magazine_frame(matrices, &weapon, &pose, 40, FALSE);
        CHECK(vr_magazine_drawn() && vr_magazine_drawn()[magazine].scale == 1.0f && matrices[magazine].scale == 0.0f &&
            matrices[magazine + 2].scale == 0.0f, "not out, in the hand");
        weapon.hand_closed = FALSE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!vr_magazine_drawn() && !vr_magazine_in_hand() && matrices[magazine].scale == 0.0f, "not let fall");
        PALM(0, palm, 0.5f * VR_UNITS_PER_METRE);
        weapon.hand_closed = TRUE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(vr_magazine_in_hand() && vr_magazine_drawn(), "no new one");
        PALM(1, palm_to, 0.05f * VR_UNITS_PER_METRE);
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        vr_magazine_reload(&reload);
        matrix4x3_from_orientation(&at, &in_gun);
        vr_arms_attach(&matrices[gun], &at, &at);
        apart = length_of(matrices[magazine].position.n, at.position.n);
        CHECK(apart > 0.02f * VR_UNITS_PER_METRE, "it jumps in, %f left", apart);
        CHECK(reload.fed && !reload.part && !vr_magazine_drawn() && matrices[magazine].scale == 1.0f, "not in");
        for (step = 0; step < 30; step++)
            magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        vr_magazine_reload(&reload);
        CHECK(reload.begun && !reload.dry, "whole, while the game reloads");
        matrix4x3_from_orientation(&at, &in_gun);
        vr_arms_attach(&matrices[gun], &at, &at);
        apart = length_of(matrices[magazine].position.n, at.position.n);
        CHECK(apart < 1e-3f, "%f from its place", apart);
        weapon.idle = TRUE;
        weapon.game_reloads = weapon.reloading = weapon.wanted = FALSE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!vr_magazine_by_hand(), "by hand for ever");
    }
    else CASE("magazine-none")
    {
        /* no hold in the reload: nothing in the hand, and the reload the game's. A shell: in the hand, the gun as it was, its
        reload the game's */
        weapon.animations[1] = NULL;
        weapon.held = TRUE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!vr_magazine_hold() && !vr_magazine_drawn() && matrices[magazine].scale == 1.0f, "a magazine held out of nothing");
        {
            /* a shotgun not pumped was in the hand before it: its pump holds this one's trigger no more */
            struct vr_magazine_reload told;

            vr_magazine.pump_active = vr_magazine.pump_by_hand = vr_magazine.shells_active = TRUE;
            vr_magazine.shells.unpumped = vr_magazine.shells.spent = 1;
            vr_magazine_reload(&told);
            CHECK(told.unpumped && told.pump_by_hand, "a shotgun's");
            magazine_frame(matrices, &weapon, &pose, 0, FALSE);
            vr_magazine_reload(&told);
            CHECK(!told.unpumped && !told.pump_by_hand && !told.spent && !told.steps && told.unheld, "a shotgun's pump, on another");
        }
        weapon.held = FALSE;
        weapon.reloads++;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!vr_magazine_by_hand(), "a reload by hand of nothing");
        weapon.animations[1] = &carried;
        weapon.one_round = weapon.held = TRUE;
        carried.carried = shell;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(vr_magazine_drawn() && vr_magazine_drawn()[shell].scale == 1.0f &&
            vr_magazine_drawn()[magazine].scale == 0.0f, "no shell in the hand");
        CHECK(matrices[magazine].scale == 1.0f && matrices[shell].scale == 1.0f, "the gun lost its tube");
        weapon.held = FALSE;
        weapon.reloads++;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!vr_magazine_by_hand(), "the shells after the first have no hand");
        /* the hand that brought it takes hold of nothing else while the game loads, unless it opens */
        weapon.reloading = weapon.idle = FALSE;
        weapon.hand_closed = FALSE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!near_now(), "an open hand");
        weapon.hand_closed = weapon.held = TRUE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(near_now(), "on its way with the shell");
        weapon.held = FALSE;
        weapon.reloads++;
        for (step = 0; step < 3; step++)
            magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(near_now(), "before the game begins");
        weapon.reloading = TRUE;
        for (step = 0; step < 200; step++)
            magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(near_now(), "while the game loads");
        weapon.reloading = FALSE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!near_now(), "after it");
        weapon.reloads++;
        for (step = 0; step < 90; step++)
            magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!near_now(), "the game loads nothing");
        weapon.reloads++;
        weapon.reloading = TRUE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(near_now(), "brought again");
        weapon.hand_closed = FALSE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        weapon.hand_closed = TRUE;
        magazine_frame(matrices, &weapon, &pose, 0, FALSE);
        CHECK(!near_now(), "opened, and closed on the weapon");
    }
    else CASE("turn")
    {
        /* a hand turned about any axis of its controller's turns about its palm, which stays where the controller is */
        real behind = (real)sqrt(KNUCKLE * VR_ARMS_PALM_ALONG * KNUCKLE * VR_ARMS_PALM_ALONG +
            VR_ARMS_PALM_OFF * VR_UNITS_PER_METRE * VR_ARMS_PALM_OFF * VR_UNITS_PER_METRE);

        for (axis = 0; axis < 3; axis++)
        {
            for (step = 0; step < 36; step++)
            {
                real_matrix4x3 const *wrist = &matrices[wrists[0]];
                real_vector3d before, after, up;

                pose_of(&pose);
                run_frames(matrices, NULL, &pose, 0, 1);
                before = wrist->forward;
                up = wrist->up;
                about(&pose.main.forward, axis == 0, axis == 1, axis == 2, step * 10.0f);
                about(&pose.main.up, axis == 0, axis == 1, axis == 2, step * 10.0f);
                run_frames(matrices, NULL, &pose, 0, 1);
                after = before;
                about(&after, axis == 0, axis == 1, axis == 2, step * 10.0f);
                about(&up, axis == 0, axis == 1, axis == 2, step * 10.0f);
                palm_at(wrist, FALSE, palm);
                CHECK(length_of(palm, pose.main.grip.n) < 1e-4f, "axis %d, %d degrees: the palm %f from the controller", axis,
                    step * 10, length_of(palm, pose.main.grip.n));
                CHECK(fabs(length_of(wrist->position.n, pose.main.grip.n) - behind) < 1e-4f, "the wrist %f from it",
                    length_of(wrist->position.n, pose.main.grip.n));
                CHECK(angle_of(&after, &wrist->forward) < 0.2f && angle_of(&up, &wrist->up) < 0.2f, "axis %d, %d degrees: the hand turned otherwise by %f", axis,
                    step * 10, angle_of(&after, &wrist->forward));
            }
        }
        pose_of(&pose);
        run_frames(matrices, NULL, &pose, 0, 1);
        CHECK(matrices[wrists[0]].forward.i > 0.9f && matrices[wrists[0]].up.k > 0.9f && matrices[wrists[0]].left.j > 0.9f,
            "a fist ahead, thumb up: the fingers ahead, the palm inward");
        CHECK(matrices[wrists[0]].position.x < pose.main.grip.x, "the wrist behind the palm");
    }
    else CASE("free")
    {
        /* a free hand has nothing of the weapon's animation: the same whatever that is, and as with no weapon at all */
        run_frames(matrices, &graph, &pose, 0, 30);
        run_frames(other, &graph, &pose, 70, 30);
        palm_at(&matrices[wrists[1]], TRUE, palm);
        CHECK(length_of(palm, pose.off.grip.n) < 1e-4f, "the other hand's palm %f from its controller",
            length_of(palm, pose.off.grip.n));
        for (index = wrists[1]; index <= tips[1][4]; index++)
        {
            CHECK(length_of(matrices[index].position.n, other[index].position.n) < 1e-4f &&
                angle_of(&matrices[index].forward, &other[index].forward) < 0.2f, "node %d moved with the weapon", index);
        }
        run_frames(other, NULL, &pose, 0, 30);
        for (index = wrists[1]; index <= tips[1][4]; index++)
        {
            CHECK(length_of(matrices[index].position.n, other[index].position.n) < 1e-4f,
                "node %d elsewhere with no weapon", index);
        }
    }
    else CASE("weapon")
    {
        /* the weapon's hand, and the other on the weapon, stay where the animation has them; a bare one does not */
        real_matrix4x3 animated[MAXIMUM_NODES_PER_ANIMATION];

        pose.off_on_weapon = TRUE;
        animate(animated, 20);
        run_frames(matrices, &graph, &pose, 20, 30);
        for (arm = 0; arm < 2; arm++)
        {
            CHECK(length_of(matrices[wrists[arm]].position.n, animated[wrists[arm]].position.n) < 1e-5f &&
                length_of(matrices[tips[arm][1]].position.n, animated[tips[arm][1]].position.n) < 1e-5f,
                "arm %d's hand moved off the weapon", arm);
        }
        CHECK(length_of(matrices[gun].position.n, animated[gun].position.n) < 1e-5f, "the gun moved");
        pose.main_bare = TRUE;
        run_frames(matrices, &graph, &pose, 20, 30);
        palm_at(&matrices[wrists[0]], FALSE, palm);
        CHECK(length_of(palm, pose.main.grip.n) < 1e-4f, "a bare hand %f from its controller",
            length_of(palm, pose.main.grip.n));
    }
    else CASE("stays")
    {
        /* the hand let go of the weapon, the other keeps it: the hand at its controller, the weapon and the other hand
           where they are */
        real_matrix4x3 animated[MAXIMUM_NODES_PER_ANIMATION];

        pose.off_on_weapon = pose.main_bare = pose.weapon_stays = TRUE;
        animate(animated, 20);
        run_frames(matrices, &graph, &pose, 20, 30);
        palm_at(&matrices[wrists[0]], FALSE, palm);
        CHECK(length_of(palm, pose.main.grip.n) < 1e-4f, "the hand %f from its controller",
            length_of(palm, pose.main.grip.n));
        CHECK(length_of(matrices[gun].position.n, animated[gun].position.n) < 1e-5f &&
            length_of(matrices[magazine].position.n, animated[magazine].position.n) < 1e-5f, "the gun moved");
        CHECK(length_of(matrices[wrists[1]].position.n, animated[wrists[1]].position.n) < 1e-5f, "and the hand that keeps it");
    }
    else CASE("mirror")
    {
        /* the weapon in the left hand: all of it the right hand's, mirrored */
        struct vr_arms_pose left = pose;

        run_frames(matrices, &graph, &pose, 15, 30);
        mirror(matrices, graph.nodes.count);
        left.main_left = TRUE;
        left.main.grip.y *= -1.0f;
        left.off.grip.y *= -1.0f;
        vr_arms_reset();
        for (step = 0; step < 30; step++)
        {
            animate(other, 15);
            mirror(other, graph.nodes.count);
            vr_arms_pose(other, (short)graph.nodes.count, &graph, &model, &left);
        }
        for (index = 0; index < graph.nodes.count; index++)
        {
            CHECK(length_of(matrices[index].position.n, other[index].position.n) < 1e-4f &&
                angle_of(&matrices[index].up, &other[index].up) < 0.3f, "node %s is not the other side's",
                graph_nodes[index].name);
        }
    }
    else CASE("lengths")
    {
        /* anywhere the hand goes, beyond the arm's reach too, the arm has its bones' lengths and ends at the wrist */
        pose.seated = TRUE;
        for (step = 0; step < 400; step++)
        {
            pose.main.grip.x = 0.02f + (step * 37 % 100) * 0.004f;
            pose.main.grip.y = -0.25f + (step * 53 % 100) * 0.005f;
            pose.main.grip.z = 1.65f + (step * 71 % 100) * 0.006f;
            run_frames(matrices, NULL, &pose, 0, 1);
            CHECK(fabs(length_of(matrices[uppers[0]].position.n, matrices[lowers[0]].position.n) - UPPER) < 1e-3f,
                "the upper arm %f", length_of(matrices[uppers[0]].position.n, matrices[lowers[0]].position.n));
            CHECK(fabs(length_of(matrices[lowers[0]].position.n, matrices[wrists[0]].position.n) - LOWER) < 1e-3f,
                "the forearm %f", length_of(matrices[lowers[0]].position.n, matrices[wrists[0]].position.n));
            palm_at(&matrices[wrists[0]], FALSE, palm);
            CHECK(length_of(palm, pose.main.grip.n) < 1e-4f, "the palm off the controller");
        }
    }
    else CASE("eyes")
    {
        /* anywhere about the head, on foot: no more of the arm is near an eye than its hand, what is left of it ends at the
        wrist, the hand is where it was, and nothing is there in one frame and gone in the next */
        real_matrix4x3 whole[MAXIMUM_NODES_PER_ANIMATION];
        real eyes[2][3], last = 0;
        int near_ones = 0, eye, part, k;

        for (eye = 0; eye < 2; eye++)
        {
            for (k = 0; k < 3; k++)
                eyes[eye][k] = pose.head.n[k];
            eyes[eye][1] += (eye ? 0.032f : -0.032f) * VR_UNITS_PER_METRE;
        }
        for (step = 0; step < 4000; step++)
        {
            real t = step * 0.004f;

            pose.main.grip.x = pose.head.x + (0.10f + 0.14f * (real)cos(t)) * VR_UNITS_PER_METRE;
            pose.main.grip.y = pose.head.y + (-0.05f + 0.22f * (real)sin(t * 1.3f)) * VR_UNITS_PER_METRE;
            pose.main.grip.z = pose.head.z + (-0.08f + 0.14f * (real)sin(t * 0.7f)) * VR_UNITS_PER_METRE;
            run_frames(matrices, NULL, &pose, 0, step ? 1 : 60);
            /* (the arms' state is each frame's own: the same frame again, whole) */
            pose.seated = TRUE; pose.seconds = 0; run_frames(whole, NULL, &pose, 0, 1); pose.seated = FALSE; pose.seconds = 0.011f;
            CHECK(length_of(whole[lowers[0]].position.n, whole[wrists[0]].position.n) > LOWER - 1e-3f, "seated, whole");
            CHECK(!memcmp(&matrices[wrists[0]], &whole[wrists[0]], sizeof(whole[0])), "the hand moved");
            for (part = 1; part <= 10; part++)
            {
                /* (a tenth of the forearm drawn, and of the arm above it) */
                real at[3], reach = length_of(matrices[lowers[0]].position.n, matrices[wrists[0]].position.n) * part / 10;

                for (eye = 0; eye < 2; eye++)
                {
                    for (k = 0; k < 3; k++)
                        at[k] = matrices[wrists[0]].position.n[k] - matrices[lowers[0]].forward.n[k] * reach;
                    if (reach > 0.02f * VR_UNITS_PER_METRE)
                        CHECK(length_of(at, eyes[eye]) / VR_UNITS_PER_METRE > 0.17f - 0.02f, "step %d: the forearm %.3f m from an eye", step,
                            length_of(at, eyes[eye]) / VR_UNITS_PER_METRE);
                }
            }
            near_ones += matrices[lowers[0]].scale < 0.5f;
            for (k = 0; k < 3; k++)
                CHECK(fabs(matrices[lowers[0]].position.n[k] + matrices[lowers[0]].forward.n[k] * LOWER * matrices[lowers[0]].scale -
                    matrices[wrists[0]].position.n[k]) < 1e-3f && fabs(matrices[uppers[0]].position.n[k] +
                    matrices[uppers[0]].forward.n[k] * UPPER * matrices[uppers[0]].scale - matrices[lowers[0]].position.n[k]) < 1e-3f,
                    "the arm's bones apart");
            CHECK(!step || fabs(matrices[lowers[0]].scale - last) < 0.12f, "step %d: from %f of it to %f", step, last,
                matrices[lowers[0]].scale);
            last = matrices[lowers[0]].scale;
        }
        CHECK(near_ones > 300, "near %d times", near_ones);
        /* before the body, whole */
        pose.main.grip.x = pose.head.x + 0.35f * VR_UNITS_PER_METRE; pose.main.grip.z = pose.head.z - 0.3f * VR_UNITS_PER_METRE;
        run_frames(matrices, NULL, &pose, 0, 30);
        CHECK(matrices[lowers[0]].scale == 1.0f && matrices[uppers[0]].scale == 1.0f, "ahead, the arm is short");
    }
    else CASE("twist")
    {
        /* the hand turned on about the forearm, past a half turn: the forearm goes with it by half, never flips */
        real_vector3d last, first;

        run_frames(matrices, NULL, &pose, 0, 60);
        first = last = matrices[lowers[0]].up;
        for (step = 0; step < 400; step++)
        {
            about(&pose.main.forward, 1, 0, 0, 2.0f);
            about(&pose.main.up, 1, 0, 0, 2.0f);
            run_frames(matrices, NULL, &pose, 0, 1);
            CHECK(angle_of(&last, &matrices[lowers[0]].up) < 12.0f, "at %d degrees the forearm turned %f in a frame",
                step * 2, angle_of(&last, &matrices[lowers[0]].up));
            last = matrices[lowers[0]].up;
            if (step == 45)
                CHECK(angle_of(&first, &last) > 20.0f, "the forearm did not turn with the hand: %f", angle_of(&first, &last));
            if (step == 84)
                CHECK(angle_of(&first, &last) > 75.0f, "the forearm came back past a half turn: %f", angle_of(&first, &last));
        }
    }
    else CASE("fingers")
    {
        /* a fist, a pointing finger, a thumb up: each finger its own */
        real open[5], closed[5];
        real_vector3d ways[VR_THUMB_PLACES], fist;
        int finger, place, other_place;

        run_frames(matrices, NULL, &pose, 0, 60);
        for (finger = 0; finger < 5; finger++)
            open[finger] = length_of(matrices[tips[0][finger]].position.n, matrices[wrists[0]].position.n);
        pose.main.squeeze = 1.0f;
        run_frames(matrices, NULL, &pose, 0, 60);
        for (finger = 0; finger < 5; finger++)
            closed[finger] = length_of(matrices[tips[0][finger]].position.n, matrices[wrists[0]].position.n);
        CHECK(closed[1] < open[1] - 0.005f && closed[2] < open[2] - 0.005f && closed[3] < open[3] - 0.005f,
            "the grip did not close the fingers: %f %f", open[1], closed[1]);
        CHECK(fabs(closed[0] - open[0]) < 1e-4f, "it closed the index");
        CHECK(matrices[tips[0][4]].forward.k > 0.9f, "the thumb not up: %f", matrices[tips[0][4]].forward.k);
        CHECK(matrices[tips[0][1]].forward.i < 0.0f, "a fist's finger does not come back");
        palm_at(&matrices[wrists[0]], FALSE, palm);
        CHECK(matrices[tips[0][1]].position.y > matrices[wrists[0]].position.y, "the fingers closed off the palm");
        pose.main.index = 1.0f;
        run_frames(matrices, NULL, &pose, 0, 60);
        CHECK(length_of(matrices[tips[0][0]].position.n, matrices[wrists[0]].position.n) < open[0] - 0.005f,
            "the trigger did not close the index");
        CHECK(matrices[tips[0][4]].forward.k > 0.9f, "the trigger moved the thumb");
        /* the thumb across the fist, though it lies on the stick */
        pose.main.thumb = 0.75f;
        pose.main.thumb_over[VR_THUMB_STICK] = 1.0f;
        run_frames(matrices, NULL, &pose, 0, 60);
        fist = matrices[tips[0][4]].forward;
        /* on each of the controller's places, its own way there */
        {
            pose.main.squeeze = 0.3f;
            pose.main.index = 0.3f;
            for (place = 0; place < VR_THUMB_PLACES; place++)
            {
                memset(pose.main.thumb_over, 0, sizeof(pose.main.thumb_over));
                pose.main.thumb_over[place] = 1.0f;
                run_frames(matrices, NULL, &pose, 0, 60);
                ways[place] = matrices[tips[0][4]].forward;
                for (other_place = 0; other_place < place; other_place++)
                    CHECK(angle_of(&ways[place], &ways[other_place]) > 5.0f, "places %d and %d alike", place, other_place);
            }
        }
        CHECK(angle_of(&fist, &ways[VR_THUMB_STICK]) > 8.0f, "the thumb not across the fist: %f",
            angle_of(&fist, &ways[VR_THUMB_STICK]));
        /* let go of altogether: straighter than with the thumb on it */
        memset(pose.main.thumb_over, 0, sizeof(pose.main.thumb_over));
        pose.main.squeeze = 0.0f;
        pose.main.index = 0.3f;
        run_frames(matrices, NULL, &pose, 0, 60);
        closed[2] = length_of(matrices[tips[0][2]].position.n, matrices[wrists[0]].position.n);
        pose.main.thumb = 0.0f;
        pose.main.index = 0.1f;
        run_frames(matrices, NULL, &pose, 0, 60);
        CHECK(length_of(matrices[tips[0][2]].position.n, matrices[wrists[0]].position.n) > closed[2] + 0.0005f,
            "the open hand's fingers bent as at rest: %f %f", closed[2],
            length_of(matrices[tips[0][2]].position.n, matrices[wrists[0]].position.n));
    }
    else CASE("lifted")
    {
        /* the weapon's hand: with the player's fingers on the controller as animated; the index off the trigger straight
           ahead, the thumb off the palm's side, each in its time; the others and the gun as they were */
        real_matrix4x3 animated[MAXIMUM_NODES_PER_ANIMATION], *hand = &animated[wrists[0]];
        float before, after;

        animate(animated, 20);
        pose.main.index = 0.3f;
        pose.main.thumb = 0.75f;
        run_frames(matrices, &graph, &pose, 20, 30);
        CHECK(length_of(matrices[tips[0][0]].position.n, animated[tips[0][0]].position.n) < 1e-5f &&
            length_of(matrices[tips[0][4]].position.n, animated[tips[0][4]].position.n) < 1e-5f, "not as animated");
        pose.main.index = 0.0f;
        pose.main.index_off = 1.0f;
        pose.main.thumb = 0.0f;
        run_frames(matrices, &graph, &pose, 20, 1);
        after = length_of(matrices[tips[0][4]].position.n, animated[tips[0][4]].position.n);
        run_frames(matrices, &graph, &pose, 20, 60);
        CHECK(after < 0.5f * length_of(matrices[tips[0][4]].position.n, animated[tips[0][4]].position.n), "at once");
        CHECK(angle_of(&matrices[tips[0][0]].forward, &hand->forward) < 25.0f &&
            length_of(matrices[tips[0][0]].position.n, animated[tips[0][0]].position.n) > 0.0005f,
            "the index not off the trigger, along the hand: %f, %f", angle_of(&matrices[tips[0][0]].forward, &hand->forward),
            length_of(matrices[tips[0][0]].position.n, animated[tips[0][0]].position.n));
        before = vr_arms_dot(animated[tips[0][4]].forward.n, hand->left.n);
        after = vr_arms_dot(matrices[tips[0][4]].forward.n, hand->left.n);
        CHECK(after > before + 0.1f, "the thumb not off the palm's side: %f, %f", before, after);
        CHECK(length_of(matrices[tips[0][2]].position.n, animated[tips[0][2]].position.n) < 1e-5f &&
            length_of(matrices[gun].position.n, animated[gun].position.n) < 1e-5f, "the rest of the hand moved");
    }
    else CASE("nodes")
    {
        /* a graph whose root is its own parent, or no node's; a graph without an arm is left as the game poses it */
        real_matrix4x3 animated[MAXIMUM_NODES_PER_ANIMATION];
        real_point3d at, off;

        animate(animated, 0);
        CHECK(vr_arms_model_palms(animated, (short)graph.nodes.count, &graph, &model, &at, &off), "its own parent: no arms found");
        graph_nodes[root].parent_node_index = NONE;
        vr_arms_reset();
        CHECK(vr_arms_model_palms(animated, (short)graph.nodes.count, &graph, &model, &at, &off), "no parent: no arms found");
        palm_at(&animated[wrists[0]], FALSE, palm);
        CHECK(length_of(palm, at.n) < 1e-5f, "the weapon's palm elsewhere");
        palm_at(&animated[wrists[1]], TRUE, palm);
        CHECK(length_of(palm, off.n) < 1e-5f, "the other hand's palm elsewhere");
        strcpy(graph_nodes[lowers[1]].name, "frame l nothing");
        vr_arms_reset();
        memcpy(matrices, animated, sizeof(matrices));
        vr_arms_pose(matrices, (short)graph.nodes.count, &graph, &model, &pose);
        CHECK(!memcmp(matrices, animated, sizeof(matrices)), "posed with an arm missing");
        strcpy(graph_nodes[lowers[1]].name, "frame l forearm");
        graph_nodes[gun].parent_node_index = gun + 1;
        vr_arms_reset();
        CHECK(!vr_arms_model_palms(animated, (short)graph.nodes.count, &graph, &model, &at, &off), "a parent after its child taken");
    }
    else
        return 2;
    return 0;
}
