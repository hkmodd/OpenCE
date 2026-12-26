/* the first-person arms in the headset (port/linux/game/vr_arms.c), all of it, on a made-up model of two arms and
an animation graph that holds a gun */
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
typedef struct { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
typedef struct { real_quaternion rotation; real_point3d translation; real scale; } real_orientation;
struct tag_block { long count; void *address; };
struct animation_graph { struct tag_block nodes; };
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

/* (the engine's vectors are unions: their initializers leave the inner braces out) */
#pragma clang diagnostic ignored "-Wmissing-braces"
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
static short root, uppers[2], lowers[2], wrists[2], tips[2][5], gun;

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

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    static real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION], other[MAXIMUM_NODES_PER_ANIMATION];
    struct vr_arms_pose pose;
    real palm[3];
    int step, axis, arm, index;

    make(TRUE);
    vr_arms_reset();
    pose_of(&pose);
    CASE("turn")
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
        int finger;

        run_frames(matrices, NULL, &pose, 0, 60);
        for (finger = 0; finger < 5; finger++)
            open[finger] = length_of(matrices[tips[0][finger]].position.n, matrices[wrists[0]].position.n);
        pose.main.squeeze = 1.0f;
        run_frames(matrices, NULL, &pose, 0, 60);
        for (finger = 0; finger < 5; finger++)
            closed[finger] = length_of(matrices[tips[0][finger]].position.n, matrices[wrists[0]].position.n);
        CHECK(closed[1] < open[1] - 0.005f && closed[2] < open[2] - 0.005f && closed[3] < open[3] - 0.005f,
            "the grip did not close the fingers: %f %f", open[1], closed[1]);
        CHECK(fabs(closed[0] - open[0]) < 1e-4f && fabs(closed[4] - open[4]) < 1e-4f, "it closed the index or the thumb");
        CHECK(matrices[tips[0][1]].forward.i < 0.0f, "a fist's finger does not come back");
        palm_at(&matrices[wrists[0]], FALSE, palm);
        CHECK(matrices[tips[0][1]].position.y > matrices[wrists[0]].position.y, "the fingers closed off the palm");
        pose.main.index = 1.0f;
        run_frames(matrices, NULL, &pose, 0, 60);
        CHECK(length_of(matrices[tips[0][0]].position.n, matrices[wrists[0]].position.n) < open[0] - 0.005f,
            "the trigger did not close the index");
    }
    else CASE("nodes")
    {
        /* a graph whose root is its own parent, or no node's; a graph without an arm is left as the game poses it */
        real_matrix4x3 animated[MAXIMUM_NODES_PER_ANIMATION];
        real_point3d at;

        animate(animated, 0);
        CHECK(vr_arms_weapon_palm(animated, (short)graph.nodes.count, &graph, &model, &at), "its own parent: no arms found");
        graph_nodes[root].parent_node_index = NONE;
        vr_arms_reset();
        CHECK(vr_arms_weapon_palm(animated, (short)graph.nodes.count, &graph, &model, &at), "no parent: no arms found");
        palm_at(&animated[wrists[0]], FALSE, palm);
        CHECK(length_of(palm, at.n) < 1e-5f, "the weapon's palm elsewhere");
        strcpy(graph_nodes[lowers[1]].name, "frame l nothing");
        vr_arms_reset();
        memcpy(matrices, animated, sizeof(matrices));
        vr_arms_pose(matrices, (short)graph.nodes.count, &graph, &model, &pose);
        CHECK(!memcmp(matrices, animated, sizeof(matrices)), "posed with an arm missing");
        strcpy(graph_nodes[lowers[1]].name, "frame l forearm");
        graph_nodes[gun].parent_node_index = gun + 1;
        vr_arms_reset();
        CHECK(!vr_arms_weapon_palm(animated, (short)graph.nodes.count, &graph, &model, &at), "a parent after its child taken");
    }
    else
        return 2;
    return 0;
}
