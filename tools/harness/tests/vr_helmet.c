/* the helmet a headset's player takes off with both hands (port/linux/src/vr_helmet.c), through the controllers' whole
update (vr_input.c): off by both hands, looked at, passed, hung, put on, and never off by anything else a player does at
his head. With a trace's file, every frame of an evening played over it (test_vr_helmet.py) */
#include "harness.h"
#include <math.h>
#include <stdlib.h>

#define VR_INPUT_HARNESS
#include "under_test.inc"

#define SECONDS (1.0f / 90.0f)
#define LEFT VR_HAND_LEFT
#define RIGHT VR_HAND_RIGHT
#define BOTH 2
#define THAT(so) CHECK(so, "%s", #so)
#define IS(value, wanted) CHECK((value) == (wanted), "%s is %d, not %s", #value, (int)(value), #wanted)

static struct vr_input input;
static struct vr_input_settings settings;
static struct vr_frame frame;
static struct vr_pad pad;

/* a hand (or both, the left one mirrored) from the eyes */
static void place(int hand, float right, float up, float back)
{
    int index;

    for (index = 0; index < 2; index++)
    {
        float *position = frame.hand[index].grip.position;

        if (hand != BOTH && hand != index)
            continue;
        position[0] = frame.head.position[0] + (hand == BOTH && index == LEFT ? -right : right);
        position[1] = frame.head.position[1] + up;
        position[2] = frame.head.position[2] + back;
        frame.hand[index].aim = frame.hand[index].grip;
    }
}

static void grip(int hand, int closed)
{
    int index;

    for (index = 0; index < 2; index++)
    {
        if (hand != BOTH && hand != index)
            continue;
        frame.hand[index].buttons = closed ? VR_BUTTON_GRIP : 0;
        frame.hand[index].squeeze = closed ? 1.0f : 0.0f;
    }
}

static void triggers(int pulled)
{
    int index;

    for (index = 0; index < 2; index++)
    {
        frame.hand[index].trigger = pulled ? 1.0f : 0.0f;
        frame.hand[index].buttons = (frame.hand[index].buttons & ~VR_BUTTON_TRIGGER) | (pulled ? VR_BUTTON_TRIGGER : 0);
    }
}

static void frames(int count)
{
    while (count-- > 0)
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
}

/* a hand (or both) moved evenly by this much over the frames */
static void move(int hand, float right, float up, float back, int count)
{
    int step, index;

    for (step = 0; step < count; step++)
    {
        for (index = 0; index < 2; index++)
        {
            float *position = frame.hand[index].grip.position;

            if (hand != BOTH && hand != index)
                continue;
            position[0] += (hand == BOTH && index == LEFT ? -right : right) / count;
            position[1] += up / count;
            position[2] += back / count;
            frame.hand[index].aim = frame.hand[index].grip;
        }
        frames(1);
    }
}

static void start(void)
{
    int hand;

    memset(&input, 0, sizeof(input));
    memset(&settings, 0, sizeof(settings));
    memset(&frame, 0, sizeof(frame));
    settings.gestures = settings.physical = settings.on_foot = settings.walking = settings.throw_gesture = 1;
    settings.drop = settings.dual = settings.places = settings.helmet = 1;
    settings.punch_speed = VR_PUNCH_SPEED;
    settings.grenades = 2;
    vr_input_bindings_parse("", settings.bindings);
    frame.stereo = frame.focused = frame.controllers = 1;
    frame.head.orientation[3] = 1.0f;
    frame.head.position[1] = 1.7f;
    for (hand = 0; hand < VR_HAND_COUNT; hand++)
    {
        frame.hand[hand].tracked = 1;
        frame.hand[hand].grip.orientation[3] = 1.0f;
    }
    place(BOTH, 0.3f, -0.4f, -0.4f);
    frames(30);
}

#define AT_HEAD 0.12f, -0.02f, 0.03f

/* both hands take it off and hold it before the player */
static void take_off(void)
{
    place(BOTH, AT_HEAD);
    frames(20);
    grip(LEFT, 1);
    frames(5);
    grip(RIGHT, 1);
    frames(2);
    IS(input.helmet.state, VR_HELMET_PULLED);
    move(BOTH, 0.0f, 0.2f, 0.0f, 30);
    IS(input.helmet.state, VR_HELMET_HELD);
    move(BOTH, 0.0f, -0.3f, -0.45f, 40);
}

