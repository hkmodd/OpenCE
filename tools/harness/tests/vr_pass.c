/* the weapon as it passes from one hand to the other (port/linux/src/vr_pass.c): it stays where it is in the frame it
   does, goes with the hand that holds it from there on, and settles in it */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

#define PERIOD (1.0f / 90.0f)
#define LEFT 0
#define RIGHT 1

static struct vr_pass pass;
static struct vr_pass_frame now;

static float apart(float const a[3], float const b[3])
{
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

static void turned(float yaw, float pitch, float out[4])
{
    float about_y[4] = {0.0f, sinf(yaw * 0.5f), 0.0f, cosf(yaw * 0.5f)}, about_x[4] = {sinf(pitch * 0.5f), 0.0f, 0.0f, cosf(pitch * 0.5f)};

    vr_quaternion_multiply(about_y, about_x, out);
}

static void step(void)
{
    now.frame++;
    vr_pass_update(&pass, &now);
}

/* a rifle in the right hand, the left on its fore-end 38 cm ahead, its palm 3 cm off its place and turned */
static void begin(void)
{
    memset(&pass, 0, sizeof(pass));
    memset(&now, 0, sizeof(now));
    now.frame = 7;
    now.seconds = PERIOD;
    now.weapon = 5;
    now.hand = RIGHT;
    now.places[RIGHT][0] = 0.2f;
    now.places[RIGHT][1] = -0.3f;
    now.places[RIGHT][2] = -0.2f;
    now.places[LEFT][0] = 0.17f;
    now.places[LEFT][1] = -0.28f;
    now.places[LEFT][2] = -0.58f;
    now.fore_end[1] = 0.02f;
    now.fore_end[2] = -0.38f;
    turned(0.1f, 0.05f, now.aim);
    turned(0.1f, 0.0f, now.pointings[RIGHT]);
    turned(-0.4f, 0.6f, now.pointings[LEFT]);
    step();
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    float grip[3], aim[4], end[3], fastest = 0.0f, was[3];
    int frame, axis;

    begin();
    memcpy(grip, pass.grip, sizeof(grip));
    memcpy(aim, pass.aim, sizeof(aim));
    CHECK(apart(grip, now.places[RIGHT]) == 0.0f && vr_quaternion_angle(aim, now.aim) < 1e-3f, "in the hand, as it points");
    now.hand = LEFT;
    CASE("fore") {
        now.fore = 1;
        CHECK(!vr_pass_changes(&pass, &now), "not in the same frame");
        step();
        CHECK(apart(grip, pass.grip) < 0.003f && vr_quaternion_angle(aim, pass.aim) < 1e-3f,
            "where it was (%f m, %f)", apart(grip, pass.grip), vr_quaternion_angle(aim, pass.aim));
        for (frame = 0; frame < 60; frame++)
        {
            memcpy(was, pass.grip, sizeof(was));
            step();
            fastest = fmaxf(fastest, apart(was, pass.grip));
        }
        CHECK(fastest < 0.006f, "eased (%f)", fastest);
        CHECK(vr_quaternion_angle(aim, pass.aim) < 1e-3f, "as it pointed");
        vr_rotate(pass.aim, now.fore_end, end);
        for (axis = 0; axis < 3; axis++)
            end[axis] += pass.grip[axis];
        CHECK(apart(end, now.places[LEFT]) < 1e-4f, "its fore-end in the palm (%f)", apart(end, now.places[LEFT]));
        /* the hand turns 40 degrees to the left: so does the weapon, about it; the other's moves are nothing to it */
        turned(-0.4f + 0.7f, 0.6f, now.pointings[LEFT]);
        now.places[RIGHT][1] = 0.4f;
        step();
        CHECK(fabsf(vr_quaternion_angle(aim, pass.aim) - 0.7f) < 1e-3f, "turned with the hand (%f)",
            vr_quaternion_angle(aim, pass.aim));
        vr_rotate(pass.aim, now.fore_end, end);
        for (axis = 0; axis < 3; axis++)
            end[axis] += pass.grip[axis];
        CHECK(apart(end, now.places[LEFT]) < 1e-4f, "about it");
        /* taken again by the handle, 6 cm off it, as that hand points */
        memcpy(grip, pass.grip, sizeof(grip));
        memcpy(aim, pass.aim, sizeof(aim));
        memcpy(now.places[RIGHT], pass.grip, sizeof(grip));
        now.places[RIGHT][1] -= 0.06f;
        step();
        memcpy(grip, pass.grip, sizeof(grip));
        now.hand = RIGHT;
        now.fore = 0;
        step();
        CHECK(apart(grip, pass.grip) < 0.003f && vr_quaternion_angle(aim, pass.aim) < 0.01f, "no jump back (%f m, %f)",
            apart(grip, pass.grip), vr_quaternion_angle(aim, pass.aim));
        for (frame = 0; frame < 60; frame++)
            step();
        CHECK(apart(pass.grip, now.places[RIGHT]) < 1e-5f && vr_quaternion_angle(now.aim, pass.aim) < 1e-3f, "in the hand");
    } else CASE("handle") {
        /* the other hand takes it by the handle: it settles there; its handle is elsewhere in a left palm */
        now.moved[0] = 0.02f;
        step();
        CHECK(fabsf(pass.grip[0] - grip[0] - 0.02f) < 0.004f && fabsf(pass.grip[2] - grip[2]) < 0.006f,
            "the model where it was (%f, %f)", pass.grip[0] - grip[0], pass.grip[2] - grip[2]);
        now.moved[0] = 0.0f;
        for (frame = 0; frame < 60; frame++)
            step();
        CHECK(apart(pass.grip, now.places[LEFT]) < 1e-5f && vr_quaternion_angle(now.aim, pass.aim) < 1e-3f, "in the hand");
    } else CASE("moves") {
        /* the hands move as it changes: it moves as the hand that takes it does */
        now.fore = 1;
        now.places[LEFT][0] += 0.02f;
        now.places[RIGHT][0] += 0.3f;
        step();
        CHECK(fabsf(pass.grip[0] - grip[0] - 0.02f) < 0.003f, "with that hand (%f)", pass.grip[0] - grip[0]);
    } else CASE("other") {
        /* another weapon, or one not drawn a while: in the hand at once */
        now.weapon = 6;
        step();
        CHECK(apart(pass.grip, now.places[LEFT]) == 0.0f, "another weapon");
        now.hand = RIGHT;
        now.frame += 5;
        step();
        CHECK(apart(pass.grip, now.places[RIGHT]) == 0.0f, "after a break");
    } else return 2;
    return 0;
}
