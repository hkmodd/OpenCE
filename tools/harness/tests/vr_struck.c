/* the hand that feels a blow: the one on its side of the head (port/linux/game/vr_view.c, vr_struck_hands) */
#include "harness.h"
#include <math.h>
#include <string.h>

#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
enum { VR_HAND_LEFT = 0, VR_HAND_RIGHT, VR_HAND_COUNT };
struct render_camera { real_point3d position; real_vector3d forward, up; };

static void cross_product3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *out)
{ real_vector3d r; r.i = a->j * b->k - a->k * b->j; r.j = a->k * b->i - a->i * b->k; r.k = a->i * b->j - a->j * b->i; *out = r; }
static real dot_product3d(real_vector3d const *a, real_vector3d const *b) { return a->i * b->i + a->j * b->j + a->k * b->k; }
static void vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *out)
{ out->i = b->x - a->x; out->j = b->y - a->y; out->k = b->z - a->z; }
static real normalize3d(real_vector3d *v)
{ real l = (real)sqrt(dot_product3d(v, v)); if (l > 0.0f) { v->i /= l; v->j /= l; v->k /= l; } return l; }

#include "under_test.inc"

/* the game's axes: x ahead, y to the left, z up; the head at (10, 5, 1), turned `yaw` degrees to the left */
static void felt(float yaw, float to_left, float distance, real out[2])
{
    struct render_camera head;
    real_point3d from;
    float turn = yaw * 0.0174533f, way = (yaw + to_left) * 0.0174533f;

    memset(&head, 0, sizeof(head));
    head.position.x = 10.0f; head.position.y = 5.0f; head.position.z = 1.0f;
    head.forward.i = (real)cos(turn); head.forward.j = (real)sin(turn);
    head.up.k = 1.0f;
    from.x = 10.0f + distance * (real)cos(way); from.y = 5.0f + distance * (real)sin(way); from.z = 1.0f;
    vr_struck_hands(&head, &from, out);
}

int main(int argc, char **argv)
{
    char const *name = argc > 1 ? argv[1] : "";
    real out[2], more[2];
    int yaw;

    if (!strcmp(name, "side"))
    {
        for (yaw = 0; yaw < 360; yaw += 45)
        {
            felt((float)yaw, 90.0f, 8.0f, out);
            CHECK(out[VR_HAND_LEFT] > 0.99f && out[VR_HAND_RIGHT] == 0.0f, "from the left, facing %d (%.2f %.2f)", yaw, out[0], out[1]);
            felt((float)yaw, -90.0f, 8.0f, out);
            CHECK(out[VR_HAND_RIGHT] > 0.99f && out[VR_HAND_LEFT] == 0.0f, "from the right, facing %d", yaw);
        }
        felt(0.0f, 30.0f, 8.0f, out);
        felt(0.0f, 45.0f, 0.5f, more);
        CHECK(out[0] > 0.7f && more[0] > out[0], "the more the further aside, near or far (%.2f %.2f)", out[0], more[0]);
        felt(0.0f, 135.0f, 8.0f, out);
        CHECK(out[0] > 0.7f, "from behind to the left too");
    }
    else if (!strcmp(name, "ahead"))
    {
        felt(0.0f, 15.0f, 8.0f, out);
        CHECK(out[0] == 0.0f && out[1] == 0.0f, "from ahead");
        felt(0.0f, 172.0f, 8.0f, out);
        CHECK(out[0] == 0.0f && out[1] == 0.0f, "from behind");
        out[0] = out[1] = 9.0f;
        felt(0.0f, 0.0f, 0.0f, out);
        CHECK(out[0] == 0.0f && out[1] == 0.0f, "from the head itself");
    }
    else
    {
        CHECK(0, "no such case");
    }
    return 0;
}