static void check_worn(void)
{
    IS(input.helmet.state, VR_HELMET_WORN);
    IS(input.helmet.offs, 0);
    THAT(input.helmet.power == 1.0f);
}

static void case_off_on(void)
{
    int count;

    start();
    THAT(input.helmet.power == 1.0f);
    take_off();
    IS(input.helmet.offs, 1);
    /* in front of the player, where the hands have it: the eyes' place in it between them */
    THAT(fabsf(input.helmet.pose.position[0] - frame.head.position[0]) < 0.01f);
    THAT(fabsf(input.helmet.pose.position[1] - (frame.head.position[1] - 0.10f)) < 0.01f);
    THAT(fabsf(input.helmet.pose.position[2] - (frame.head.position[2] - 0.45f)) < 0.01f);
    THAT(input.helmet.power == 0.0f);
    /* back over the head: on, and the HUD comes back after a moment, whole within a second */
    move(BOTH, 0.0f, 0.3f, 0.45f, 40);
    IS(input.helmet.state, VR_HELMET_HELD);
    move(BOTH, 0.0f, -0.2f, 0.0f, 30);
    IS(input.helmet.state, VR_HELMET_WORN);
    IS(input.helmet.ons, 1);
    THAT(input.helmet.power < 0.5f);
    for (count = 0; count < 90 && input.helmet.power < 1.0f; count++)
        frames(1);
    THAT(input.helmet.power == 1.0f && count > 30 && count < 90);
    /* the hands, still closed, are at nothing: lifted again they lift nothing */
    move(BOTH, 0.0f, 0.2f, 0.0f, 30);
    IS(input.helmet.state, VR_HELMET_WORN);
    grip(BOTH, 0);
    frames(5);
    IS(input.helmet.offs, 1);
}

/* the head moves with the hands (a nod, a crouch): nothing is lifted */
static void case_nod(void)
{
    int step;

    start();
    place(BOTH, AT_HEAD);
    frames(5);
    grip(BOTH, 1);
    frames(2);
    IS(input.helmet.state, VR_HELMET_PULLED);
    for (step = 0; step < 60; step++)
    {
        frame.head.position[1] += 0.005f;
        place(BOTH, AT_HEAD);
        frames(1);
    }
    IS(input.helmet.state, VR_HELMET_PULLED);
    grip(BOTH, 0);
    frames(5);
    check_worn();
    /* lifted by one hand alone, the other slipping: not off */
    grip(BOTH, 1);
    frames(2);
    move(LEFT, 0.0f, 0.3f, 0.0f, 30);
    grip(BOTH, 0);
    frames(5);
    check_worn();
    /* held at the head for long and then lifted: a rest, not a pull */
    place(BOTH, AT_HEAD);
    frames(5);
    grip(BOTH, 1);
    frames(200);
    move(BOTH, 0.0f, 0.3f, 0.0f, 30);
    check_worn();
}

/* what else hands do at a head */
static void case_other_uses(void)
{
    /* the headset settled: both hands there, open, up and down */
    start();
    place(BOTH, AT_HEAD);
    frames(30);
    move(BOTH, 0.0f, 0.15f, 0.0f, 30);
    move(BOTH, 0.0f, -0.15f, 0.0f, 30);
    check_worn();
    /* one hand closes there, and lifts: the other is at the side */
    start();
    place(LEFT, -0.12f, -0.02f, 0.03f);
    frames(10);
    grip(LEFT, 1);
    move(LEFT, 0.0f, 0.3f, 0.0f, 30);
    check_worn();
    /* both, half a second apart */
    start();
    place(BOTH, AT_HEAD);
    frames(10);
    grip(LEFT, 1);
    frames(45);
    grip(RIGHT, 1);
    move(BOTH, 0.0f, 0.3f, 0.0f, 30);
    check_worn();
    /* both over the shoulders, for the weapons there, and up */
    start();
    place(BOTH, 0.16f, -0.05f, 0.21f);
    frames(10);
    grip(BOTH, 1);
    move(BOTH, 0.0f, 0.3f, -0.1f, 30);
    check_worn();
}

