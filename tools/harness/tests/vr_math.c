/* the headset's poses and fields of view in the game's terms (port/linux/game/vr_math.c), an eye's field checked
through the game's own frustum (render_camera_build_frustum) */
#include "harness.h"
#include <math.h>

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define NUMBEROF(a) (sizeof(a) / sizeof((a)[0]))
#define _pi 3.14159265f
#define _real_epsilon 0.0001f
#define match_vassert(file, line, condition, message) ((void)0)
#define csprintf(buffer, ...) ""
#define csmemset memset
#define tangent(x) ((real)tan(x))
typedef union { short v[4]; struct { short y0, x0, y1, x1; }; } rectangle2d;
typedef union { real n[4]; struct { real x0, x1, y0, y1; }; } real_rectangle2d;
typedef union { real n[6]; struct { real x0, x1, y0, y1, z0, z1; }; } real_rectangle3d;
typedef struct { real i, j; } real_vector2d;
typedef struct { real_vector3d n; real d; } real_plane3d;
typedef struct { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
static real_point3d const origin3d;
static real_point3d const *const global_origin3d = &origin3d;
static char temporary[256];

static void cross_product3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *out)
{
    real_vector3d c = {a->j * b->k - a->k * b->j, a->k * b->i - a->i * b->k, a->i * b->j - a->j * b->i};
    *out = c;
}
static real dot(real_vector3d const *a, real_vector3d const *b) { return a->i * b->i + a->j * b->j + a->k * b->k; }
static void normalize3d(real_vector3d *v)
{
    real length = sqrtf(dot(v, v));
    v->i /= length; v->j /= length; v->k /= length;
}
static void negate_vector3d(real_vector3d const *v, real_vector3d *out) { out->i = -v->i; out->j = -v->j; out->k = -v->k; }
static void plane3d_negate(real_plane3d const *p, real_plane3d *out)
{
    negate_vector3d(&p->n, &out->n);
    out->d = -p->d;
}
static void plane3d_from_point_and_normal(real_plane3d *plane, real_point3d const *point, real_vector3d const *normal)
{
    plane->n = *normal;
    plane->d = normal->i * point->x + normal->j * point->y + normal->k * point->z;
}
/* (rows forward, left, up: a rotation, so its inverse is its transpose) */
static void matrix4x3_transform_vector(real_matrix4x3 const *m, real_vector3d const *v, real_vector3d *out)
{
    real_vector3d r = {
        m->forward.i * v->i + m->left.i * v->j + m->up.i * v->k,
        m->forward.j * v->i + m->left.j * v->j + m->up.j * v->k,
        m->forward.k * v->i + m->left.k * v->j + m->up.k * v->k};
    *out = r;
}
static void matrix4x3_transform_point(real_matrix4x3 const *m, real_point3d const *p, real_point3d *out)
{
    real_vector3d v = {p->x, p->y, p->z};
    matrix4x3_transform_vector(m, &v, &v);
    out->x = v.i + m->position.x; out->y = v.j + m->position.y; out->z = v.k + m->position.z;
}
static void matrix4x3_transform_plane(real_matrix4x3 const *m, real_plane3d const *p, real_plane3d *out)
{
    real_vector3d n;
    real_vector3d position = {m->position.x, m->position.y, m->position.z};
    matrix4x3_transform_vector(m, &p->n, &n);
    out->n = n;
    out->d = p->d + dot(&n, &position);
}
static void matrix4x3_inverse(real_matrix4x3 const *m, real_matrix4x3 *out)
{
    real_vector3d p = {-m->position.x, -m->position.y, -m->position.z};
    real_matrix4x3 t = *m;
    t.forward.i = m->forward.i; t.forward.j = m->left.i; t.forward.k = m->up.i;
    t.left.i = m->forward.j; t.left.j = m->left.j; t.left.k = m->up.j;
    t.up.i = m->forward.k; t.up.j = m->left.k; t.up.k = m->up.k;
    t.position.x = t.position.y = t.position.z = 0;
    matrix4x3_transform_vector(&t, &p, &p);
    t.position.x = p.i; t.position.y = p.j; t.position.z = p.k;
    *out = t;
}
static boolean valid_real_matrix4x3(real_matrix4x3 const *m) { return m != NULL; }
static real plane3d_distance_to_point(real_plane3d const *plane, real_point3d const *point)
{
    return plane->n.i * point->x + plane->n.j * point->y + plane->n.k * point->z - plane->d;
}
/* (the frustum's own check that its corners lie on its planes: the worst miss) */
static real worst_miss;
static void render_camera_warn_once(int condition, real distance)
{
    if (distance > worst_miss || distance != distance)
        worst_miss = distance;
}

#include "under_test.inc"

static int close_to(real a, real b, real tolerance) { return fabsf(a - b) <= tolerance; }

