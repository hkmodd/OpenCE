/* the grenades on the chest (port/linux/src/vr_pouch.c), through the controllers' whole update (vr_input.c): taken
there by an empty hand's grip, thrown by each hand with its own swing, given back, passed, and never taken by a hand
that is at something else. With a trace's file, the grips a player's hands closed played over it (test_vr_pouch.py) */
#include "harness.h"
#include <math.h>
#include <stdlib.h>

#define VR_INPUT_HARNESS
#include "under_test.inc"

#define SECONDS (1.0f / 90.0f)
#define LEFT VR_HAND_LEFT
#define RIGHT VR_HAND_RIGHT

static struct vr_input input;
static struct vr_input_settings settings;
static struct vr_frame frame;
static struct vr_pad pad;

static void place(int hand, float right, float up, float back)
{
    frame.hand[hand].grip.position[0] = right;
    frame.hand[hand].grip.position[1] = up;
    frame.hand[hand].grip.position[2] = back;
    frame.hand[hand].aim = frame.hand[hand].grip;
}

/* on the chest (the neck is 0.10 under the eyes and 0.09 behind them): 0.14 out, 0.28 below, 0.08 ahead of it */
static void at_chest(int hand) { place(hand, hand == LEFT ? -0.14f : 0.14f, -0.38f, 0.01f); }

/* the hand where it is, pointing `up` of the way ahead (radians) */
static void point(int hand, float up)
{
    frame.hand[hand].aim.orientation[0] = sinf(0.5f * up);
    frame.hand[hand].aim.orientation[1] = frame.hand[hand].aim.orientation[2] = 0.0f;
    frame.hand[hand].aim.orientation[3] = cosf(0.5f * up);
}

/* raised beside the face, to throw */
static void raise(int hand) { place(hand, hand == LEFT ? -0.22f : 0.22f, -0.05f, 0.05f); }

static void hold(int hand, unsigned long buttons)
{
    frame.hand[hand].buttons = buttons;
    frame.hand[hand].trigger = buttons & VR_BUTTON_TRIGGER ? 1.0f : 0.0f;
    frame.hand[hand].squeeze = buttons & VR_BUTTON_GRIP ? 1.0f : 0.0f;
}

static void frames(int count)
{
    while (count-- > 0)
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
}

static void start(int left, int other)
{
    int hand;

    memset(&input, 0, sizeof(input));
    memset(&settings, 0, sizeof(settings));
    memset(&frame, 0, sizeof(frame));
    settings.gestures = settings.physical = settings.on_foot = settings.walking = settings.throw_gesture = 1;
    settings.drop = settings.dual = settings.places = 1;
    settings.punch_speed = VR_PUNCH_SPEED;
    settings.grenades = left;
    settings.grenades_other = other;
    vr_input_bindings_parse("", settings.bindings);
    frame.stereo = frame.focused = frame.controllers = 1;
    frame.head.orientation[3] = 1.0f;
    for (hand = 0; hand < VR_HAND_COUNT; hand++)
    {
        frame.hand[hand].tracked = 1;
        frame.hand[hand].grip.orientation[3] = 1.0f;
        place(hand, hand == LEFT ? -0.3f : 0.3f, -0.4f, -0.4f);
    }
    frames(30);
}

/* the hand closes at the chest */
static void take(int hand)
{
    at_chest(hand);
    point(hand, 1.4f);
    frames(30);
    hold(hand, VR_BUTTON_GRIP);
    frames(1);
}

/* one frame of the hand's swing, ahead and up (metres a second) */
static void swing(int hand, float ahead, float up)
{
    frame.hand[hand].grip.position[2] -= ahead * SECONDS;
    frame.hand[hand].grip.position[1] += up * SECONDS;
    frame.hand[hand].aim = frame.hand[hand].grip;
}

