/* a vehicle's wheel in the headset's player's hands (port/linux/game/vr_wheel.c), all of it */
#include "harness.h"
#include <math.h>
#include "under_test.inc"

#define SECONDS (1.0f / 90.0f)
#define DEGREES 0.0174532925f
#define LEFT 0
#define RIGHT 1

static struct vr_wheel wheel;
static struct vr_wheel_controls controls;
static struct vr_wheel_result result;

static int near_to(float a, float b, float within)
{
    return fabsf(a - b) <= within;
}

/* a hand `out` metres from the middle at `degrees` (0 to the right, 90 the top), `depth` toward the driver, its
thumb up the rim and its wrist back toward the driver */
static void hand_at(int hand, float degrees, float out, float depth)
{
    struct vr_wheel_hand *state = &controls.hand[hand];
    float angle = degrees * DEGREES, side = cosf(angle) < 0.0f ? -1.0f : 1.0f;

    state->tracked = 1;
    state->place[0] = cosf(angle) * out;
    state->place[1] = sinf(angle) * out;
    state->place[2] = depth;
    state->thumb[0] = -sinf(angle) * side;
    state->thumb[1] = cosf(angle) * side;
    state->thumb[2] = 0.0f;
    state->wrist[0] = state->wrist[1] = 0.0f;
    state->wrist[2] = 1.0f;
}

/* the vehicle's pitch and roll under the player's level view: how far the hands seen move from the ones it carries */
static float bump[3];

static void step(void)
{
    int hand, axis;

    for (hand = 0; hand < VR_WHEEL_HANDS; hand++)
    {
        struct vr_wheel_hand *state = &controls.hand[hand];

        for (axis = 0; axis < 3; axis++)
        {
            state->carried[axis] = state->place[axis] - bump[axis];
            state->carried_wrist[axis] = state->wrist[axis];
            state->carried_thumb[axis] = state->thumb[axis];
        }
    }
    vr_wheel_update(&wheel, &controls, &result);
}

static void steps(int count)
{
    while (count-- > 0)
        step();
}

static void start(void)
{
    memset(&wheel, 0, sizeof(wheel));
    memset(&controls, 0, sizeof(controls));
    controls.radius = 0.18f;
    controls.lock = 90.0f * DEGREES;
    controls.still = 2.0f * DEGREES;
    controls.seconds = SECONDS;
    hand_at(LEFT, 180.0f, 0.18f, 0.02f);
    hand_at(RIGHT, 0.0f, 0.18f, 0.02f);
    step();
}

/* a Ghost's: 86 cm apart, leaning back at their tops */
static void start_sticks(void)
{
    int hand;

    start();
    memset(&wheel, 0, sizeof(wheel));
    controls.sticks = 1;
    controls.mover = LEFT;
    for (hand = 0; hand < VR_WHEEL_HANDS; hand++)
    {
        struct vr_wheel_hand *state = &controls.hand[hand];

        controls.stick[hand].place[0] = hand == RIGHT ? 0.43f : -0.43f;
        controls.stick[hand].thumb[1] = -sinf(15.0f * DEGREES);
        controls.stick[hand].thumb[2] = cosf(15.0f * DEGREES);
        memset(state, 0, sizeof(*state));
        state->tracked = 1;
        state->place[0] = controls.stick[hand].place[0];
        state->thumb[2] = 1.0f;
        state->wrist[1] = -1.0f;
    }
    step();
}

static void grab_sticks(void)
{
    controls.hand[LEFT].pressed = controls.hand[RIGHT].pressed = 1;
    steps(20);
}

/* the moving hand's stick, and the turning one's (from where they stand) */
static void moved(int hand, float right, float ahead)
{
    controls.hand[hand].place[0] = (hand == RIGHT ? 0.43f : -0.43f) + right;
    controls.hand[hand].place[1] = ahead;
    step();
}

static void both_moved(float right, float ahead)
{
    controls.hand[LEFT].place[0] = -0.43f + right;
    controls.hand[RIGHT].place[0] = 0.43f + right;
    controls.hand[LEFT].place[1] = controls.hand[RIGHT].place[1] = ahead;
    step();
}

/* the sight's way over some frames, in degrees: to the left, and up */
static float sight[2];

static void sight_over(int count)
{
    sight[0] = sight[1] = 0.0f;
    while (count-- > 0) {
        step();
        sight[0] += result.moved[0] / DEGREES;
        sight[1] += result.moved[1] / DEGREES;
    }
}

/* a stick tilted to the right and ahead */
static void tilted(int hand, float right, float ahead)
{
    controls.hand[hand].thumb[0] = sinf(right * DEGREES);
    controls.hand[hand].thumb[1] = sinf(ahead * DEGREES);
    controls.hand[hand].thumb[2] = sqrtf(1.0f - controls.hand[hand].thumb[0] * controls.hand[hand].thumb[0] -
        controls.hand[hand].thumb[1] * controls.hand[hand].thumb[1]);
}

/* a stick twisted to the left */
static void twisted(int hand, float degrees)
{
    controls.hand[hand].wrist[0] = sinf(degrees * DEGREES);
    controls.hand[hand].wrist[1] = -cosf(degrees * DEGREES);
}