/* a point in the frustum's view space (x right, y up, -z ahead) through its projection matrix (row vectors), as
normalized device coordinates */
static void project(struct render_frustum const *frustum, real x, real y, real z, real *ndc_x, real *ndc_y)
{
    real const (*m)[4] = (real const (*)[4])frustum->projection_matrix;
    real clip_x = x * m[0][0] + y * m[1][0] + z * m[2][0] + m[3][0];
    real clip_y = x * m[0][1] + y * m[1][1] + z * m[2][1] + m[3][1];
    real clip_w = x * m[0][3] + y * m[1][3] + z * m[2][3] + m[3][3];
    *ndc_x = clip_x / clip_w;
    *ndc_y = clip_y / clip_w;
}

static void camera_of(struct render_camera *camera, short width, short height)
{
    memset(camera, 0, sizeof(*camera));
    camera->forward.i = 1;
    camera->up.k = 1;
    camera->vertical_field_of_view = _pi * 0.5f;
    camera->viewport_bounds.x1 = camera->window_bounds.x1 = width;
    camera->viewport_bounds.y1 = camera->window_bounds.y1 = height;
    camera->z_near = 0.0625f;
    camera->z_far = 1024;
}

static void check_edges(struct vr_fov const *fov, short width, short height)
{
    struct render_camera camera;
    struct render_frustum frustum;
    real_rectangle2d bounds;
    real x, y;

    camera_of(&camera, width, height);
    vr_fov_bounds(fov, (float)width / (float)height, bounds.n);
    worst_miss = 0;
    render_camera_build_frustum(&camera, &bounds, &frustum, TRUE);
    CHECK(frustum.projection_valid, "a projection");
    CHECK(worst_miss < 1e-3f, "the frustum's corners on its planes (off by %f)", (double)worst_miss);
    project(&frustum, tanf(fov->left) * 10, 0, -10, &x, &y);
    CHECK(close_to(x, -1, 1e-4f), "the left edge at -1, not %f", (double)x);
    project(&frustum, tanf(fov->right) * 10, 0, -10, &x, &y);
    CHECK(close_to(x, 1, 1e-4f), "the right edge at 1, not %f", (double)x);
    project(&frustum, 0, tanf(fov->up) * 10, -10, &x, &y);
    CHECK(close_to(y, 1, 1e-4f), "the top edge at 1, not %f", (double)y);
    project(&frustum, 0, tanf(fov->down) * 10, -10, &x, &y);
    CHECK(close_to(y, -1, 1e-4f), "the bottom edge at -1, not %f", (double)y);
    project(&frustum, 0, 0, -10, &x, &y);
    CHECK(close_to(x, (tanf(-fov->left) - tanf(fov->right)) / (tanf(fov->right) - tanf(fov->left)), 1e-4f),
        "straight ahead sits off-centre as the eye's field does, at %f", (double)x);
    /* the frustum's left plane passes through the left edge's direction */
    {
        real_vector3d edge = {1, -tanf(fov->left), 0};
        real_vector3d const *n = &frustum.world_planes[_render_frustum_plane_left].n;
        CHECK(close_to(n->i * edge.i + n->j * edge.j + n->k * edge.k, 0, 1e-4f), "the left plane holds the left edge");
    }
}

/* a turn of `angle` radians about LOCAL's up (a yaw) */
static void yaw_turn(float angle, float q[4])
{
    q[0] = q[2] = 0.0f;
    q[1] = sinf(angle * 0.5f);
    q[3] = cosf(angle * 0.5f);
}

static int same3(float const *a, float x, float y, float z)
{
    return close_to(a[0], x, 1e-5f) && close_to(a[1], y, 1e-5f) && close_to(a[2], z, 1e-5f);
}

/* the picture on a weapon's own screen (vr_scope.c), through the game's own frustum: a circle in the world is a circle
   on it, `magnification` times as large as it is to the eye, whatever the eyes' back buffer is and the picture's shape */