static float speed_of(int hand)
{
    float const *v = input.throw_velocity[hand];

    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

int main(int argc, char **argv)
{
    const char *case_name = argc > 1 ? argv[1] : "";
    int index;

    CASE("both") {
        /* two empty hands: one each, thrown in the same frame, each its own way and as hard as its own arm */
        start(2, 0);
        take(LEFT);
        CHECK(input.grenade_held[LEFT] == VR_GRENADE_GRIP && !input.grenade_held[RIGHT] && input.grenades_taken == 1,
            "the left hand takes one, alone");
        take(RIGHT);
        CHECK(input.grenade_held[RIGHT] == VR_GRENADE_GRIP && input.grenades_taken == 2, "and the right one");
        for (index = 0; index < 40; index++)
        {
            swing(LEFT, -0.6f, 0.4f);
            swing(RIGHT, -0.6f, 0.4f);
            frames(1);
        }
        CHECK(!input.throws, "wound up: not thrown");
        for (index = 0; index < 18; index++)
        {
            swing(LEFT, 3.0f, 0.5f);
            swing(RIGHT, 2.2f, -0.5f);
            frames(1);
        }
        hold(LEFT, 0);
        hold(RIGHT, 0);
        frames(1);
        CHECK(input.hand_throws[LEFT] == 1 && input.hand_throws[RIGHT] == 1 && input.throws == 2,
            "both thrown in one frame (%lu, %lu)", input.hand_throws[LEFT], input.hand_throws[RIGHT]);
        CHECK(input.throw_velocity[LEFT][1] > 0.2f && input.throw_velocity[RIGHT][1] < -0.2f && speed_of(LEFT) > speed_of(RIGHT) + 0.4f,
            "each hand's own swing (%f, %f)", (double)speed_of(LEFT), (double)speed_of(RIGHT));
        CHECK(input.throw_place[LEFT][0] < 0.0f && input.throw_place[RIGHT][0] > 0.0f, "from its own place");
        CHECK(!pad.analog[VR_PAD_LEFT_TRIGGER], "the game's button is not pressed");
        settings.grenades = 0;
        frames(30);
        CHECK(input.throws == 2 && !input.grenades_back[LEFT] && !input.grenades_back[RIGHT], "once each");
    }
    else CASE("count") {
        /* one left: one hand has it, the other hand finds none, by its grip or by the button */
        start(1, 0);
        take(LEFT);
        take(RIGHT);
        CHECK(input.grenade_held[LEFT] && !input.grenade_held[RIGHT], "one grenade, one hand");
        hold(RIGHT, 0);
        frames(5);
        hold(RIGHT, VR_BUTTON_TRIGGER);
        frames(5);
        CHECK(!input.grenade_held[RIGHT] && input.grenades_taken == 1, "nor by the button");
        hold(RIGHT, 0);
        /* its player dies: gone from the hand, not thrown, and the closed hand takes nothing else */
        settings.grenades = 0;
        frames(1);
        CHECK(!input.grenade_held[LEFT] && !input.throws && input.pouch.hand[LEFT].spent, "none left: none in the hand");
        settings.grenades = 1;
        frames(10);
        CHECK(!input.grenade_held[LEFT], "a hand that stays closed takes none");
        /* the triggers of two empty hands, raised, take two, of two */
        start(2, 0);
        raise(LEFT);
        raise(RIGHT);
        hold(LEFT, VR_BUTTON_TRIGGER);
        hold(RIGHT, VR_BUTTON_TRIGGER);
        frames(2);
        CHECK(input.grenade_held[LEFT] == VR_GRENADE_BUTTON && input.grenade_held[RIGHT] == VR_GRENADE_BUTTON,
            "by the triggers, beside the face");
    }
    else CASE("fist") {
        /* a fist closed grip first: its trigger takes none, and it strikes */
        start(2, 0);
        raise(RIGHT);
        frames(30);
        hold(RIGHT, VR_BUTTON_GRIP);
        frames(30);
        hold(RIGHT, VR_BUTTON_GRIP | VR_BUTTON_TRIGGER);
        frames(5);
        CHECK(!input.grenade_held[RIGHT] && !input.grenades_taken && input.punch_calm <= 0.0f, "a fist takes none");
        /* its grip opened with the trigger still held: not pulled again, none */
        hold(RIGHT, VR_BUTTON_TRIGGER);
        frames(5);
        CHECK(!input.grenades_taken, "nor as its grip opens");
        /* all at once, in one frame */
        start(2, 0);
        raise(RIGHT);
        hold(RIGHT, VR_BUTTON_GRIP | VR_BUTTON_TRIGGER);
        frames(3);
        CHECK(!input.grenades_taken, "nor one clenched at once");
        /* the trigger a tenth of a second before the grip, in a swing: back, nothing thrown, a punch as before */
        start(2, 0);
        raise(RIGHT);
        frames(30);
        for (index = 0; index < 9; index++)
        {
            hold(RIGHT, VR_BUTTON_TRIGGER);
            swing(RIGHT, 3.0f, 0.5f);
            frames(1);
        }
        CHECK(input.grenade_held[RIGHT] == VR_GRENADE_BUTTON && input.punch_calm > 0.0f, "held till the grip closes");
        for (index = 0; index < 9; index++)
        {
            hold(RIGHT, VR_BUTTON_TRIGGER | VR_BUTTON_GRIP);
            swing(RIGHT, 3.0f, 0.5f);
            frames(1);
            CHECK(!input.grenade_held[RIGHT] && input.punch_calm <= 0.0f, "a clenched fist's goes back");
        }
        hold(RIGHT, 0);
        frames(2);
        CHECK(!input.throws && input.grenades_back[RIGHT] == 1, "not thrown (%lu)", input.throws);
        /* later than that the hand holds a grenade, however it holds it */
        start(2, 0);
        raise(RIGHT);
        hold(RIGHT, VR_BUTTON_TRIGGER);
        frames(20);
        hold(RIGHT, VR_BUTTON_TRIGGER | VR_BUTTON_GRIP);
        frames(5);
        CHECK(input.grenade_held[RIGHT] == VR_GRENADE_BUTTON && input.punch_calm > 0.0f, "a grenade held a while stays");
        /* at the chest it is a hand that takes one, whichever closes first */
        start(2, 0);
        at_chest(RIGHT);
        point(RIGHT, 1.4f);
        frames(30);
        hold(RIGHT, VR_BUTTON_TRIGGER);
        frames(3);
        hold(RIGHT, VR_BUTTON_TRIGGER | VR_BUTTON_GRIP);
        frames(3);
        CHECK(input.grenade_held[RIGHT] == VR_GRENADE_GRIP, "at the chest the grip has it");
        hold(RIGHT, VR_BUTTON_GRIP);
        frames(10);
        CHECK(input.grenade_held[RIGHT] == VR_GRENADE_GRIP && input.grenades_taken == 1, "and keeps it with the trigger open");
        /* a grenade on another button: the fist's trigger is not it */
        start(2, 0);
        CHECK(!vr_input_bindings_parse("off.lower=throw_grenade", settings.bindings), "bound");
        hold(LEFT, VR_BUTTON_GRIP);
        frames(5);
        hold(LEFT, VR_BUTTON_GRIP | VR_BUTTON_LOWER);
        frames(5);
        CHECK(input.grenade_held[LEFT] == VR_GRENADE_BUTTON, "another button takes one with the grip closed");
    }
    else CASE("kinds") {
        /* one of the kind chosen and one of the other: each hand its own kind, kept when another is chosen */
        start(1, 1);
        settings.grenade_type = 1;
        take(LEFT);
        CHECK(input.pouch.hand[LEFT].type == 1, "the kind chosen (%d)", input.pouch.hand[LEFT].type);
        take(RIGHT);
        CHECK(input.grenade_held[RIGHT] && input.pouch.hand[RIGHT].type == 0, "used up: the other kind");
        settings.grenade_type = 0;
        frames(5);
        CHECK(input.grenade_held[LEFT] && input.grenade_held[RIGHT] && input.pouch.hand[LEFT].type == 1,
            "another kind chosen: the hands keep theirs");
        for (index = 0; index < 18; index++)
        {
            swing(LEFT, 3.0f, 0.5f);
            frames(1);
        }
        hold(LEFT, 0);
        frames(1);
        CHECK(input.hand_throws[LEFT] == 1 && input.throw_type[LEFT] == 1, "thrown as it is (%d)", input.throw_type[LEFT]);
    }
    else CASE("back") {
        /* opened without a swing it goes home; at the chest too, however fast the hand came there */
        start(2, 0);
        take(LEFT);
        for (index = 0; index < 60; index++)
        {
            swing(LEFT, 0.5f, 0.0f);
            frames(1);
        }
        hold(LEFT, 0);
        frames(1);
        CHECK(!input.throws && input.grenades_back[LEFT] == 1 && !input.grenade_held[LEFT], "opened slowly: given back");
        take(LEFT);
        CHECK(input.grenade_held[LEFT], "and taken again");
        place(LEFT, -0.14f, -0.38f, -0.35f);
        frames(30);
        for (index = 0; index < 12; index++)
        {
            swing(LEFT, -2.7f, 0.0f);
            frames(1);
        }
        CHECK(input.throw_peak_speed[LEFT] > VR_THROW_SPEED, "(the hand came fast: %f)", (double)input.throw_peak_speed[LEFT]);
        frames(6);
        hold(LEFT, 0);
        frames(1);
        CHECK(!input.throws && input.grenades_back[LEFT] == 2, "put back at the chest: not thrown (%lu)", input.throws);
    }
    else CASE("live") {
        /* its trigger pulled in the hand that grips it: it falls live from a hand that only opens; pulled again, safe */
        start(2, 0);
        take(LEFT);
        place(LEFT, -0.2f, -0.5f, -0.4f);
        frames(150);
        hold(LEFT, VR_BUTTON_GRIP | VR_BUTTON_TRIGGER);
        frames(3);
        CHECK(input.pouch.hand[LEFT].live && input.grenade_held[LEFT] == VR_GRENADE_GRIP, "live");
        hold(LEFT, VR_BUTTON_GRIP);
        frames(3);
        CHECK(input.grenade_held[LEFT] && !input.throws, "its trigger let go: still held");
        hold(LEFT, 0);
        frames(1);
        CHECK(input.hand_throws[LEFT] == 1 && speed_of(LEFT) < 0.2f, "it falls from the open hand (%f)", (double)speed_of(LEFT));
        take(LEFT);
        CHECK(!input.pouch.hand[LEFT].live, "the next one is safe");
        place(LEFT, -0.2f, -0.5f, -0.4f);
        frames(150);
        for (index = 0; index < 4; index++)
        {
            hold(LEFT, VR_BUTTON_GRIP | (index & 1 ? 0 : VR_BUTTON_TRIGGER));
            frames(3);
        }
        hold(LEFT, 0);
        frames(1);
        CHECK(input.throws == 1 && input.grenades_back[LEFT] == 1, "made safe again: given back");
        /* live, but opened at the chest: home */
        take(LEFT);
        hold(LEFT, VR_BUTTON_GRIP | VR_BUTTON_TRIGGER);
        frames(3);
        hold(LEFT, 0);
        frames(1);
        CHECK(input.throws == 1 && input.grenades_back[LEFT] == 2, "at the chest: no live one at the player's feet");
    }
    else CASE("pass") {
        /* the right hand closes on the left one's grenade: its own now, and the left hand, still closed, is for nothing
        else till it opens (no hook, no weapon from the shoulder) */
        start(2, 0);
        settings.hook = 1;
        take(LEFT);
        place(LEFT, -0.05f, -0.4f, -0.45f);
        place(RIGHT, 0.05f, -0.4f, -0.45f);
        frames(30);
        hold(RIGHT, VR_BUTTON_GRIP);
        frames(1);
        CHECK(!input.grenade_held[LEFT] && input.grenade_held[RIGHT] == VR_GRENADE_GRIP && input.pouch.passes == 1 &&
            input.grenades_taken == 2, "passed");
        CHECK(!input.throws && !input.grenades_back[LEFT], "neither thrown nor given back");
        place(LEFT, -0.3f, -0.3f, -0.5f);
        frames(30);
        CHECK(!input.hook[LEFT].ready, "the hand that gave it aims no hook");
        settings.shoulder_full[LEFT] = 1;
        place(LEFT, -0.18f, -0.1f, 0.1f);
        frames(20);
        CHECK(!input.holding, "nor draws");
        hold(LEFT, 0);
        frames(2);
        settings.shoulder_full[LEFT] = 0;
        place(LEFT, -0.3f, -0.3f, -0.5f);
        frames(5);
        hold(LEFT, VR_BUTTON_GRIP);
        frames(20);
        CHECK(input.hook[LEFT].ready, "opened and closed again: the hook's");
        /* too far apart: not passed */
        start(1, 0);
        take(LEFT);
        place(LEFT, -0.15f, -0.4f, -0.45f);
        place(RIGHT, 0.15f, -0.4f, -0.45f);
        frames(30);
        hold(RIGHT, VR_BUTTON_GRIP);
        frames(2);
        CHECK(input.grenade_held[LEFT] && !input.grenade_held[RIGHT], "0.3 m apart: kept");
    }
    else CASE("busy") {
        /* a hand at anything else at the chest takes no grenade: the weapon's hand, the one that holds the weapon too, one
        with a magazine, one at work on a reload, one in a seat; nor by another's rules a second */
        start(2, 0);
        settings.weapon = 1;
        input.holding = 1;
        take(RIGHT);
        CHECK(!input.grenade_held[RIGHT] && input.gripped, "the weapon's hand grips its weapon");
        start(2, 0);
        settings.weapon = 1;
        input.holding = 1;
        settings.reload = VR_RELOAD_BEGUN;
        take(LEFT);
        CHECK(!input.grenade_held[LEFT], "a reload begun: none");
        settings.reload = 0;
        hold(LEFT, 0);
        frames(2);
        take(LEFT);
        CHECK(input.grenade_held[LEFT] && input.holding, "the reload done, the weapon in the other hand: one");
        hold(LEFT, 0);
        frames(2);
        settings.grab_reach[LEFT] = 1;
        take(LEFT);
        CHECK(input.grenade_held[LEFT] && !input.grab_requests, "nor the weapon at its feet too");
        settings.grab_reach[LEFT] = 0;
        /* and that hand near the weapon is not its other hold, nor takes a magazine at the hip */
        place(RIGHT, 0.1f, -0.4f, -0.3f);
        place(LEFT, 0.1f, -0.38f, -0.5f);
        frames(60);
        CHECK(input.hold == VR_HELD_ONE && !input.supporting, "a grenade in the hand: it does not take the weapon");
        settings.reload_gesture = settings.can_reload[VR_ROLE_MAIN] = 1;
        place(LEFT, -0.25f, -0.7f, 0.0f);
        frames(5);
        CHECK(!input.magazine, "nor a magazine");
        start(2, 0);
        settings.on_foot = settings.walking = 0;
        settings.seated = 1;
        take(LEFT);
        CHECK(!input.grenade_held[LEFT], "in a seat: none");
        start(2, 2);
        settings.drop = 0;
        take(LEFT);
        take(RIGHT);
        CHECK(input.grenade_held[LEFT] && !input.grenade_held[RIGHT], "by another's rules one at a time");
        for (index = 0; index < 18; index++)
        {
            swing(LEFT, 3.0f, 0.5f);
            frames(1);
        }
        hold(LEFT, 0);
        frames(2);
        CHECK(input.throws == 1 && pad.analog[VR_PAD_LEFT_TRIGGER] == 255, "and the game throws it: its button pressed");
    }
    else CASE("caught") {
        /* a live grenade comes at the hand: the grip is the catch's, though it closed at the chest */
        start(2, 0);
        at_chest(LEFT);
        point(LEFT, 1.4f);
        settings.catch_reach[LEFT] = 1;
        hold(LEFT, VR_BUTTON_GRIP);
        frames(2);
        CHECK(input.caught.hand[LEFT].held && !input.grenade_held[LEFT] && !input.grenades_taken, "the live one, not the chest's");
        CHECK(vr_grip_taken(&input, LEFT) && !vr_grip_taken(&input, RIGHT), "that grip is for nothing else");
        settings.catch_reach[LEFT] = 0;
        hold(LEFT, VR_BUTTON_GRIP | VR_BUTTON_TRIGGER);
        frames(20);
        CHECK(!input.grenades_taken && !pad.analog[VR_PAD_LEFT_TRIGGER], "nor is its trigger");
        hold(LEFT, VR_BUTTON_GRIP);
        for (index = 0; index < 18; index++)
        {
            swing(LEFT, 3.0f, 0.5f);
            frames(1);
        }
        hold(LEFT, 0);
        frames(1);
        CHECK(input.caught.throws[LEFT] == 1 && !input.throws, "thrown back, none of the player's own");
        CHECK(input.caught.velocity[LEFT][2] < -2.0f && input.caught.velocity[LEFT][1] > 0.2f, "as the arm swung (%f)",
            (double)input.caught.velocity[LEFT][2]);
        /* in a hand with a weapon, none */
        start(2, 0);
        input.holding = 1;
        settings.catch_reach[RIGHT] = 1;
        hold(RIGHT, VR_BUTTON_GRIP);
        frames(2);
        CHECK(!input.caught.hand[RIGHT].held, "not in the hand that holds a weapon");
    }
    else CASE("elsewhere") {
        /* where the hands go for other things: the magazines, the weapon's fore-end, the hook, the shoulders */
        static float const places[][3] = { { -0.25f, -0.62f, 0.05f }, { -0.18f, -0.66f, -0.05f }, { -0.1f, -0.35f, -0.35f },
            { -0.2f, -0.2f, -0.3f }, { -0.18f, -0.12f, 0.08f }, { -0.35f, -0.4f, -0.05f }, { 0.1f, -0.38f, 0.01f },
            { -0.14f, -0.38f, 0.2f } };

        for (index = 0; index < (int)(sizeof(places) / sizeof(places[0])); index++)
        {
            start(2, 0);
            place(LEFT, places[index][0], places[index][1], places[index][2]);
            point(LEFT, 1.4f);
            frames(30);
            CHECK(!input.pouch.touches, "place %d: not touched", index);
            hold(LEFT, VR_BUTTON_GRIP);
            frames(2);
            CHECK(!input.grenade_held[LEFT], "place %d: none taken", index);
        }
        /* a controller held to the chest, its grip 0.18 m before the neck */
        start(2, 0);
        place(LEFT, -0.14f, -0.38f, -0.09f);
        point(LEFT, 1.4f);
        hold(LEFT, VR_BUTTON_GRIP);
        frames(2);
        CHECK(input.grenade_held[LEFT], "held to the chest: one taken");
        /* and from the head turned away and bent down, the chest is where the body has it */
        for (index = 0; index < 2; index++)
        {
            start(2, 0);
            frame.head.orientation[0] = -sinf(0.35f);
            frame.head.orientation[3] = cosf(0.35f);
            /* (bent down 40 degrees the eyes go 0.06 ahead and 0.05 down) */
            place(LEFT, -0.14f, index ? -0.62f : -0.36f, 0.06f);
            point(LEFT, 1.4f);
            frames(30);
            hold(LEFT, VR_BUTTON_GRIP);
            frames(1);
            CHECK((input.grenade_held[LEFT] != 0) == !index, "bent down, at the %s", index ? "belt" : "chest");
        }
    }
    else CASE("feel") {
        /* felt as a slow hand comes to them, once; not as an arm swings past, nor with none left */
        start(2, 0);
        at_chest(LEFT);
        point(LEFT, 1.4f);
        frames(60);
        CHECK(input.pouch.touches == 1 && input.pouch.touch_hand == LEFT, "felt once (%lu)", input.pouch.touches);
        place(LEFT, -0.14f, -0.7f, 0.01f);
        frames(20);
        for (index = 0; index < 30; index++)
        {
            swing(LEFT, 0.0f, 2.0f);
            point(LEFT, 1.4f);
            frames(1);
        }
        CHECK(input.pouch.touches == 1, "an arm swung past: not felt (%lu)", input.pouch.touches);
        start(0, 0);
        at_chest(LEFT);
        point(LEFT, 1.4f);
        frames(60);
        CHECK(!input.pouch.touches, "none left: not felt");
    }
    else CASE("pointing") {
        /* an evening's fists at the chest, which pointed ahead: none taken nor felt, and the trigger, the hook's, makes
        none live; one turned up, or across, takes */
        static float const ups[] = { -0.4f, 0.0f, 0.5f, 0.85f };
        static float const turned[] = { 1.0f, 1.4f, 2.0f };

        for (index = 0; index < (int)(sizeof(ups) / sizeof(ups[0])); index++)
        {
            start(2, 0);
            at_chest(LEFT);
            point(LEFT, ups[index]);
            frames(40);
            hold(LEFT, VR_BUTTON_GRIP);
            frames(20);
            hold(LEFT, VR_BUTTON_GRIP | VR_BUTTON_TRIGGER);
            frames(20);
            hold(LEFT, 0);
            frames(5);
            CHECK(!input.pouch.touches && !input.grenades_taken && !input.throws, "pointing %f up: a fist", (double)ups[index]);
        }
        for (index = 0; index < (int)(sizeof(turned) / sizeof(turned[0])); index++)
        {
            start(2, 0);
            at_chest(LEFT);
            point(LEFT, turned[index]);
            hold(LEFT, VR_BUTTON_GRIP);
            frames(2);
            CHECK(input.grenade_held[LEFT] == VR_GRENADE_GRIP, "turned %f up: taken", (double)turned[index]);
        }
        start(2, 0);
        at_chest(LEFT);
        frame.hand[LEFT].aim.orientation[1] = -sinf(0.7f);
        frame.hand[LEFT].aim.orientation[3] = cosf(0.7f);
        hold(LEFT, VR_BUTTON_GRIP);
        frames(2);
        CHECK(input.grenade_held[LEFT] == VR_GRENADE_GRIP, "turned across: taken");
        /* ahead is where the head faces: turned about with the whole body, a fist still */
        start(2, 0);
        frame.head.orientation[1] = frame.hand[LEFT].aim.orientation[1] = 1.0f;
        frame.head.orientation[3] = frame.hand[LEFT].aim.orientation[3] = 0.0f;
        frame.hand[LEFT].grip.position[0] = 0.14f;
        frame.hand[LEFT].grip.position[1] = -0.38f;
        frame.hand[LEFT].grip.position[2] = -0.01f;
        hold(LEFT, VR_BUTTON_GRIP);
        frames(2);
        CHECK(vr_pouch_at(&frame, LEFT) && !input.grenade_held[LEFT], "facing the other way: a fist");
    }
    else CASE("raised") {
        /* the trigger's grenade: in a hand beside the face alone, where an evening's quick throws began */
        static float const beside[][3] = { { -0.15f, -0.1f, 0.0f }, { -0.3f, 0.1f, 0.15f }, { -0.22f, -0.2f, -0.2f } };
        static float const else_where[][3] = { { -0.2f, -0.45f, -0.3f }, { -0.25f, -0.7f, 0.0f }, { -0.2f, -0.1f, -0.45f },
            { -0.14f, -0.38f, 0.01f }, { 0.2f, -0.05f, 0.05f }, { -0.7f, -0.1f, 0.0f } };

        for (index = 0; index < (int)(sizeof(beside) / sizeof(beside[0])); index++)
        {
            start(2, 0);
            place(LEFT, beside[index][0], beside[index][1], beside[index][2]);
            hold(LEFT, VR_BUTTON_TRIGGER);
            frames(2);
            CHECK(input.grenade_held[LEFT] == VR_GRENADE_BUTTON, "beside the face (%d): one", index);
        }
        for (index = 0; index < 18; index++)
        {
            swing(LEFT, 3.0f, 0.5f);
            frames(1);
        }
        CHECK(input.grenade_held[LEFT], "held as it swings ahead");
        hold(LEFT, 0);
        frames(1);
        CHECK(input.hand_throws[LEFT] == 1 && speed_of(LEFT) > 2.5f, "and thrown (%f)", (double)speed_of(LEFT));
        for (index = 0; index < (int)(sizeof(else_where) / sizeof(else_where[0])); index++)
        {
            start(2, 0);
            place(LEFT, else_where[index][0], else_where[index][1], else_where[index][2]);
            hold(LEFT, VR_BUTTON_TRIGGER);
            frames(10);
            CHECK(!input.grenades_taken && !input.throws && !pad.analog[VR_PAD_LEFT_TRIGGER], "elsewhere (%d): none", index);
        }
    }
    else CASE("toggle") {
        /* toggled grips: a press takes, the next lets go */
        start(2, 0);
        settings.grip_toggle = 1;
        take(LEFT);
        hold(LEFT, 0);
        frames(10);
        CHECK(input.grenade_held[LEFT] == VR_GRENADE_GRIP, "held with the grip let go");
        for (index = 0; index < 18; index++)
        {
            swing(LEFT, 3.0f, 0.5f);
            frames(1);
        }
        hold(LEFT, VR_BUTTON_GRIP);
        frames(1);
        CHECK(input.hand_throws[LEFT] == 1 && !input.grenade_held[LEFT], "thrown by the next press");
        /* let go of at the magazines: that press takes none */
        start(2, 0);
        settings.weapon = settings.reload_gesture = settings.can_reload[VR_ROLE_MAIN] = 1;
        input.holding = 1;
        settings.grip_toggle = 1;
        take(LEFT);
        hold(LEFT, 0);
        place(LEFT, -0.25f, -0.7f, 0.0f);
        frames(150);
        hold(LEFT, VR_BUTTON_GRIP);
        frames(1);
        CHECK(!input.grenade_held[LEFT] && !input.magazine, "its press does nothing else");
        hold(LEFT, 0);
        frames(3);
        hold(LEFT, VR_BUTTON_GRIP);
        frames(1);
        CHECK(input.magazine, "the next one takes a magazine");
    }
    else CASE("trace") {
        /* a player's evening: a line a grip closed (the hand, the head's pose, the hand's) */
        FILE *file = getenv("OPENCE_VR_PRESSES") ? fopen(getenv("OPENCE_VR_PRESSES"), "rb") : NULL;
        float line[15];
        long presses = 0, taken = 0;

        CHECK(file != NULL, "the presses' file");
        while (fread(line, sizeof(line), 1, file) == 1)
        {
            int hand = line[0] != 0.0f;

            memcpy(frame.head.position, line + 1, sizeof(float[3]));
            memcpy(frame.head.orientation, line + 4, sizeof(float[4]));
            memcpy(frame.hand[hand].grip.position, line + 8, sizeof(float[3]));
            memcpy(frame.hand[hand].grip.orientation, line + 11, sizeof(float[4]));
            frame.hand[hand].tracked = 1;
            presses++;
            if (vr_pouch_at(&frame, hand))
            {
                taken++;
                printf("press %ld: hand %d at the chest\n", presses, hand);
            }
        }
        fclose(file);
        printf("%ld grips closed, %ld at the chest\n", presses, taken);
    }
    else return 2;
    return 0;
}