/* a weapon in a hand, a grenade in one */
static void case_armed(void)
{
    start();
    input.holding = 1;
    grip(RIGHT, 1);
    frames(5);
    input.holding = 1;
    place(BOTH, AT_HEAD);
    frames(5);
    grip(LEFT, 1);
    frames(1);
    THAT(input.helmet.claim[LEFT] == 0.0f);
    frames(4);
    THAT(input.holding);
    move(BOTH, 0.0f, 0.3f, 0.0f, 30);
    check_worn();
    start();
    /* (laid on the chest: it points across) */
    place(LEFT, -0.14f, -0.38f, 0.01f);
    frame.hand[LEFT].grip.orientation[1] = -0.70710678f;
    frame.hand[LEFT].grip.orientation[3] = 0.70710678f;
    frame.hand[LEFT].aim = frame.hand[LEFT].grip;
    frames(20);
    grip(LEFT, 1);
    frames(3);
    IS(input.grenade_held[LEFT], VR_GRENADE_GRIP);
    place(BOTH, AT_HEAD);
    frames(3);
    grip(RIGHT, 1);
    move(BOTH, 0.0f, 0.3f, 0.0f, 30);
    check_worn();
}

/* one hand lets go, the other keeps it, as it was; then gives it back */
static void case_pass(void)
{
    struct vr_pose was;
    int axis;

    start();
    /* (hands turned a quarter in, as they lie at a head) */
    frame.hand[LEFT].grip.orientation[1] = -0.7071f;
    frame.hand[RIGHT].grip.orientation[1] = 0.7071f;
    frame.hand[LEFT].grip.orientation[3] = frame.hand[RIGHT].grip.orientation[3] = 0.7071f;
    take_off();
    THAT(fabsf(input.helmet.pose.orientation[3]) > 0.99f);
    was = input.helmet.pose;
    grip(LEFT, 0);
    frames(3);
    IS(input.helmet.state, VR_HELMET_HELD);
    THAT(!input.helmet.held[LEFT] && input.helmet.held[RIGHT]);
    for (axis = 0; axis < 3; axis++)
        THAT(fabsf(input.helmet.pose.position[axis] - was.position[axis]) < 0.02f);
    /* the hand turned half round: the helmet with it, about the hand */
    frame.hand[RIGHT].grip.orientation[3] = -0.7071f;
    frames(2);
    THAT(fabsf(input.helmet.pose.orientation[1]) > 0.99f);
    THAT(input.helmet.pose.position[0] > frame.hand[RIGHT].grip.position[0]);
    /* the free hand far from it takes nothing */
    place(LEFT, -0.5f, -0.6f, -0.2f);
    frames(5);
    grip(LEFT, 1);
    frames(5);
    THAT(!input.helmet.held[LEFT]);
    grip(LEFT, 0);
    frames(5);
    /* at it, it takes it, and holds it alone */
    place(LEFT, 0.15f, -0.12f, -0.5f);
    frames(5);
    grip(LEFT, 1);
    frames(2);
    THAT(input.helmet.held[LEFT]);
    was = input.helmet.pose;
    grip(RIGHT, 0);
    frames(2);
    THAT(input.helmet.held[LEFT] && !input.helmet.held[RIGHT]);
    IS(input.helmet.state, VR_HELMET_HELD);
    for (axis = 0; axis < 3; axis++)
        THAT(fabsf(input.helmet.pose.position[axis] - was.position[axis]) < 0.02f);
}

