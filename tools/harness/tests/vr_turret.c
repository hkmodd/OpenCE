/* a mounted gun in its gunner's hands (port/linux/game/vr_turret.c), all of it */
#include "harness.h"
#include <math.h>
#include "under_test.inc"

#define SECONDS (1.0f / 90.0f)
#define DEGREES 0.0174532925f
#define LEFT 0
#define RIGHT 1

static struct vr_turret turret;
static struct vr_turret_controls controls;
static struct vr_turret_result result;
static float gone; /* the view's turn so far, in degrees */

static int near_to(float a, float b, float within)
{
    return fabsf(a - b) <= within;
}

static void step(void)
{
    vr_turret_update(&turret, &controls, &result);
    gone += result.turn / DEGREES;
}

static void steps(int count)
{
    while (count-- > 0)
        step();
}

/* a hand where its handle goes with the gun turned `degrees` to the left, its controller turned so too */
static void hand_at(int hand, float degrees)
{
    struct vr_turret_hand *state = &controls.hand[hand];
    float cosine = cosf(degrees * DEGREES), sine = sinf(degrees * DEGREES);

    state->place[0] = 0.40f + state->handle[0] * cosine - state->handle[1] * sine;
    state->place[1] = 0.10f + state->handle[0] * sine + state->handle[1] * cosine;
    state->place[2] = 1.20f;
    state->ahead[0] = cosine;
    state->ahead[1] = sine;
    state->ahead[2] = 0.0f;
}

static void both_at(float degrees)
{
    hand_at(LEFT, degrees);
    hand_at(RIGHT, degrees);
}

/* a Warthog's: its handles 37 cm apart, behind its mount */
static void start(void)
{
    int hand;

    memset(&turret, 0, sizeof(turret));
    memset(&controls, 0, sizeof(controls));
    gone = 0.0f;
    controls.most = 150.0f * DEGREES;
    controls.seconds = SECONDS;
    for (hand = 0; hand < VR_TURRET_HANDS; hand++)
    {
        controls.hand[hand].tracked = 1;
        controls.hand[hand].handle[0] = -0.36f;
        controls.hand[hand].handle[1] = hand == LEFT ? 0.185f : -0.185f;
    }
    both_at(0.0f);
    step();
}

static void grab(void)
{
    controls.hand[LEFT].pressed = controls.hand[RIGHT].pressed = 1;
    step();
}

static float yaw(void)
{
    return turret.yaw / DEGREES;
}