static void check_scope(short width, short height, float open, float magnification)
{
    struct render_camera camera;
    struct render_frustum frustum;
    real_rectangle2d bounds;
    float size[2], corner;
    short window[2];
    int step;

    vr_scope_picture(open, size, &corner);
    vr_scope_screen_view(width, height, 1024, size, magnification, window, bounds.n);
    CHECK(window[0] > 0 && window[0] <= 640 && window[1] > 0 && window[1] <= 480, "within the screen: %d by %d",
        window[0], window[1]);
    camera_of(&camera, window[0], window[1]);
    render_camera_build_frustum(&camera, &bounds, &frustum, TRUE);
    for (step = 0; step < 16; step++)
    {
        float angle = (float)step * 0.392699f, radius = 0.15f / magnification, x, y, across, up;

        project(&frustum, cosf(angle) * radius * 10, sinf(angle) * radius * 10, -10, &x, &y);
        /* (centimetres on the picture, and the eye before it) */
        across = x * size[0] * 0.5f / VR_SCOPE_EYE;
        up = y * size[1] * 0.5f / VR_SCOPE_EYE;
        CHECK(close_to(across, cosf(angle) * 0.15f, 0.002f) && close_to(up, sinf(angle) * 0.15f, 0.002f),
            "%d by %d, %.1f open, %.0fx: at %.0f degrees the circle is %.4f %.4f, not %.4f %.4f", width, height,
            (double)open, (double)magnification, (double)(angle * 57.29578f), (double)across, (double)up,
            (double)(cosf(angle) * 0.15f), (double)(sinf(angle) * 0.15f));
    }
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    CASE("scope") {
        static short const eyes[][2] = {{1660, 1980}, {1328, 1584}, {2064, 2208}, {1280, 720}, {640, 480}, {3000, 1000}};
        int eye, open;

        for (eye = 0; eye < 6; eye++)
            for (open = 0; open < 3; open++) {
                check_scope(eyes[eye][0], eyes[eye][1], open * 0.5f, 2);
                check_scope(eyes[eye][0], eyes[eye][1], open * 0.5f, 8);
            }
    }
    CASE("bounds") {
        /* a Rift CV1's left eye (roughly), at its recommended size, and a symmetric field */
        struct vr_fov rift = {-0.96f, 0.82f, 0.92f, -0.96f};
        struct vr_fov square = {-0.7853982f, 0.7853982f, 0.7853982f, -0.7853982f};
        real_rectangle2d bounds;
        check_edges(&rift, 1332, 1586);
        check_edges(&rift, 640, 480);
        check_edges(&square, 1000, 1000);
        vr_fov_bounds(&square, 1, bounds.n);
        CHECK(close_to(bounds.x0, -1, 1e-6f) && close_to(bounds.x1, 1, 1e-6f) && close_to(bounds.y0, -1, 1e-6f) &&
            close_to(bounds.y1, 1, 1e-6f), "a square 90-degree field is the game's own bounds");
    }
    CASE("pose") {
        static float const zero[3];
        struct vr_pose pose = {{0, 0, 0}, {0, 0, 0, 1}};
        float position[3], forward[3], up[3], anchor[3] = {10, 20, 30};
        float const half = 0.70710678f;
        vr_pose_view(&pose, zero, anchor, 0, position, forward, up);
        CHECK(same3(position, 10, 20, 30), "at the anchor");
        CHECK(same3(forward, 1, 0, 0) && same3(up, 0, 0, 1), "looking along the world's +x, upright");
        vr_pose_view(&pose, zero, anchor, _pi * 0.5f, position, forward, up);
        CHECK(same3(forward, 0, 1, 0), "a heading a quarter turn left looks along +y");
        /* the head turned a quarter turn left (about LOCAL +y) */
        pose.orientation[1] = half; pose.orientation[3] = half;
        vr_pose_view(&pose, zero, anchor, 0, position, forward, up);
        CHECK(same3(forward, 0, 1, 0) && same3(up, 0, 0, 1), "the head turned left looks along +y");
        /* pitched up a quarter turn (about LOCAL +x) */
        pose.orientation[0] = half; pose.orientation[1] = 0;
        vr_pose_view(&pose, zero, anchor, 0, position, forward, up);
        CHECK(same3(forward, 0, 0, 1) && same3(up, -1, 0, 0), "the head pitched up looks along +z");
        /* rolled 30 degrees to the left (about LOCAL +z, which points back) */
        pose.orientation[0] = 0; pose.orientation[2] = 0.25881905f; pose.orientation[3] = 0.96592583f;
        vr_pose_view(&pose, zero, anchor, 0, position, forward, up);
        CHECK(same3(forward, 1, 0, 0) && same3(up, 0, 0.5f, 0.8660254f), "the roll tilts up toward the left");
        /* offsets: right, up and back in metres; the left eye of a 64 mm IPD */
        pose.orientation[2] = 0; pose.orientation[3] = 1;
        pose.position[0] = 0.1f; pose.position[1] = 0.2f; pose.position[2] = 0.3f;
        vr_pose_view(&pose, zero, anchor, 0, position, forward, up);
        CHECK(same3(position, 10 - 0.3f * VR_UNITS_PER_METRE, 20 - 0.1f * VR_UNITS_PER_METRE,
            30 + 0.2f * VR_UNITS_PER_METRE), "right is -y, up +z, back -x, in world units");
        {
            float origin[3] = {0.1f, 0.2f, 0.3f};
            pose.position[0] = 0.1f - 0.032f;
            vr_pose_view(&pose, origin, anchor, _pi, position, forward, up);
            CHECK(same3(position, 10, 20 - 0.032f * VR_UNITS_PER_METRE, 30),
                "from the origin, the left eye facing -x is on the world's -y side");
            CHECK(same3(forward, -1, 0, 0), "facing -x");
        }
        CHECK(close_to(VR_UNITS_PER_METRE * 3.048f, 1, 1e-6f), "a unit is 10 feet");
    }
    CASE("scale") {
        struct vr_pose pose;
        float zero[3] = {0, 0, 0}, position[3], forward[3], up[3], none = 0.0f;
        memset(&pose, 0, sizeof(pose));
        pose.orientation[3] = 1;
        pose.position[0] = -0.032f; pose.position[2] = -1;
        CHECK(vr_player_metre == VR_UNITS_PER_METRE && vr_world_scale == 1.0f, "the models' metre until set");
        CHECK(!vr_world_scale_set(1.0f) && vr_player_metre == VR_UNITS_PER_METRE, "at 1 nothing changes, to the bit");
        CHECK(vr_world_scale_set(1.25f) && !vr_world_scale_set(1.25f), "told once");
        vr_pose_view(&pose, zero, zero, 0, position, forward, up);
        CHECK(same3(position, VR_UNITS_PER_METRE / 1.25f, 0.032f * VR_UNITS_PER_METRE / 1.25f, 0),
            "a world a quarter larger: the eyes nearer each other in it, a step shorter");
        CHECK(vr_world_scale_set(1.0f) && vr_player_metre == VR_UNITS_PER_METRE, "back at 1, to the bit");
        CHECK(vr_world_scale_set(9.0f) && vr_world_scale == VR_WORLD_SCALE_MOST, "no larger than the most");
        CHECK(vr_world_scale_set(0.0f) && vr_world_scale == VR_WORLD_SCALE_LEAST, "nor smaller than the least");
        CHECK(vr_world_scale_set(none / none) && vr_world_scale == 1.0f, "what is no number is 1");
    }
    CASE("helpers") {
        float a[4] = {0.1f, 0.3f, -0.2f, 0.9273618f}, b[4] = {-0.3f, 0.2f, 0.4f, 0.8426150f}, ab[4];
        float local[3] = {0.3f, -0.2f, -1.5f}, world[3], back[3];
        vr_local_to_world(local, 0.7f, world);
        vr_world_to_local(world, 0.7f, back);
        CHECK(same3(back, local[0], local[1], local[2]), "the world's axes back to LOCAL's (%f %f %f)", (double)back[0],
            (double)back[1], (double)back[2]);
        vr_world_to_local((float[3]){0, 1, 0}, 1.5707963f, back);
        CHECK(same3(back, 0, 0, -1), "a quarter turn left, the world's +y is ahead");
        float v[3] = {0.3f, -0.5f, 0.8f}, step[3], once[3], twice[3];
        float offset[3] = {3, 0, 4}, small[3] = {0.1f, 0, 0};
        float wide[4], left[4] = {-1, 0.5f, -0.8f, 0.9f}, right[4] = {-0.6f, 1.1f, -0.9f, 0.7f};
        float direction[3] = {0, 0, 1}, bad[3] = {0, 1, 0};
        vr_quaternion_multiply(a, b, ab);
        vr_rotate(b, v, step); vr_rotate(a, step, once);
        vr_rotate(ab, v, twice);
        CHECK(same3(twice, once[0], once[1], once[2]), "a*b turns by b, then a");
        CHECK(close_to(vr_wrap_angle(3 * _pi), -_pi, 1e-5f) || close_to(vr_wrap_angle(3 * _pi), _pi, 1e-5f), "3 pi wraps");
        CHECK(close_to(vr_wrap_angle(-0.5f), -0.5f, 1e-6f), "small angles keep");
        CHECK(close_to(vr_wrap_angle(7.0f), 7.0f - 2 * _pi, 1e-5f), "7 wraps");
        CHECK(vr_wrap_angle(NAN) == 0 && vr_wrap_angle(INFINITY) == 0, "not a number is 0");
        CHECK(close_to(vr_yaw_of(direction, 0.25f), 0.25f, 0), "straight up keeps the yaw given");
        CHECK(close_to(vr_yaw_of(bad, 0), _pi * 0.5f, 1e-6f), "+y is a quarter turn");
        CHECK(vr_limit_reach(offset, 0.35f) && close_to(offset[0], 0.21f, 1e-6f) && close_to(offset[2], 0.28f, 1e-6f),
            "held to the reach, its direction kept");
        CHECK(!vr_limit_reach(small, 0.35f) && small[0] == 0.1f, "within the reach is kept");
        vr_bounds_union(left, right, 0.02f, wide);
        CHECK(close_to(wide[0], -1.02f, 1e-6f) && close_to(wide[1], 1.12f, 1e-6f) && close_to(wide[2], -0.92f, 1e-6f) &&
            close_to(wide[3], 0.92f, 1e-6f), "both eyes' fields and a margin");
        bad[2] = INFINITY;
        CHECK(vr_finite(v, 3) && !vr_finite(bad, 3), "infinity is not finite");
        bad[2] = NAN;
        CHECK(!vr_finite(bad, 3), "nor is not a number");
    }
    CASE("axes") {
        /* turns of each kind (each branch of the matrix's quaternion): its axes back into the turn */
        float turns[][4] = {
            {0.1f, 0.3f, -0.2f, 0.9273618f},
            {0.9f, 0.1f, 0.3f, 0.2915476f},
            {0.1f, -0.95f, 0.2f, 0.2f},
            {-0.2f, 0.1f, 0.97f, 0.0948683f},
        };
        size_t index;
        for (index = 0; index < sizeof(turns) / sizeof(turns[0]); index++) {
            float x[3], y[3], z[3], back[4], v[3] = {0.3f, -0.5f, 0.8f}, once[3], again[3], length = 0;
            int axis;
            for (axis = 0; axis < 4; axis++)
                length += turns[index][axis] * turns[index][axis];
            for (axis = 0; axis < 4; axis++)
                turns[index][axis] /= sqrtf(length);
            vr_rotate(turns[index], (float[3]){1, 0, 0}, x);
            vr_rotate(turns[index], (float[3]){0, 1, 0}, y);
            vr_rotate(turns[index], (float[3]){0, 0, 1}, z);
            vr_quaternion_from_axes(x, y, z, back);
            vr_rotate(turns[index], v, once);
            vr_rotate(back, v, again);
            CHECK(same3(again, once[0], once[1], once[2]), "turn %d: its axes turn as it does (%f %f %f)", (int)index,
                (double)again[0], (double)again[1], (double)again[2]);
        }
    }
    CASE("steer") {
        /* the Warthog's limits as its definition has them: 30 degrees left, 30 right */
        float full_right = vr_drive_steer(1.0f, 30.0f, -30.0f, 0);
        CHECK(close_to(full_right, -30.0f * _pi / 180.0f, 1e-6f), "the stick right turns the facing right (%f)",
            (double)full_right);
        CHECK(close_to(vr_drive_steer(-0.5f, 40.0f, -20.0f, 0), 20.0f * _pi / 180.0f, 1e-6f),
            "half left, half the left limit");
        CHECK(close_to(vr_drive_steer(0.5f, 40.0f, -20.0f, 0), -10.0f * _pi / 180.0f, 1e-6f),
            "half right, half the right limit");
        CHECK(close_to(vr_drive_steer(1.0f, 30.0f, -30.0f, 1), -full_right, 1e-6f), "backing, mirrored");
        CHECK(close_to(vr_drive_steer(3.0f, 30.0f, -30.0f, 0), full_right, 1e-6f), "past the stick's end, the limit");
        CHECK(vr_drive_steer(0.0f, 30.0f, -30.0f, 0) == 0.0f, "still, straight");
        CHECK(vr_drive_steer(NAN, 30.0f, -30.0f, 0) == 0.0f && vr_drive_steer(1.0f, 30.0f, INFINITY, 0) == 0.0f,
            "not a number, straight");
    }
    CASE("heading") {
        /* a hull that leans and pitches, its driver aiming up and down: the game's own measure (vehicles.c) is the steering */
        int lean, aim, way;

        for (lean = -3; lean <= 3; lean++) {
            for (aim = -2; aim <= 2; aim++) {
                for (way = -2; way <= 2; way++) {
                    float roll = lean * 0.1f, nose = 0.15f, pitch = aim * 0.25f, steer = way * 0.35f, yaw = 2.0f, heading;
                    float forward[3] = {cosf(yaw) * cosf(nose), sinf(yaw) * cosf(nose), sinf(nose)};
                    float left[3] = {-sinf(yaw), cosf(yaw), 0.0f}, up[3], facing[3], across[3];
                    float over[3] = {-cosf(yaw) * sinf(nose), -sinf(yaw) * sinf(nose), cosf(nose)};
                    int axis;

                    for (axis = 0; axis < 3; axis++) {
                        up[axis] = over[axis] * cosf(roll) + left[axis] * sinf(roll);
                        across[axis] = left[axis] * cosf(roll) - over[axis] * sinf(roll);
                    }
                    heading = vr_drive_heading(forward, up, steer, pitch);
                    facing[0] = cosf(heading) * cosf(pitch);
                    facing[1] = sinf(heading) * cosf(pitch);
                    facing[2] = sinf(pitch);
                    CHECK(close_to(atan2f(across[0] * facing[0] + across[1] * facing[1] + across[2] * facing[2],
                        forward[0] * facing[0] + forward[1] * facing[1] + forward[2] * facing[2]), steer, 1e-4f),
                        "leaning %d, aiming %d, steered %d: as much (%f)", lean, aim, way, (double)heading);
                }
            }
        }
        {
            float forward[3] = {1, 0, 0}, up[3] = {0, 1, 0};

            CHECK(close_to(vr_drive_heading(forward, up, 0.2f, 0.5f), 0.2f, 0.8f), "on its side, near its forward");
        }
    }
    CASE("throw") {
        float velocity[3] = { 0.0f, 0.0f, -4.0f }, down[3] = { 0.0f, -5.0f, 0.0f }, none[3] = { 0.0f, 0.0f, 0.0f };
        float facing[3] = { 0.6f, -0.8f, 0.5f }, steep[3] = { 0.006f, -0.008f, -1.0f };

        /* a level throw rises 10 degrees, as fast; one straight down goes straight down; none is none */
        vr_throw_lift(velocity);
        CHECK(fabs(atan2(velocity[1], -velocity[2]) * 180.0 / 3.14159265 - 10.0) < 0.1 && fabsf(velocity[0]) < 1e-6f,
            "raised 10 degrees (%f, %f, %f)", velocity[0], velocity[1], velocity[2]);
        CHECK(fabs(sqrt(velocity[1] * velocity[1] + velocity[2] * velocity[2]) - 4.0) < 1e-4, "as fast");
        vr_throw_lift(down);
        CHECK(fabsf(down[1] + 5.0f) < 1e-5f && down[0] == 0.0f && down[2] == 0.0f, "straight down stays");
        vr_throw_lift(none);
        CHECK(none[0] == 0.0f && none[1] == 0.0f && none[2] == 0.0f, "no throw, none");
        /* a facing within the game's limits stays; a steeper one is brought to them, its heading kept */
        vr_facing_limit(facing);
        CHECK(facing[0] == 0.6f && facing[1] == -0.8f && facing[2] == 0.5f, "a facing within the limits stays");
        vr_facing_limit(steep);
        {
            double pitch = atan2(steep[2], sqrt(steep[0] * steep[0] + steep[1] * steep[1])) * 180.0 / 3.14159265;

            CHECK(pitch > -85.5 && pitch < -85.0 && steep[0] == 0.006f && steep[1] == -0.008f,
                "no steeper than the game's (%f)", pitch);
        }
        return 0;
    }
    CASE("elbow") {
        /* the right arm of the first-person model: 0.312 and 0.332 m */
        float shoulder[3] = {0.19f, -0.22f, 0.1f}, wrist[3] = {0.25f, -0.45f, -0.4f}, bend[3] = {0.6f, -1, 0};
        float elbow[3], start[3], upper, lower, side;
        int moved;

        memcpy(start, shoulder, sizeof(start));
        moved = vr_arm_elbow(shoulder, wrist, 0.312f, 0.332f, bend, elbow);
        upper = sqrtf((elbow[0] - shoulder[0]) * (elbow[0] - shoulder[0]) + (elbow[1] - shoulder[1]) *
            (elbow[1] - shoulder[1]) + (elbow[2] - shoulder[2]) * (elbow[2] - shoulder[2]));
        lower = sqrtf((wrist[0] - elbow[0]) * (wrist[0] - elbow[0]) + (wrist[1] - elbow[1]) * (wrist[1] - elbow[1]) +
            (wrist[2] - elbow[2]) * (wrist[2] - elbow[2]));
        CHECK(moved == 0 && same3(shoulder, start[0], start[1], start[2]), "a wrist in reach: the shoulder stays");
        CHECK(close_to(upper, 0.312f, 1e-4f) && close_to(lower, 0.332f, 1e-4f), "the bones keep their lengths (%f %f)",
            (double)upper, (double)lower);
        /* (the elbow on the bend's side of the shoulder-wrist line) */
        {
            float along[3] = {wrist[0] - shoulder[0], wrist[1] - shoulder[1], wrist[2] - shoulder[2]};
            float to_elbow[3] = {elbow[0] - shoulder[0], elbow[1] - shoulder[1], elbow[2] - shoulder[2]};
            float length = sqrtf(along[0] * along[0] + along[1] * along[1] + along[2] * along[2]), t;
            int axis;
            t = (to_elbow[0] * along[0] + to_elbow[1] * along[1] + to_elbow[2] * along[2]) / (length * length);
            side = 0;
            for (axis = 0; axis < 3; axis++)
                side += (to_elbow[axis] - along[axis] * t) * bend[axis];
            CHECK(side > 0.05f, "bent toward the bend (%f)", (double)side);
        }
        /* a wrist out of reach: the shoulder follows it, the arm near straight */
        {
            float far_wrist[3] = {0.19f, -0.22f, -1.2f};
            memcpy(shoulder, start, sizeof(shoulder));
            moved = vr_arm_elbow(shoulder, far_wrist, 0.312f, 0.332f, bend, elbow);
            CHECK(moved == 1, "out of reach: the shoulder moves");
            CHECK(close_to(shoulder[2], -1.2f + 0.644f * 0.999f, 1e-4f) && close_to(shoulder[0], 0.19f, 1e-5f),
                "toward the wrist, by the arm's length (%f)", (double)shoulder[2]);
            CHECK(close_to(elbow[2], shoulder[2] - 0.312f, 2e-2f), "the arm near straight (%f)", (double)elbow[2]);
        }
        /* a wrist at the shoulder: pushed out to the folded length */
        {
            float same[3] = {0, 0, 0};
            float origin[3] = {0, 0, 0};
            moved = vr_arm_elbow(origin, same, 0.312f, 0.332f, bend, elbow);
            CHECK(moved == 1 && vr_finite(elbow, 3), "folded: the shoulder moves, the elbow is a place");
        }
        CHECK(vr_arm_elbow(shoulder, wrist, 0.0f, 0.332f, bend, elbow) == -1, "no bone, no arm");
        CHECK(vr_arm_elbow(shoulder, wrist, NAN, 0.332f, bend, elbow) == -1, "not a number, no arm");
        /* bent straight along the arm: still an elbow off the line */
        {
            float along_bend[3] = {0, 0, -1}, straight_wrist[3] = {0, 0, -0.5f}, origin[3] = {0, 0, 0};
            moved = vr_arm_elbow(origin, straight_wrist, 0.312f, 0.332f, along_bend, elbow);
            CHECK(moved == 0 && vr_finite(elbow, 3) && (fabsf(elbow[0]) > 0.05f || fabsf(elbow[1]) > 0.05f),
                "a bend along the line: off it all the same");
        }
    }
    CASE("twist") {
        float axis[3] = {0, 0, 1}, turn[4], about_z[4] = {0, 0, sinf(0.4f), cosf(0.4f)};
        float about_x[4] = {sinf(0.3f), 0, 0, cosf(0.3f)};
        CHECK(close_to(vr_twist_about(about_z, axis), 0.8f, 1e-5f), "about the axis: all twist");
        CHECK(close_to(vr_twist_about(about_x, axis), 0.0f, 1e-6f), "across it: none");
        vr_quaternion_multiply(about_x, about_z, turn);
        CHECK(close_to(vr_twist_about(turn, axis), 0.8f, 0.05f), "a swing then a twist: the twist (%f)",
            (double)vr_twist_about(turn, axis));
        {
            float negated[4] = {-about_z[0], -about_z[1], -about_z[2], -about_z[3]};
            CHECK(close_to(vr_twist_about(negated, axis), 0.8f, 1e-5f), "the same turn written negated");
        }
        {
            float back[4] = {0, 0, -sinf(0.4f), cosf(0.4f)};
            CHECK(close_to(vr_twist_about(back, axis), -0.8f, 1e-5f), "the other way, negative");
        }
    }
    CASE("between") {
        float from[3] = {0.36f, 0.48f, -0.8f}, to[3] = {0, 0, -1}, turn[4], turned[3];
        float pairs[][2][3] = {
            {{0.36f, 0.48f, -0.8f}, {0, 0, -1}},
            {{0, 0, -1}, {0.6f, 0, -0.8f}},
            {{1, 0, 0}, {0, 1, 0}},
            {{0, 0, -1}, {0, 0, 1}},
            {{1, 0, 0}, {-1, 0, 0}},
            {{0.6f, 0.8f, 0}, {-0.6f, -0.8f, 0}},
        };
        size_t index;
        for (index = 0; index < sizeof(pairs) / sizeof(pairs[0]); index++) {
            vr_quaternion_between(pairs[index][0], pairs[index][1], turn);
            vr_rotate(turn, pairs[index][0], turned);
            CHECK(same3(turned, pairs[index][1][0], pairs[index][1][1], pairs[index][1][2]),
                "pair %d: turned onto the other (%f %f %f)", (int)index, (double)turned[0], (double)turned[1],
                (double)turned[2]);
            CHECK(close_to(turn[0] * turn[0] + turn[1] * turn[1] + turn[2] * turn[2] + turn[3] * turn[3], 1, 1e-5f),
                "pair %d: of length 1", (int)index);
        }
        /* the shortest turn: about the axis across both, so a direction
        across them both is kept */
        vr_quaternion_between(from, to, turn);
        {
            float across[3] = {from[1] * to[2] - from[2] * to[1], from[2] * to[0] - from[0] * to[2],
                from[0] * to[1] - from[1] * to[0]}, kept[3];
            vr_rotate(turn, across, kept);
            CHECK(same3(kept, across[0], across[1], across[2]), "the axis across both is kept");
        }
        vr_quaternion_between(to, to, turn);
        CHECK(close_to(turn[3], 1, 1e-6f), "no turn from a direction to itself");
    }
    CASE("steady") {
        /* a pistol held with both hands: its aim steadied against the hands' tremor, not lagging a quick swing */
        struct vr_steady state;
        float q[4], r[4], out[4], degree = 3.14159265f / 180.0f, seconds = 1.0f / 90.0f, largest = 0.0f, lag;
        int frame;
        yaw_turn(0.0f, q);
        yaw_turn(20.0f * degree, r);
        vr_quaternion_toward(q, r, 0.5f, out);
        yaw_turn(10.0f * degree, q);
        CHECK(vr_quaternion_angle(out, q) < 1e-4f, "halfway between 0 and 20 degrees is 10");
        r[0] = -r[0]; r[1] = -r[1]; r[2] = -r[2]; r[3] = -r[3];
        yaw_turn(0.0f, q);
        vr_quaternion_toward(q, r, 0.5f, out);
        yaw_turn(10.0f * degree, q);
        CHECK(vr_quaternion_angle(out, q) < 1e-4f, "the shorter way round, whichever sign the turn has");
        yaw_turn(30.0f * degree, r);
        CHECK(close_to(vr_quaternion_angle(q, r), 20.0f * degree, 1e-4f), "the angle between two turns");
        /* starting, the turn itself; held still, still it */
        memset(&state, 0, sizeof(state));
        yaw_turn(5.0f * degree, q);
        vr_steady(&state, q, seconds, out);
        CHECK(state.valid && vr_quaternion_angle(out, q) < 1e-6f, "started: the turn given");
        for (frame = 0; frame < 90; frame++)
            vr_steady(&state, q, seconds, out);
        CHECK(vr_quaternion_angle(out, q) < 1e-5f, "held still, still");
        /* a tremor of half a degree each way at the headset's rate: much less of it is left */
        for (frame = 0; frame < 180; frame++)
        {
            yaw_turn((5.0f + (frame & 1 ? 0.5f : -0.5f)) * degree, r);
            vr_steady(&state, r, seconds, out);
            if (frame >= 90 && vr_quaternion_angle(out, q) > largest)
                largest = vr_quaternion_angle(out, q);
        }
        CHECK(largest < 0.1f * degree, "the tremor steadied (%f degrees left of 0.5)", (double)(largest / degree));
        /* a step of 10 degrees: part of the way at once, all of it within a second */
        yaw_turn(15.0f * degree, r);
        vr_steady(&state, r, seconds, out);
        CHECK(vr_quaternion_angle(out, r) < 9.9f * degree && vr_quaternion_angle(out, q) > 0.5f * degree,
            "a step: part of the way at once");
        for (frame = 0; frame < 90; frame++)
            vr_steady(&state, r, seconds, out);
        CHECK(vr_quaternion_angle(out, r) < 0.1f * degree, "all of it within a second");
        /* a quick swing, 3 radians a second: it lags little */
        for (frame = 0; frame < 45; frame++)
        {
            yaw_turn(15.0f * degree + 3.0f * seconds * (float)(frame + 1), r);
            vr_steady(&state, r, seconds, out);
        }
        lag = vr_quaternion_angle(out, r);
        CHECK(lag < 0.15f, "a quick swing lags little (%f degrees)", (double)(lag / degree));
        /* not a number: started over, then the turn given */
        r[0] = NAN;
        vr_steady(&state, r, seconds, out);
        CHECK(!state.valid, "not a number: started over");
        vr_steady(&state, q, seconds, out);
        CHECK(state.valid && vr_quaternion_angle(out, q) < 1e-6f, "then the turn given");
    }
    CASE("upright") {
        /* a cloud in the world (OpenXR's axes: +y up), seen by heads turned every way */
        static float const clouds[][3] = {{0, 0, -4}, {3, 1, -2}, {-5, -2, 1}, {0.3f, 1.5f, -0.9f}, {2, -1.4f, 0.1f}};
        static float const sky[3] = {0, 1, 0}, ahead[3] = {0, 0, -2};
        float right[3], up[3], away;
        int cloud, turn, axis;

        vr_upright_axes(ahead, sky, right, up);
        CHECK(same3(right, 1, 0, 0) && same3(up, 0, 1, 0), "a level head: the view's own axes");
        for (cloud = 0; cloud < 5; cloud++)
            for (turn = 0; turn < 200; turn++) {
                float yaw = turn * 0.7f, pitch = sinf(turn * 1.3f) * 1.2f, roll = sinf(turn * 2.1f) * 1.4f;
                float y[4] = {0, sinf(yaw / 2), 0, cosf(yaw / 2)}, x[4] = {sinf(pitch / 2), 0, 0, cosf(pitch / 2)};
                float z[4] = {0, 0, sinf(roll / 2), cosf(roll / 2)}, q[4], head[4], back[4], at[3], top[3], r[3], u[3];

                vr_quaternion_multiply(y, x, q);
                vr_quaternion_multiply(q, z, head);
                for (axis = 0; axis < 4; axis++)
                    back[axis] = axis == 3 ? head[axis] : -head[axis];
                vr_rotate(back, clouds[cloud], at);
                vr_rotate(back, sky, top);
                vr_upright_axes(at, top, right, up);
                vr_rotate(head, right, r);
                vr_rotate(head, up, u);
                away = sqrtf(clouds[cloud][0] * clouds[cloud][0] + clouds[cloud][2] * clouds[cloud][2]);
                CHECK(fabsf(r[1]) < 1e-4f, "it stands upright whatever the head's tilt (%f)", (double)r[1]);
                CHECK(same3(r, -clouds[cloud][2] / away, 0, clouds[cloud][0] / away), "the same way for every head");
                CHECK(fabsf(u[0] * clouds[cloud][0] + u[1] * clouds[cloud][1] + u[2] * clouds[cloud][2]) < 1e-3f,
                    "it faces the eye");
                CHECK(u[1] > 0, "its top is up");
            }
        /* straight above and below, and at the eye: axes all the same, no numbers lost */
        for (turn = 0; turn < 3; turn++) {
            float at[3] = {0, turn == 0 ? 3.0f : turn == 1 ? -3.0f : 0, 0};

            vr_upright_axes(at, sky, right, up);
            CHECK(close_to(right[0] * right[0] + right[1] * right[1] + right[2] * right[2], 1, 1e-4f) &&
                close_to(up[0] * up[0] + up[1] * up[1] + up[2] * up[2], 1, 1e-4f), "axes even where nothing stands");
        }
        {
            /* the head thrown back at a cloud overhead: along the view's up */
            static float const at[3] = {0.15f, 0, -3}, top[3] = {0, 0, -1};

            vr_upright_axes(at, top, right, up);
            CHECK(right[0] > 0.99f && up[1] > 0.99f, "overhead: along the view's up (%f, %f)", (double)right[0], (double)up[1]);
        }
    }
    return 0;
}