/* let go in the air it goes back on; upside down it does not go on in the hands */
static void case_return(void)
{
    int count;

    start();
    take_off();
    grip(BOTH, 0);
    frames(1);
    IS(input.helmet.state, VR_HELMET_RETURNS);
    for (count = 0; count < 90 && input.helmet.state == VR_HELMET_RETURNS; count++)
        frames(1);
    THAT(count > 15 && count < 60);
    IS(input.helmet.state, VR_HELMET_WORN);
    frames(90);
    THAT(input.helmet.power == 1.0f);
    /* (back to front, over the head) */
    start();
    take_off();
    grip(LEFT, 0);
    frame.hand[RIGHT].grip.orientation[1] = 1.0f;
    frame.hand[RIGHT].grip.orientation[3] = 0.0f;
    frames(2);
    move(RIGHT, frame.head.position[0] - input.helmet.pose.position[0],
        frame.head.position[1] - input.helmet.pose.position[1], frame.head.position[2] - input.helmet.pose.position[2], 40);
    frames(5);
    IS(input.helmet.state, VR_HELMET_HELD);
}

static void to_hip(int side)
{
    grip(!side, 0);
    frames(2);
    place(side, side == LEFT ? -0.33f : 0.33f, -0.64f, -0.05f);
    frames(5);
    grip(side, 0);
    frames(2);
}

/* let go at a hip it hangs there, the HUD off; an empty hand takes it again */
static void case_hung(void)
{
    start();
    take_off();
    to_hip(RIGHT);
    IS(input.helmet.state, VR_HELMET_HUNG);
    IS(input.helmet.side, RIGHT);
    frames(300);
    IS(input.helmet.state, VR_HELMET_HUNG);
    THAT(input.helmet.power == 0.0f);
    /* (a weapon in the other hand: the hip's hand reaches its magazine) */
    input.holding = 1;
    grip(RIGHT, 1);
    frames(3);
    input.holding = 1;
    place(LEFT, 0.26f, -0.62f, -0.05f);
    frames(3);
    grip(LEFT, 1);
    frames(3);
    IS(input.helmet.state, VR_HELMET_HUNG);
    grip(BOTH, 0);
    input.holding = 0;
    frames(5);
    IS(input.helmet.state, VR_HELMET_HUNG);
    place(RIGHT, 0.28f, -0.62f, -0.02f);
    frames(5);
    grip(RIGHT, 1);
    frames(2);
    IS(input.helmet.state, VR_HELMET_HELD);
    THAT(!input.holding);
    /* (weapons at the hips: no room for it) */
    start();
    settings.hip_holsters = 1;
    take_off();
    to_hip(RIGHT);
    IS(input.helmet.state, VR_HELMET_RETURNS);
}

/* a seat, a death, a scene, the setting off: on at once, the HUD coming back, from any state */
static void case_never_stuck(void)
{
    int state;

    for (state = 0; state < 5; state++)
    {
        start();
        if (state == 0)
        {
            place(BOTH, AT_HEAD);
            frames(5);
            grip(BOTH, 1);
            frames(5);
        }
        else
        {
            take_off();
        }
        if (state == 2)
            grip(BOTH, 0), frames(3);
        if (state == 3)
            to_hip(LEFT);
        if (state == 4)
            settings.helmet = 0;
        else
            settings.walking = settings.on_foot = 0;
        frames(1);
        IS(input.helmet.state, VR_HELMET_WORN);
        frames(80);
        THAT(input.helmet.power == 1.0f);
        /* the hands that held it are at nothing till they open */
        THAT(!input.helmet.held[LEFT] && !input.helmet.held[RIGHT]);
    }
}

/* the hands that hold it fire no hook, take no grenade, no magazine, no weapon, and strike nothing */
static void case_hands_busy(void)
{
    start();
    settings.hook = 1;
    take_off();
    triggers(1);
    frames(5);
    THAT(!input.hook[RIGHT].out && !input.hook[LEFT].out);
    IS(input.grenade_held[LEFT], VR_GRENADE_NONE);
    triggers(0);
    frames(5);
    place(BOTH, 0.14f, -0.38f, 0.01f);
    frames(10);
    IS(input.grenade_held[LEFT], VR_GRENADE_NONE);
    IS(input.grenade_held[RIGHT], VR_GRENADE_NONE);
    THAT(!input.holding && !input.magazine);
    IS(input.helmet.state, VR_HELMET_HELD);
    /* (put on by a seat, a menu's setting: the hands still closed fire nothing either) */
    settings.helmet = 0;
    frames(20);
    IS(input.helmet.state, VR_HELMET_WORN);
    triggers(1);
    frames(5);
    THAT(!input.hook[RIGHT].out && !input.hook[LEFT].out);
}