static float pitch(void)
{
    return turret.pitch / DEGREES;
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";

    CASE("take") {
        start();
        steps(20);
        both_at(20.0f);
        steps(20);
        CHECK(!result.held && yaw() == 0.0f && gone == 0.0f, "beside the handles with the grips open: nothing");
        controls.hand[RIGHT].pressed = 1;
        step();
        CHECK(result.took == 1 << RIGHT && result.held == 1 << RIGHT, "the grip takes hold");
        CHECK(result.haptic[RIGHT] > 0.3f && result.haptic[LEFT] == 0.0f, "felt in that hand");
        CHECK(near_to(yaw(), 0.0f, 0.001f) && near_to(pitch(), 0.0f, 0.001f), "taken anywhere, it stays (%f)", yaw());
        start();
        controls.hand[RIGHT].distance = 0.4f;
        controls.hand[RIGHT].pressed = 1;
        steps(5);
        CHECK(!result.held, "out of reach");
        controls.hand[RIGHT].distance = 0.1f;
        step();
        CHECK(result.held, "reached soon after");
        start();
        controls.hand[RIGHT].distance = 0.4f;
        controls.hand[RIGHT].pressed = 1;
        steps(60);
        controls.hand[RIGHT].distance = 0.1f;
        steps(5);
        CHECK(!result.held, "a fist closed long before does not");
        return 0;
    }
    CASE("turn") {
        /* one to one, and within a few degrees the view is still */
        float degrees;

        start();
        grab();
        for (degrees = 0.0f; degrees < 6.0f; degrees += 0.5f)
        {
            both_at(degrees);
            step();
            CHECK(near_to(yaw(), degrees, 0.01f), "the gun is the hands' %f (%f)", degrees, yaw());
        }
        steps(90);
        CHECK(gone == 0.0f, "the view still (%f)", gone);
        both_at(-35.0f);
        step();
        CHECK(near_to(yaw(), -35.0f, 0.01f), "to the right (%f)", yaw());
        /* the handles as a motorcycle's: the right back and the left ahead, or both to the left, turn it to the right */
        both_at(0.0f);
        controls.hand[RIGHT].place[0] -= 0.04f;
        controls.hand[LEFT].place[0] += 0.04f;
        step();
        CHECK(yaw() < -2.0f, "the right hand drawn back: to the right (%f)", yaw());
        both_at(0.0f);
        controls.hand[RIGHT].place[1] += 0.06f;
        controls.hand[LEFT].place[1] += 0.06f;
        step();
        CHECK(yaw() < -4.0f, "both to the left: to the right (%f)", yaw());
        /* the controllers alone, turned in place */
        both_at(0.0f);
        controls.hand[RIGHT].ahead[0] = controls.hand[LEFT].ahead[0] = cosf(-40.0f * DEGREES);
        controls.hand[RIGHT].ahead[1] = controls.hand[LEFT].ahead[1] = sinf(-40.0f * DEGREES);
        step();
        CHECK(yaw() < -3.0f && yaw() > -20.0f, "the wrists turned to the right: some (%f)", yaw());
        return 0;
    }
    CASE("endless") {
        /* held turned the view goes round after the gun, all the way and again; brought back it stops */
        float last = 0.0f, most = 0.0f;
        int index;

        start();
        grab();
        both_at(-25.0f);
        for (index = 0; index < 900; index++)
        {
            step();
            CHECK(result.turn <= 0.0f && fabsf(result.turn - last) < 0.35f * DEGREES, "no step (%f to %f)", last, result.turn);
            last = result.turn;
        }
        CHECK(gone < -540.0f, "round and round to the right (%f)", gone);
        CHECK(near_to(yaw(), -25.0f, 0.01f), "the gun as the hands hold it (%f)", yaw());
        both_at(0.0f);
        steps(60);
        gone = 0.0f;
        steps(90);
        CHECK(near_to(gone, 0.0f, 0.1f), "stopped (%f)", gone);
        both_at(12.0f);
        steps(60);
        most = result.turn;
        both_at(40.0f);
        steps(60);
        CHECK(most > 0.0f && result.turn > 3.0f * most, "the further the faster (%f, %f)", most, result.turn);
        CHECK(near_to(result.turn / SECONDS / DEGREES, 150.0f, 1.0f), "no faster than it goes (%f)",
            result.turn / SECONDS / DEGREES);
        return 0;
    }
    CASE("tip") {
        /* handles raised, the barrels sink */
        start();
        grab();
        controls.hand[LEFT].place[2] += 0.10f;
        controls.hand[RIGHT].place[2] += 0.10f;
        step();
        CHECK(near_to(turret.pitch, -0.2f, 0.001f) && near_to(yaw(), 0.0f, 0.01f), "raised: down (%f)", pitch());
        both_at(0.0f);
        controls.hand[LEFT].place[2] -= 0.10f;
        controls.hand[RIGHT].place[2] -= 0.10f;
        step();
        CHECK(near_to(turret.pitch, 0.2f, 0.001f), "lowered: up (%f)", pitch());
        both_at(0.0f);
        controls.hand[LEFT].ahead[0] = controls.hand[RIGHT].ahead[0] = cosf(30.0f * DEGREES);
        controls.hand[LEFT].ahead[2] = controls.hand[RIGHT].ahead[2] = sinf(30.0f * DEGREES);
        step();
        CHECK(near_to(turret.pitch, -0.3f, 0.001f), "both controllers pointed up: down (%f)", pitch());
        both_at(0.0f);
        controls.hand[LEFT].place[2] += 0.10f;
        controls.hand[RIGHT].place[2] -= 0.10f;
        step();
        CHECK(near_to(pitch(), 0.0f, 0.01f), "one up and one down: level (%f)", pitch());
        both_at(0.0f);
        controls.hand[LEFT].place[2] += 2.0f;
        controls.hand[RIGHT].place[2] += 2.0f;
        step();
        CHECK(pitch() > -61.0f, "no further than it goes (%f)", pitch());
        return 0;
    }
    CASE("join") {
        /* a hand that joins or leaves never moves the gun, and each goes on from there */
        start();
        controls.hand[RIGHT].pressed = 1;
        step();
        hand_at(RIGHT, 5.0f);
        controls.hand[RIGHT].place[2] += 0.05f;
        step();
        CHECK(near_to(yaw(), 5.0f, 0.01f) && near_to(turret.pitch, -0.1f, 0.001f), "one hand aims it (%f %f)", yaw(), pitch());
        controls.hand[LEFT].place[0] += 0.06f;
        controls.hand[LEFT].place[2] -= 0.08f;
        controls.hand[LEFT].pressed = 1;
        step();
        CHECK(result.held == 3 && near_to(yaw(), 5.0f, 0.01f) && near_to(turret.pitch, -0.1f, 0.001f),
            "the other joins: it stays (%f %f)", yaw(), pitch());
        controls.hand[RIGHT].pressed = 0;
        step();
        CHECK(result.held == 1 << LEFT && near_to(yaw(), 5.0f, 0.01f) && near_to(turret.pitch, -0.1f, 0.001f),
            "and goes: it stays (%f %f)", yaw(), pitch());
        controls.hand[LEFT].place[2] += 0.05f;
        step();
        CHECK(near_to(turret.pitch, -0.2f, 0.001f), "the one left goes on (%f)", pitch());
        return 0;
    }
    CASE("keep") {
        /* only the grip lets go */
        start();
        grab();
        controls.hand[LEFT].distance = controls.hand[RIGHT].distance = 0.7f;
        both_at(5.0f);
        steps(300);
        CHECK(result.held == 3, "however far the hands go");
        controls.hand[RIGHT].tracked = 0;
        controls.hand[RIGHT].place[0] = 9.0f;
        steps(900);
        CHECK(result.held == 3 && near_to(yaw(), 5.0f, 0.01f), "unseen with its grip closed: held, moving nothing (%f)", yaw());
        controls.hand[RIGHT].pressed = 0;
        steps(130);
        CHECK(result.held == 3, "nor known: a while");
        steps(60);
        CHECK(result.held == 1 << LEFT && near_to(yaw(), 5.0f, 0.01f), "then let go");
        controls.hand[LEFT].pressed = 0;
        step();
        CHECK(!result.held && result.let_go == 1 << LEFT, "the grip lets go at once");
        return 0;
    }
    CASE("let-go") {
        /* the gun stays as it is before the player, the view stops, and taken there it turns nothing at first */
        start();
        grab();
        both_at(-30.0f);
        steps(90);
        controls.hand[LEFT].pressed = controls.hand[RIGHT].pressed = 0;
        steps(90);
        gone = 0.0f;
        steps(90);
        CHECK(gone == 0.0f && near_to(yaw(), -30.0f, 0.01f), "still, as it was left (%f, %f)", gone, yaw());
        grab();
        steps(9);
        CHECK(near_to(gone, 0.0f, 0.01f) && near_to(yaw(), -30.0f, 0.01f), "taken aside: the view still (%f)", gone);
        return 0;
    }
    CASE("jumped") {
        /* the player's place in the room taken again: the gun stays */
        start();
        grab();
        both_at(5.0f);
        controls.hand[LEFT].place[2] += 0.05f;
        controls.hand[RIGHT].place[2] += 0.05f;
        step();
        both_at(70.0f);
        controls.hand[LEFT].place[0] += 0.5f;
        controls.hand[RIGHT].place[0] += 0.5f;
        controls.jumped = 1;
        step();
        controls.jumped = 0;
        steps(5);
        CHECK(result.held == 3 && near_to(yaw(), 5.0f, 0.01f) && near_to(turret.pitch, -0.1f, 0.001f), "as before it (%f %f)",
            yaw(), pitch());
        return 0;
    }
    CASE("toggle") {
        start();
        controls.toggle = 1;
        controls.hand[RIGHT].pressed = 1;
        step();
        controls.hand[RIGHT].pressed = 0;
        steps(60);
        CHECK(result.held == 1 << RIGHT, "a press holds");
        controls.hand[RIGHT].pressed = 1;
        step();
        CHECK(!result.held, "another lets go");
        steps(5);
        CHECK(!result.held, "and does not take again");
        return 0;
    }
    fprintf(stderr, "no case %s\n", case_name);
    return 2;
}