/* the turn of the wheel drawn, in degrees */
static float turned(void)
{
    return result.turned / DEGREES;
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    int index;

    CASE("take") {
        /* resting at the rim is not holding it: only the grip takes hold, and nothing turns as it does */
        start();
        steps(50);
        CHECK(!result.held && !result.steering && result.steer == 0.0f, "at the rim with the grip open: not held");
        hand_at(RIGHT, 40.0f, 0.18f, 0.02f);
        steps(5);
        CHECK(turned() == 0.0f, "and does not turn it (%f)", turned());
        controls.hand[RIGHT].pressed = 1;
        step();
        CHECK(result.took == 1 << RIGHT && result.held == 1 << RIGHT && result.steering, "the grip takes hold");
        CHECK(result.hand[RIGHT].haptic > 0.3f && result.hand[LEFT].haptic == 0.0f, "felt in that hand");
        CHECK(near_to(turned(), 0.0f, 0.001f), "taken anywhere, it stays where it is (%f)", turned());
        step();
        CHECK(!result.took, "taken once");
        controls.hand[RIGHT].pressed = 0;
        step();
        CHECK(!result.held && !result.steering, "opened, it lets go at once");
        return 0;
    }
    CASE("reach") {
        /* pressed away from the rim it takes nothing, unless it comes to it at once */
        start();
        hand_at(RIGHT, 0.0f, 0.18f, 0.30f);
        controls.hand[RIGHT].pressed = 1;
        steps(5);
        CHECK(!result.held, "out of reach");
        hand_at(RIGHT, 0.0f, 0.18f, 0.05f);
        step();
        CHECK(result.held == 1 << RIGHT, "reached soon after");
        start();
        hand_at(RIGHT, 0.0f, 0.18f, 0.30f);
        controls.hand[RIGHT].pressed = 1;
        steps(60);
        hand_at(RIGHT, 0.0f, 0.18f, 0.05f);
        steps(5);
        CHECK(!result.held, "a fist closed long before does not");
        start();
        hand_at(RIGHT, 0.0f, 0.01f, 0.02f);
        controls.hand[RIGHT].pressed = 1;
        steps(5);
        CHECK(!result.held, "the middle is no rim");
        return 0;
    }
    CASE("boarded") {
        /* the hand that got in by its grip, still closed: whenever it comes to the wheel, from further off */
        start();
        hand_at(LEFT, 180.0f, 0.18f, 0.40f);
        controls.hand[LEFT].pressed = controls.hand[LEFT].boarded = 1;
        steps(180);
        CHECK(!result.held, "not from anywhere");
        hand_at(LEFT, 180.0f, 0.18f, 0.20f);
        step();
        CHECK(result.held == 1 << LEFT && result.took == 1 << LEFT, "held where it finds itself");
        steps(5);
        CHECK(near_to(result.turned, 0.0f, 0.001f), "the wheel does not jump (%.3f)", result.turned);
        controls.hand[LEFT].pressed = controls.hand[LEFT].boarded = 0;
        step();
        CHECK(!result.held, "let go with the grip");
        controls.hand[LEFT].pressed = 1;
        step();
        CHECK(!result.held, "a press later: the reach of any other");
        return 0;
    }
    CASE("turn") {
        /* one to one, either hand, left positive as it is drawn and negative as it steers */
        for (index = 0; index < 2; index++)
        {
            float from = index ? 0.0f : 180.0f, degrees;

            start();
            controls.hand[index].pressed = 1;
            step();
            for (degrees = 1.0f; degrees <= 45.0f; degrees += 1.0f)
            {
                hand_at(index, from + degrees, 0.18f, 0.02f);
                step();
                CHECK(near_to(turned(), degrees, 0.01f), "the wheel is the hand's %f (%f)", degrees, turned());
            }
            CHECK(near_to(result.steer, -(45.0f - 2.0f) / 88.0f, 0.001f), "to the left (%f)", result.steer);
            for (; degrees >= -45.0f; degrees -= 1.0f)
            {
                hand_at(index, from + degrees, 0.18f, 0.02f);
                step();
            }
            CHECK(result.steer > 0.4f, "and to the right (%f)", result.steer);
        }
        return 0;
    }
    CASE("bumps") {
        /* the vehicle pitching over the ground moves the wheel seen under a still hand: that turns nothing, and pulls no
        hand off; the hand's own turn is still one to one */
        start();
        bump[1] = 0.05f;
        controls.hand[RIGHT].pressed = 1;
        step();
        for (index = 0; index < 90; index++)
        {
            bump[1] = 0.05f + 0.35f * sinf((float)index * 0.2f);
            bump[0] = 0.1f * sinf((float)index * 0.3f);
            controls.hand[RIGHT].place[0] = 0.18f + bump[0];
            controls.hand[RIGHT].place[1] = bump[1] - 0.05f;
            step();
            CHECK(result.held == 1 << RIGHT, "held over the bumps (%d)", index);
            CHECK(near_to(turned(), 0.0f, 0.05f), "a bump does not steer (%f)", turned());
        }
        CHECK(near_to(result.hand[RIGHT].place[0], 0.18f, 0.001f), "on the rim all the while");
        controls.hand[RIGHT].place[0] = 0.18f * cosf(30.0f * DEGREES) + bump[0];
        controls.hand[RIGHT].place[1] = 0.18f * sinf(30.0f * DEGREES) + bump[1] - 0.05f;
        step();
        CHECK(near_to(turned(), 30.0f, 0.1f), "the hand does (%f)", turned());
        return 0;
    }
    CASE("still") {
        start();
        controls.hand[RIGHT].pressed = 1;
        step();
        hand_at(RIGHT, 1.5f, 0.18f, 0.02f);
        step();
        CHECK(result.steer == 0.0f && near_to(turned(), 1.5f, 0.01f), "a hand's tremble does not steer");
        hand_at(RIGHT, 3.0f, 0.18f, 0.02f);
        step();
        CHECK(result.steer < 0.0f && result.steer > -0.03f, "and past it, from nothing (%f)", result.steer);
        return 0;
    }
    CASE("two") {
        /* both hands: turned by what both ask, not by both moved together */
        float raised;

        start();
        controls.hand[LEFT].pressed = controls.hand[RIGHT].pressed = 1;
        step();
        CHECK(result.held == 3, "both hold");
        hand_at(LEFT, 210.0f, 0.18f, 0.02f);
        hand_at(RIGHT, 30.0f, 0.18f, 0.02f);
        step();
        CHECK(near_to(turned(), 30.0f, 0.01f), "turned by both (%f)", turned());
        start();
        controls.hand[LEFT].pressed = controls.hand[RIGHT].pressed = 1;
        step();
        for (raised = 0.0f; raised < 0.1f; raised += 0.005f)
        {
            controls.hand[LEFT].place[1] = controls.hand[RIGHT].place[1] = raised;
            step();
        }
        CHECK(near_to(turned(), 0.0f, 0.01f), "raised together: not turned (%f)", turned());
        return 0;
    }
    CASE("feed") {
        /* from hand to hand: no hand that comes or goes turns it, and each goes on from there */
        start();
        controls.hand[RIGHT].pressed = 1;
        step();
        for (index = 0; index <= 60; index++)
        {
            hand_at(RIGHT, (float)index, 0.18f, 0.02f);
            step();
        }
        CHECK(near_to(turned(), 60.0f, 0.01f), "the right turns it (%f)", turned());
        hand_at(LEFT, 190.0f, 0.18f, 0.02f);
        controls.hand[LEFT].pressed = 1;
        step();
        CHECK(result.held == 3 && near_to(turned(), 60.0f, 0.01f), "the left takes hold: still there (%f)", turned());
        controls.hand[RIGHT].pressed = 0;
        step();
        CHECK(result.held == 1 && near_to(turned(), 60.0f, 0.01f), "the right lets go: still there (%f)", turned());
        for (index = 0; index <= 20; index++)
        {
            hand_at(LEFT, 190.0f + (float)index, 0.18f, 0.02f);
            step();
        }
        CHECK(near_to(turned(), 80.0f, 0.01f), "the left goes on (%f)", turned());
        /* (back across the half turn, where the angle's sign changes) */
        for (; index <= 60; index++)
        {
            hand_at(LEFT, 230.0f - (float)index, 0.18f, 0.02f);
            step();
        }
        CHECK(near_to(turned(), 40.0f, 0.01f), "and back (%f)", turned());
        return 0;
    }
    CASE("lock") {
        int bumps = 0;

        start();
        controls.hand[RIGHT].pressed = 1;
        step();
        for (index = 0; index <= 110; index++)
        {
            hand_at(RIGHT, (float)index, 0.18f, 0.02f);
            step();
            bumps += result.hand[RIGHT].haptic >= 0.4f;
        }
        CHECK(near_to(turned(), 90.0f, 0.01f) && result.steer == -1.0f, "as far as its lock (%f)", turned());
        CHECK(bumps == 1, "felt once (%d)", bumps);
        CHECK(result.held == 1 << RIGHT, "held still");
        return 0;
    }
    CASE("middle") {
        /* a hand passed across the middle does not spin it */
        float x;

        start();
        controls.hand[LEFT].pressed = controls.hand[RIGHT].pressed = 1;
        step();
        for (x = 0.18f; x > 0.0f; x -= 0.005f)
        {
            controls.hand[RIGHT].place[0] = x;
            controls.hand[RIGHT].place[1] = 0.002f;
            step();
        }
        controls.hand[RIGHT].place[0] = -0.01f;
        controls.hand[RIGHT].place[1] = -0.002f;
        step();
        CHECK(fabsf(turned()) < 3.0f, "at the middle (%f)", turned());
        return 0;
    }
    CASE("keep") {
        start();
        controls.hand[RIGHT].pressed = 1;
        step();
        hand_at(RIGHT, 0.0f, 0.18f, 0.25f);
        step();
        CHECK(result.held, "pulled a little: held");
        /* (in a fight nobody watches the hand: only the grip lets go) */
        hand_at(RIGHT, 30.0f, 0.60f, 0.50f);
        steps(300);
        CHECK(result.held && near_to(turned(), 30.0f, 0.01f), "far away: held, and turning it (%f)", turned());
        CHECK(near_to(result.hand[RIGHT].place[2], 0.0f, 0.001f), "drawn on the rim");
        controls.hand[RIGHT].pressed = 0;
        step();
        CHECK(!result.held, "the grip lets go there too");
        controls.hand[RIGHT].pressed = 1;
        steps(3);
        CHECK(!result.held, "and takes nothing from so far");
        /* the controller lost for a moment keeps its hold, and turns nothing */
        start();
        controls.hand[RIGHT].pressed = 1;
        step();
        hand_at(RIGHT, 20.0f, 0.18f, 0.02f);
        step();
        controls.hand[RIGHT].tracked = controls.hand[RIGHT].pressed = 0;
        controls.hand[RIGHT].place[0] = -3.0f;
        steps(20);
        CHECK(result.held && near_to(turned(), 20.0f, 0.01f), "not tracked: held (%f)", turned());
        CHECK(near_to(result.hand[RIGHT].place[0], 0.18f * cosf(20.0f * DEGREES), 0.001f), "drawn on the rim");
        steps(120);
        CHECK(result.held, "for a second and a half");
        steps(60);
        CHECK(!result.held, "too long: let go");
        start();
        controls.hand[RIGHT].pressed = 1;
        step();
        controls.hand[RIGHT].tracked = 0;
        steps(900);
        CHECK(result.held, "out of the cameras' sight with its grip closed: as long as it is");
        return 0;
    }
    CASE("back") {
        /* let go, the wheel goes back to the game's with no jump; taken meanwhile, from where it is */
        float last, seen;

        start();
        controls.hand[RIGHT].pressed = 1;
        step();
        hand_at(RIGHT, 60.0f, 0.18f, 0.02f);
        step();
        controls.hand[RIGHT].pressed = 0;
        controls.turned = 30.0f * DEGREES;
        last = turned();
        for (index = 0; index < 60; index++)
        {
            step();
            CHECK(fabsf(turned() - last) < 3.0f && turned() <= last + 0.001f, "eased (%f to %f)", last, turned());
            last = turned();
            if (index == 8)
                seen = last;
        }
        CHECK(near_to(turned(), 30.0f, 0.001f), "the game's (%f)", turned());
        CHECK(seen > 31.0f && seen < 59.0f, "on its way (%f)", seen);
        controls.hand[RIGHT].pressed = 1;
        step();
        CHECK(near_to(turned(), 30.0f, 0.01f), "taken turned: it stays (%f)", turned());
        return 0;
    }
    CASE("drawn") {
        /* a hand that holds is on the tube, its thumb along it, its wrist about it as the controller's */
        struct vr_wheel_hand *state = &controls.hand[RIGHT];
        float out, last;

        start();
        hand_at(RIGHT, 20.0f, 0.22f, 0.06f);
        step();
        CHECK(near_to(result.hand[RIGHT].place[0], state->place[0], 1e-6f) &&
            near_to(result.hand[RIGHT].place[2], state->place[2], 1e-6f), "not holding: its controller");
        state->pressed = 1;
        last = 0.22f;
        for (index = 0; index < 15; index++)
        {
            step();
            out = sqrtf(result.hand[RIGHT].place[0] * result.hand[RIGHT].place[0] +
                result.hand[RIGHT].place[1] * result.hand[RIGHT].place[1]);
            CHECK(out <= last + 0.0001f && last - out < 0.008f, "onto the rim with no jump (%f to %f)", last, out);
            last = out;
        }
        CHECK(near_to(last, 0.18f, 0.0001f) && near_to(result.hand[RIGHT].place[2], 0.0f, 0.0001f), "on the tube (%f)",
            last);
        /* (the wrist bent out and the controller askew: the hand stays square to the tube) */
        state->wrist[0] = 0.6f;
        state->wrist[1] = 0.3f;
        state->wrist[2] = 0.74f;
        state->thumb[2] = 0.5f;
        steps(20);
        CHECK(near_to(result.hand[RIGHT].thumb[0], -sinf(20.0f * DEGREES), 0.001f) &&
            near_to(result.hand[RIGHT].thumb[1], cosf(20.0f * DEGREES), 0.001f), "the thumb up the rim");
        CHECK(near_to(vr_wheel_dot(result.hand[RIGHT].thumb, result.hand[RIGHT].wrist), 0.0f, 0.001f) &&
            near_to(vr_wheel_dot(result.hand[RIGHT].wrist, result.hand[RIGHT].wrist), 1.0f, 0.001f), "square");
        CHECK(result.hand[RIGHT].wrist[0] > 0.4f && result.hand[RIGHT].wrist[2] > 0.6f, "the wrist as the controller's (%f %f)",
            result.hand[RIGHT].wrist[0], result.hand[RIGHT].wrist[2]);
        /* (turned with the wheel) */
        hand_at(RIGHT, 50.0f, 0.18f, 0.0f);
        step();
        CHECK(near_to(result.hand[RIGHT].place[0], 0.18f * cosf(50.0f * DEGREES), 0.001f), "with the wheel");
        /* (taken thumb down, it stays so) */
        start();
        state->thumb[1] = -1.0f;
        state->pressed = 1;
        steps(20);
        CHECK(near_to(result.hand[RIGHT].thumb[1], -1.0f, 0.001f), "thumb down");
        return 0;
    }
    CASE("face") {
        /* an open hand does not go through the wheel, nor jump as it comes round it */
        float last = 0.0f, depth;

        start();
        hand_at(RIGHT, 0.0f, 0.10f, 0.0f);
        step();
        CHECK(result.hand[RIGHT].place[2] > 0.049f, "on its face (%f)", result.hand[RIGHT].place[2]);
        hand_at(RIGHT, 0.0f, 0.30f, -0.05f);
        step();
        CHECK(near_to(result.hand[RIGHT].place[2], -0.05f, 0.0001f), "past the rim: its controller");
        for (depth = 0.15f; depth > -0.30f; depth -= 0.005f)
        {
            hand_at(RIGHT, 0.0f, 0.10f, depth);
            step();
            CHECK(depth > 0.145f || fabsf(result.hand[RIGHT].place[2] - last) < 0.02f, "no jump at %f (%f to %f)", depth,
                last, result.hand[RIGHT].place[2]);
            last = result.hand[RIGHT].place[2];
        }
        CHECK(near_to(last, -0.295f, 0.006f), "far behind it: its controller (%f)", last);
        return 0;
    }
    CASE("carried") {
        /* steered by the stick (no lock): the hands are carried by the game's wheel and turn nothing */
        start();
        controls.lock = 0.0f;
        controls.hand[RIGHT].pressed = 1;
        steps(20);
        CHECK(result.held && !result.steering && result.steer == 0.0f, "held, not steering");
        controls.turned = 25.0f * DEGREES;
        step();
        CHECK(near_to(turned(), 25.0f, 0.001f), "the game's (%f)", turned());
        CHECK(near_to(result.hand[RIGHT].place[1], 0.18f * sinf(25.0f * DEGREES), 0.001f), "the hand with it");
        return 0;
    }
    CASE("sticks") {
        /* a stick for each hand: x right, y ahead, z up */
        start_sticks();
        controls.hand[LEFT].place[0] = 0.43f;
        controls.hand[LEFT].pressed = 1;
        step();
        CHECK(!result.held, "the left hand does not take the right stick");
        start_sticks();
        controls.hand[LEFT].place[1] += 0.10f;
        grab_sticks();
        CHECK(result.held == 3 && result.steering, "each its own");
        CHECK(result.push[0] == 0.0f && result.push[1] == 0.0f && result.moved[0] == 0.0f, "upright wherever it is taken");
        CHECK(near_to(result.hand[LEFT].place[0], -0.43f, 0.001f) && near_to(result.hand[LEFT].place[1], 0.0f, 0.001f),
            "drawn on the stick (%f %f)", result.hand[LEFT].place[0], result.hand[LEFT].place[1]);
        CHECK(result.hand[LEFT].thumb[2] > 0.95f && result.hand[RIGHT].thumb[2] > 0.95f, "thumbs up");
        CHECK(result.hand[LEFT].wrist[1] < -0.95f && result.hand[RIGHT].wrist[1] < -0.95f, "wrists behind (%f %f)",
            result.hand[LEFT].wrist[1], result.hand[RIGHT].wrist[1]);
        both_moved(0.0f, 0.0f);
        controls.hand[LEFT].wrist[0] = controls.hand[RIGHT].wrist[0] = 0.5f;
        steps(30);
        CHECK(result.hand[RIGHT].wrist[0] > 0.4f, "the right elbow out: the wrist out (%f)", result.hand[RIGHT].wrist[0]);
        CHECK(result.hand[LEFT].wrist[0] > 0.2f, "the left's in, as far as it goes (%f)", result.hand[LEFT].wrist[0]);
        return 0;
    }
    CASE("sticks-push") {
        start_sticks();
        grab_sticks();
        moved(LEFT, 0.0f, 0.017f);
        CHECK(result.push[1] == 0.0f, "a tremble is nothing");
        moved(LEFT, 0.0f, 0.054f);
        CHECK(near_to(result.push[1], 0.5f, 0.01f) && result.push[0] == 0.0f, "ahead: half ahead (%f %f)", result.push[0],
            result.push[1]);
        moved(LEFT, 0.0f, -0.2f);
        CHECK(near_to(result.push[1], -1.0f, 0.001f), "back, no further than all the way (%f)", result.push[1]);
        moved(LEFT, 0.15f, 0.0f);
        CHECK(near_to(result.push[0], 1.0f, 0.001f) && near_to(result.push[1], 0.0f, 0.001f), "to the right");
        moved(LEFT, -0.2f, 0.2f);
        CHECK(near_to(result.push[0], -0.7071f, 0.001f) && near_to(result.push[1], 0.7071f, 0.001f), "aslant (%f %f)",
            result.push[0], result.push[1]);
        moved(LEFT, 0.04f, 0.2f);
        CHECK(near_to(result.push[0], 0.0f, 0.001f) && near_to(result.push[1], 1.0f, 0.001f), "nearly ahead is ahead (%f %f)",
            result.push[0], result.push[1]);
        moved(LEFT, 0.0f, 0.0f);
        CHECK(result.push[0] == 0.0f && result.push[1] == 0.0f, "back at the middle");
        moved(RIGHT, 0.2f, 0.2f);
        CHECK(result.push[0] == 0.0f && result.push[1] == 0.0f, "the other stick moves nothing");
        moved(RIGHT, 0.0f, 0.0f);
        /* tilted in place, 20 degrees ahead */
        tilted(LEFT, 0.0f, 20.0f);
        step();
        CHECK(near_to(result.push[1], (0.15f * sinf(20.0f * DEGREES) - 0.018f) / 0.072f, 0.01f), "a tilt pushes (%f)",
            result.push[1]);
        /* the hands changed over (vr.weapon_hand) */
        start_sticks();
        controls.mover = RIGHT;
        grab_sticks();
        moved(RIGHT, 0.0f, 0.2f);
        CHECK(near_to(result.push[1], 1.0f, 0.001f) && result.moved[1] == 0.0f, "the right one moves (%f)", result.push[1]);
        tilted(LEFT, 30.0f, 0.0f);
        sight_over(90);
        CHECK(sight[0] < -40.0f, "and the left one aims (%f)", sight[0]);
        return 0;
    }
    CASE("sticks-aim") {
        /* the other hand's turn moves the sight, and nothing else does: not its place, nor the moving hand, held alone or
        with it */
        start_sticks();
        grab_sticks();
        tilted(RIGHT, 6.0f, 0.0f);
        sight_over(90);
        CHECK(near_to(sight[0], -4.5f, 0.05f) && near_to(sight[1], 0.0f, 0.05f), "tilted to the right (%f %f)", sight[0], sight[1]);
        CHECK(result.push[0] == 0.0f && result.push[1] == 0.0f, "it does not move");
        tilted(RIGHT, 0.0f, 0.0f);
        sight_over(1);
        CHECK(near_to(sight[0], 4.5f, 0.05f), "and back (%f)", sight[0]);
        tilted(RIGHT, 0.0f, 25.0f);
        sight_over(90);
        CHECK(sight[1] < -25.0f && near_to(sight[0], 0.0f, 0.05f), "tilted ahead: down, and on (%f)", sight[1]);
        tilted(RIGHT, 0.0f, 0.0f);
        twisted(RIGHT, 25.0f);
        step();
        sight_over(90);
        CHECK(sight[0] > 25.0f, "twisted to the left: it goes there (%f)", sight[0]);
        twisted(RIGHT, 0.0f);
        step();
        moved(RIGHT, 0.10f, 0.12f);
        sight_over(90);
        CHECK(near_to(sight[0], 0.0f, 0.001f) && near_to(sight[1], 0.0f, 0.001f), "carried by the body it does not (%f %f)", sight[0],
            sight[1]);
        for (index = 0; index < 2; index++) {
            controls.hand[RIGHT].pressed = !index;
            step();
            CHECK(result.held == (index ? 1 << LEFT : 3), "held");
            controls.hand[LEFT].place[1] = 0.2f;
            tilted(LEFT, 20.0f, -30.0f);
            twisted(LEFT, 60.0f);
            sight_over(90);
            CHECK(sight[0] == 0.0f && sight[1] == 0.0f && result.push[1] > 0.5f, "%d: the moving hand moves it and turns nothing "
                "(%f %f)", index, sight[0], sight[1]);
            controls.hand[LEFT].place[1] = 0.0f;
            tilted(LEFT, 0.0f, 0.0f);
            twisted(LEFT, 0.0f);
            step();
        }
        return 0;
    }
    CASE("sticks-felt") {
        /* the moving stick is felt as it leaves its middle and as it is back in it, not between */
        start_sticks();
        grab_sticks();
        steps(20);
        moved(LEFT, 0.0f, 0.03f);
        CHECK(near_to(result.hand[LEFT].haptic, 0.12f, 0.001f), "out (%f)", result.hand[LEFT].haptic);
        moved(LEFT, 0.0f, 0.016f);
        CHECK(result.hand[LEFT].haptic == 0.0f, "nearly back (%f)", result.hand[LEFT].haptic);
        moved(LEFT, 0.0f, 0.005f);
        CHECK(near_to(result.hand[LEFT].haptic, 0.25f, 0.001f), "back (%f)", result.hand[LEFT].haptic);
        steps(10);
        CHECK(result.hand[LEFT].haptic == 0.0f, "once");
        return 0;
    }
    CASE("sticks-jumped") {
        /* the player's room turned under the hands (a recentring): what the sticks ask does not change */
        float push, going;

        start_sticks();
        grab_sticks();
        tilted(RIGHT, -20.0f, 0.0f);
        moved(LEFT, 0.0f, 0.05f);
        push = result.push[1];
        going = result.moved[0];
        step();
        going = result.moved[0];
        CHECK(going > 0.0f, "going to the left");
        controls.jumped = 1;
        controls.hand[LEFT].place[0] += 0.3f;
        controls.hand[LEFT].place[1] += 0.4f;
        controls.hand[LEFT].thumb[0] = 0.1f;
        tilted(RIGHT, 0.0f, 10.0f);
        twisted(RIGHT, 40.0f);
        step();
        CHECK(near_to(result.moved[0], going, 0.0001f) && near_to(result.moved[1], 0.0f, 0.0001f), "no turn of the hand (%f %f)",
            result.moved[0], result.moved[1]);
        controls.jumped = 0;
        steps(5);
        CHECK(result.held == 3 && near_to(result.push[1], push, 0.001f) && near_to(result.moved[0], going, 0.0001f),
            "as before it (%f %f, %f %f)", push, result.push[1], going, result.moved[0]);
        /* nor is a hand that was not seen turned where it is seen again */
        controls.hand[RIGHT].tracked = 0;
        steps(10);
        CHECK(result.moved[0] == 0.0f, "unseen, still");
        controls.hand[RIGHT].tracked = 1;
        twisted(RIGHT, 80.0f);
        step();
        CHECK(near_to(result.moved[0], going, 0.0001f), "seen again (%f)", result.moved[0]);
        start();
        controls.hand[RIGHT].pressed = 1;
        step();
        hand_at(RIGHT, 30.0f, 0.18f, 0.02f);
        step();
        controls.jumped = 1;
        hand_at(RIGHT, 80.0f, 0.30f, 0.2f);
        step();
        controls.jumped = 0;
        steps(5);
        CHECK(near_to(turned(), 30.0f, 0.1f), "nor does a wheel turn (%f)", turned());
        return 0;
    }
    CASE("sticks-bumps") {
        start_sticks();
        grab_sticks();
        bump[1] = 0.08f;
        bump[2] = 0.05f;
        both_moved(0.0f, 0.08f);
        bump[1] = bump[2] = 0.0f;
        CHECK(result.push[1] == 0.0f, "the vehicle's pitch pushes nothing (%f)", result.push[1]);
        return 0;
    }
    CASE("stick-grip") {
        /* a Ghost's hull cut level with its driver's right hand: the grip's eight sides, their ends in no order, with the
        hull's side 3 cm from them (one outline's reach is not the other's), and a sliver */
        static float const corner[8][2] = { { -0.03f, 0.01f }, { -0.03f, 0.05f }, { -0.01f, 0.07f }, { 0.03f, 0.07f },
            { 0.05f, 0.05f }, { 0.05f, 0.01f }, { 0.03f, -0.012f }, { -0.01f, -0.012f } };
        static int const order[8] = { 3, 6, 0, 5, 2, 7, 1, 4 };
        float lines[VR_STICK_LINES][2][2], middle[2] = { 9.0f, 9.0f };
        int index;

        memset(lines, 0, sizeof(lines));
        lines[0][0][0] = 0.08f; lines[0][0][1] = -0.17f; lines[0][1][0] = 0.08f; lines[0][1][1] = 0.05f;
        lines[1][0][0] = 0.08f; lines[1][0][1] = 0.2f; lines[1][1][0] = 0.08f; lines[1][1][1] = 0.0505f;
        lines[2][0][0] = 0.0f; lines[2][0][1] = 0.0f; lines[2][1][0] = 0.005f; lines[2][1][1] = 0.003f;
        for (index = 0; index < 8; index++) {
            memcpy(lines[3 + index][index & 1], corner[order[index]], sizeof(corner[0]));
            memcpy(lines[3 + index][!(index & 1)], corner[(order[index] + 1) % 8], sizeof(corner[0]));
        }
        CHECK(vr_stick_grip(lines, 11, middle), "a grip");
        CHECK(fabsf(middle[0] - 0.01f) < 1e-5f && fabsf(middle[1] - 0.029f) < 1e-5f, "its middle (%f %f)", middle[0], middle[1]);
        CHECK(!vr_stick_grip(lines, 3, middle), "the hull's side and a sliver are none");
        for (index = 0; index < 8; index++)
            lines[3 + index][0][0] += 0.3f, lines[3 + index][1][0] += 0.3f;
        CHECK(!vr_stick_grip(lines, 11, middle), "nor one out of the hand's reach");
        CHECK(!vr_stick_grip(lines, 0, middle), "nor nothing");
        return 0;
    }
    CASE("stick-tilt") {
        /* the stick drawn goes with its hand about its foot, the hand on it, and springs upright let go */
        float up[3], along[3], turned_up[3];
        int axis;

        start_sticks();
        controls.stick[LEFT].foot = controls.stick[RIGHT].foot = 0.11f;
        grab_sticks();
        CHECK(result.hand[RIGHT].tilt[0] == 0.0f && result.hand[RIGHT].tilt[1] == 0.0f, "taken, upright");
        both_moved(0.0f, 0.045f);
        CHECK(near_to(result.hand[LEFT].tilt[1], 0.19f, 0.001f) && near_to(result.hand[LEFT].tilt[0], 0.0f, 0.001f),
            "half the way ahead, half its tilt (%f)", result.hand[LEFT].tilt[1]);
        CHECK(near_to(result.hand[RIGHT].tilt[1], 0.0f, 0.001f), "the aiming one stands (%f)", result.hand[RIGHT].tilt[1]);
        both_moved(0.0f, 0.2f);
        tilted(RIGHT, 0.0f, 22.0f);
        steps(30);
        CHECK(near_to(result.hand[LEFT].tilt[1], 0.38f, 0.001f), "no further than it goes (%f)", result.hand[LEFT].tilt[1]);
        CHECK(near_to(result.hand[RIGHT].tilt[1], 22.0f * DEGREES, 0.001f), "it tilts as its hand does (%f)", result.hand[RIGHT].tilt[1]);
        memcpy(up, controls.stick[RIGHT].thumb, sizeof(up));
        vr_stick_turn(result.hand[RIGHT].tilt, up, up, turned_up);
        CHECK(turned_up[1] > up[1] + 0.3f, "its top ahead (%f %f)", turned_up[1], up[1]);
        for (axis = 0; axis < 3; axis++) {
            along[axis] = controls.stick[RIGHT].place[axis] + (turned_up[axis] - up[axis]) * 0.11f;
            CHECK(near_to(result.hand[RIGHT].place[axis], along[axis], 0.001f), "the hand on its grip (%d: %f %f)", axis,
                result.hand[RIGHT].place[axis], along[axis]);
            CHECK(near_to(result.hand[RIGHT].thumb[axis], turned_up[axis], 0.001f), "and along it (%d)", axis);
        }
        tilted(RIGHT, 70.0f, 0.0f);
        step();
        CHECK(near_to(result.hand[RIGHT].tilt[0], 0.60f, 0.001f), "to the right, as far as it goes (%f)", result.hand[RIGHT].tilt[0]);
        vr_stick_turn(result.hand[RIGHT].tilt, up, up, turned_up);
        CHECK(turned_up[0] > 0.3f, "its top to the right (%f)", turned_up[0]);
        both_moved(0.0f, 0.0f);
        tilted(RIGHT, 0.0f, 0.0f);
        twisted(RIGHT, 30.0f);
        step();
        CHECK(near_to((float)fabs(result.hand[RIGHT].tilt[2]), 30.0f * DEGREES, 0.02f) && result.hand[LEFT].tilt[2] == 0.0f,
            "twisted with its own hand (%f)", result.hand[RIGHT].tilt[2]);
        {
            float back[3] = { 0.0f, -1.0f, 0.0f }, wrist[3];

            /* (as the wrist went: the piece turns as the hand about it does) */
            vr_stick_turn(result.hand[RIGHT].tilt, up, back, wrist);
            CHECK(wrist[0] > 0.4f, "the wrist's way (%f)", wrist[0]);
        }
        twisted(RIGHT, 0.0f);
        both_moved(0.0f, 0.09f);
        controls.hand[LEFT].pressed = controls.hand[RIGHT].pressed = 0;
        step();
        CHECK(result.hand[LEFT].tilt[1] > 0.2f, "let go, it does not jump (%f)", result.hand[LEFT].tilt[1]);
        steps(45);
        CHECK(near_to(result.hand[LEFT].tilt[1], 0.0f, 0.001f), "but springs upright (%f)", result.hand[LEFT].tilt[1]);
        /* one that is no piece of its own stands still, and the hand on it */
        start_sticks();
        grab_sticks();
        both_moved(0.0f, 0.09f);
        steps(30);
        CHECK(near_to(result.hand[LEFT].place[1], 0.0f, 0.001f), "still (%f)", result.hand[LEFT].place[1]);
        return 0;
    }
    CASE("stick-piece") {
        /* a hull of two boxes, five units to the metre: a stick 30 cm tall, its corners double at the seams (as a model
        has them), and the vehicle's side 6 cm from it, larger */
        static unsigned short const faces[12][3] = { { 0, 1, 2 }, { 1, 3, 2 }, { 4, 6, 5 }, { 5, 6, 7 }, { 0, 4, 1 }, { 1, 4, 5 },
            { 10, 11, 14 }, { 11, 15, 14 }, { 8, 10, 12 }, { 10, 14, 12 }, { 9, 13, 11 }, { 11, 13, 15 } };
        static float places[32][4];
        static unsigned short triangles[24][3];
        unsigned char piece[32];
        float const grip[3] = { 0.0f, 0.0f, 0.0f }, up[3] = { 0.0f, 0.0f, 1.0f };
        float foot = 9.0f;
        int box, count;

        for (box = 0; box < 2; box++) {
            for (index = 0; index < 16; index++) {
                float *place = places[box * 16 + index];

                place[0] = (box ? 0.09f + (index & 1) * 0.5f : -0.03f + (index & 1) * 0.06f) * 5.0f;
                place[1] = (box ? -0.4f + (index >> 1 & 1) * 0.8f : -0.03f + (index >> 1 & 1) * 0.06f) * 5.0f;
                place[2] = (box ? -0.4f + (index >> 2 & 1) * 0.8f : -0.15f + (index >> 2 & 1) * 0.22f) * 5.0f;
            }
            for (index = 0; index < 36; index++)
                triangles[box * 12 + index / 3][index % 3] = (unsigned short)(faces[index / 3][index % 3] + box * 16);
        }
        count = vr_stick_piece(places, sizeof(places[0]), 32, triangles, 24, 5.0f, grip, up, piece, &foot);
        CHECK(count == 16, "the stick's corners, the seams' too (%d)", count);
        for (index = 0; index < 32; index++)
            CHECK(piece[index] == (index < 16), "corner %d", index);
        CHECK(near_to(foot, 0.11f, 0.001f), "the ball at its foot (%f)", foot);
        /* joined to the hull it is no stick */
        triangles[23][0] = 3;
        CHECK(!vr_stick_piece(places, sizeof(places[0]), 32, triangles, 24, 5.0f, grip, up, piece, &foot), "one with the hull");
        triangles[23][0] = 25;
        {
            float const away[3] = { -0.9f, 0.0f, 0.0f };

            CHECK(!vr_stick_piece(places, sizeof(places[0]), 32, triangles, 24, 5.0f, away, up, piece, &foot), "none at the hand");
        }
        return 0;
    }
    CASE("sticks-let-go") {
        start_sticks();
        grab_sticks();
        both_moved(0.0f, 0.2f);
        controls.hand[LEFT].pressed = controls.hand[RIGHT].pressed = 0;
        step();
        CHECK(!result.held && !result.steering && result.push[1] == 0.0f && result.moved[1] == 0.0f, "let go, still");
        controls.hand[LEFT].pressed = controls.hand[RIGHT].pressed = 1;
        controls.hand[LEFT].place[1] = controls.hand[RIGHT].place[1] = 0.1f;
        step();
        CHECK(result.held == 3 && result.push[1] == 0.0f, "taken elsewhere: its middle is there");
        both_moved(0.0f, 0.5f);
        CHECK(result.held == 3 && near_to(result.push[1], 1.0f, 0.001f), "however far: held, all the way (%f)", result.push[1]);
        return 0;
    }
    CASE("toggle") {
        start();
        controls.toggle = 1;
        controls.hand[RIGHT].pressed = 1;
        step();
        controls.hand[RIGHT].pressed = 0;
        steps(30);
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