/* toggled grips: a press takes it, another lets go */
static void case_toggle(void)
{
    int hand;

    start();
    settings.grip_toggle = 1;
    place(BOTH, AT_HEAD);
    frames(5);
    grip(BOTH, 1);
    frames(3);
    grip(BOTH, 0);
    frames(3);
    move(BOTH, 0.0f, 0.2f, 0.0f, 30);
    IS(input.helmet.state, VR_HELMET_HELD);
    move(BOTH, 0.0f, -0.3f, -0.45f, 40);
    IS(input.helmet.state, VR_HELMET_HELD);
    /* (let go of at the chest: the press takes no grenade there) */
    place(BOTH, 0.14f, -0.38f, 0.01f);
    for (hand = 0; hand < VR_HAND_COUNT; hand++)
    {
        frame.hand[hand].grip.orientation[1] = hand == LEFT ? -0.70710678f : 0.70710678f;
        frame.hand[hand].grip.orientation[3] = 0.70710678f;
        frame.hand[hand].aim = frame.hand[hand].grip;
    }
    frames(10);
    grip(BOTH, 1);
    frames(2);
    IS(input.helmet.state, VR_HELMET_RETURNS);
    IS(input.grenade_held[LEFT], VR_GRENADE_NONE);
    IS(input.grenade_held[RIGHT], VR_GRENADE_NONE);
}

/* one hand's grip at the head, waiting for the other's, is a press like any other after: the lamp's tap at the visor */
static void case_lone_press(void)
{
    int turn, count, taps;

    for (turn = 0; turn < 2; turn++)
    {
        start();
        settings.helmet = turn;
        place(LEFT, -0.065f, 0.02f, -0.05f);
        frames(20);
        grip(LEFT, 1);
        for (count = 0, taps = 0; count < 90; count++)
        {
            float before = input.tap_seconds;

            if (count == 60)
                grip(LEFT, 0);
            frames(1);
            taps += input.tap_seconds > before;
        }
        IS(taps, 1);
        check_worn();
    }
}

/* a trace's frames, each the head's pose (7 floats) and each hand's, its grip after it: how often the helmet would have
come off with both hands empty all the time, the worst */
static void case_trace(void)
{
    FILE *file = fopen(getenv("OPENCE_VR_FRAMES"), "rb");
    float record[23];
    unsigned long count = 0, claims = 0, pulls = 0;
    struct vr_helmet helmet;
    int held[2] = { 0, 0 };

    THAT(file != NULL);
    memset(&helmet, 0, sizeof(helmet));
    memset(&frame, 0, sizeof(frame));
    while (fread(record, sizeof(record), 1, file) == 1)
    {
        struct vr_helmet_now now;
        int hand, state = helmet.state;
        float waited[2];

        memset(&now, 0, sizeof(now));
        now.can = now.unarmed = 1;
        memcpy(&frame.head, record, sizeof(frame.head));
        for (hand = 0; hand < 2; hand++)
        {
            memcpy(&frame.hand[hand].grip, record + 7 + hand * 8, sizeof(frame.head));
            frame.hand[hand].tracked = 1;
            now.closed[hand] = record[14 + hand * 8] > 0.5f;
            now.pressed[hand] = now.closed[hand] && !held[hand];
            now.free[hand] = 1;
            held[hand] = now.closed[hand];
            waited[hand] = helmet.claim[hand];
        }
        vr_helmet_update(&helmet, &frame, &now, SECONDS);
        for (hand = 0; hand < 2; hand++)
            claims += waited[hand] <= 0.0f && helmet.claim[hand] > 0.0f;
        pulls += state != VR_HELMET_PULLED && helmet.state == VR_HELMET_PULLED;
        count++;
    }
    fclose(file);
    printf("%lu frames: %lu grips waited at the head, %lu pulled, %lu off\n", count, claims, pulls, helmet.offs);
    THAT(count > 1000);
}

/* bare hands draw from the shoulder, which is as near as the helmet's side */
static void case_draws(void)
{
    int side;

    for (side = 0; side < 2; side++)
    {
        start();
        settings.shoulder_full[side] = 1;
        place(side, side == LEFT ? -0.15f : 0.15f, -0.04f, 0.10f);
        frames(20);
        THAT(vr_helmet_at(&frame, side));
        grip(side, 1);
        frames(1);
        THAT(input.helmet.claim[side] == 0.0f);
        IS(input.shoulder_kind, VR_SHOULDER_DRAW);
        IS(input.shoulder_side, side);
        check_worn();
    }
    /* both hands at the head: the helmet's, with weapons at both shoulders */
    start();
    settings.shoulder_full[LEFT] = settings.shoulder_full[RIGHT] = 1;
    take_off();
    IS(input.helmet.offs, 1);
    IS(input.shoulder_grabs, 0);
    /* a hand that closed there alone and goes away waits no longer for the other */
    start();
    place(RIGHT, 0.12f, -0.02f, 0.03f);
    frames(20);
    grip(RIGHT, 1);
    frames(2);
    THAT(input.helmet.claim[RIGHT] > 0.0f);
    move(RIGHT, 0.1f, -0.2f, -0.2f, 6);
    THAT(input.helmet.claim[RIGHT] == 0.0f && !vr_helmet_grip(&input.helmet, RIGHT));
}

/* a live grenade in a hand (vr_catch.c), through the whole update */
static void case_live_grenade(void)
{
    int hand;

    for (hand = 0; hand < 2; hand++)
    {
        start();
        settings.catch_gone[LEFT] = settings.catch_gone[RIGHT] = 1;
        settings.catch_reach[hand] = 1;
        settings.touching[hand] = VR_TOUCH_FOE;
        grip(hand, 1);
        frames(1);
        THAT(input.caught.hand[hand].held);
        settings.catch_gone[hand] = settings.catch_reach[hand] = 0;
        /* the weapon's hand not seen, and so on_foot not known */
        frame.hand[RIGHT].tracked = 0;
        settings.on_foot = 0;
        frames(12);
        THAT(input.caught.hand[hand].held);
        frame.hand[RIGHT].tracked = 1;
        settings.on_foot = 1;
        frames(3);
        THAT(input.caught.hand[hand].held);
        /* a pause, the hands open at the menu: nothing leaves till play goes on */
        grip(hand, 0);
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        THAT(input.caught.hand[hand].held);
        IS(input.caught.throws[hand], 0);
        grip(hand, 1);
        frames(2);
        /* thrown by a foe: no blow; the trigger takes no second one from the chest */
        triggers(1);
        frames(1);
        IS(input.grenade_held[hand], VR_GRENADE_NONE);
        triggers(0);
        frames(90);
        move(hand, 0.0f, 0.1f, -0.6f, 12);
        THAT(input.melee_wait <= 0.0f);
        grip(hand, 0);
        frames(2);
        IS(input.caught.throws[hand], 1);
        THAT(input.caught.velocity[hand][2] < -2.0f);
        THAT(input.melee_wait <= 0.0f);
        /* a seat: gone */
        start();
        settings.catch_reach[hand] = 1;
        grip(hand, 1);
        frames(1);
        THAT(input.caught.hand[hand].held);
        settings.walking = settings.on_foot = 0;
        frames(1);
        THAT(!input.caught.hand[hand].held && !input.caught.throws[hand]);
    }
}

int main(int argc, char **argv)
{
    static struct { char const *name; void (*run)(void); } const cases[] = {
        { "off-on", case_off_on }, { "nod", case_nod }, { "other-uses", case_other_uses }, { "armed", case_armed },
        { "pass", case_pass }, { "return", case_return }, { "hung", case_hung }, { "never-stuck", case_never_stuck },
        { "hands-busy", case_hands_busy }, { "toggle", case_toggle }, { "lone-press", case_lone_press },
        { "draws", case_draws }, { "live-grenade", case_live_grenade },
        { "trace", case_trace },
    };
    unsigned int index;

    CHECK(argc == 2, "a case");
    for (index = 0; index < sizeof(cases) / sizeof(cases[0]); index++)
    {
        if (!strcmp(argv[1], cases[index].name))
        {
            cases[index].run();
            return 0;
        }
    }
    return 2;
}
