/* the headset's controllers as the game's controller (port/linux/src/vr_input.c): the buttons in the game and the
menus, their bindings, the menu button's short and long presses, the stick's turns, the gestures, the hand-over of
the weapon, both hands on it (a pistol's support, a rifle's foregrip), where a hand points, the rumble in the hands
and the menus' pointer */
#include "harness.h"
#include <math.h>

#define VR_INPUT_HARNESS
#include "under_test.inc"

#define SECONDS (1.0f / 90.0f)

static int close_to(float a, float b, float tolerance) { return fabsf(a - b) <= tolerance; }

static struct vr_input_settings settings_of(int left_handed, float snap_angle, int gestures)
{
    struct vr_input_settings settings;

    memset(&settings, 0, sizeof(settings));
    settings.left_handed = left_handed;
    settings.snap_angle = snap_angle;
    settings.turn_rate = 2.0f;
    settings.gestures = gestures;
    settings.move_turn = 0;
    settings.move_toward = VR_MOVE_HEAD;
    settings.walking = 1;
    settings.crouch_toggle = 0;
    settings.punch_speed = VR_PUNCH_SPEED;
    /* (each hand touches something to strike; the weapon's way ahead) */
    settings.touching[VR_HAND_LEFT] = settings.touching[VR_HAND_RIGHT] = VR_TOUCH_ANY;
    settings.strike_way[VR_HAND_LEFT][2] = settings.strike_way[VR_HAND_RIGHT][2] = -1.0f;
    settings.seat_stick = 0;
    settings.drive = 0;
    settings.handles = 0;
    settings.turret = 0;
    settings.wheel = settings.sticks = 0;
    settings.stick_push[0] = settings.stick_push[1] = 0.0f;
    settings.seat_switch = 0;
    settings.room = 0;
    settings.room_offset[0] = settings.room_offset[1] = 0;
    settings.aim_pitch = 0;
    /* (a rifle: the other hand's place 35 cm ahead) */
    settings.weapon = 1;
    settings.off_place[0] = settings.off_place[1] = 0.0f;
    settings.off_place[2] = -0.35f;
    settings.throw_gesture = 0;
    settings.grenades = 1;
    settings.bare_hands = 0;
    settings.grab_reach[VR_HAND_LEFT] = settings.grab_reach[VR_HAND_RIGHT] = 0;
    settings.board_reach[VR_HAND_LEFT] = settings.board_reach[VR_HAND_RIGHT] = 0;
    settings.physical = 0;
    settings.grip_toggle = 0;
    settings.on_foot = 1;
    settings.seated = 0;
    settings.shoulder_full[VR_HAND_LEFT] = settings.shoulder_full[VR_HAND_RIGHT] = 0;
    settings.drop = 0;
    settings.dual = 0;
    settings.places = 0;
    settings.talk_gesture = 0;
    settings.reload_gesture = 0;
    settings.can_reload[VR_ROLE_MAIN] = settings.can_reload[VR_ROLE_OFF] = 0;
    settings.hip_holsters = 0;
    settings.pull_target[VR_HAND_LEFT] = settings.pull_target[VR_HAND_RIGHT] = 0;
    vr_input_bindings_parse("", settings.bindings);
    return settings;
}

/* a frame with the head at the origin, looking ahead, and both hands tracked before it */
/* a thumb's value as the game reads it (input_xbox.c's fix_dead_zone) */
static int game_reads(int thumb)
{
    return thumb > 9000 ? (thumb - 9000) * 32767 / (32767 - 9000) : thumb < -9000 ? (thumb + 9000) * 32767 / (32767 - 9000) : 0;
}

static void frame_of(struct vr_frame *frame)
{
    int hand;

    memset(frame, 0, sizeof(*frame));
    frame->stereo = frame->focused = frame->controllers = 1;
    frame->head.orientation[3] = 1;
    for (hand = 0; hand < VR_HAND_COUNT; hand++)
    {
        frame->hand[hand].tracked = 1;
        frame->hand[hand].grip.position[0] = hand == VR_HAND_LEFT ? -0.2f : 0.2f;
        frame->hand[hand].grip.position[1] = -0.35f;
        frame->hand[hand].grip.position[2] = -0.35f;
        frame->hand[hand].grip.orientation[3] = 1;
        frame->hand[hand].aim = frame->hand[hand].grip;
    }
}

/* the hand at a shoulder (VR_HAND_LEFT, VR_HAND_RIGHT) of a head at the origin, looking ahead */
static void at_shoulder(struct vr_frame *frame, int hand, int side)
{
    frame->hand[hand].grip.position[0] = side == VR_HAND_LEFT ? -0.18f : 0.18f;
    frame->hand[hand].grip.position[1] = -0.25f;
    frame->hand[hand].grip.position[2] = 0.05f;
}

/* ... and at a hip */
static void at_hip(struct vr_frame *frame, int hand, int side)
{
    frame->hand[hand].grip.position[0] = side == VR_HAND_LEFT ? -0.25f : 0.25f;
    frame->hand[hand].grip.position[1] = -0.7f;
    frame->hand[hand].grip.position[2] = 0.0f;
}

/* a turn of `yaw` radians to the left */
static void yawed(float yaw, float out[4])
{
    out[0] = out[2] = 0;
    out[1] = sinf(yaw * 0.5f);
    out[3] = cosf(yaw * 0.5f);
}

static void gameplay_buttons(int left_handed)
{
    struct vr_input input;
    struct vr_input_settings settings = settings_of(left_handed, 0.5f, 0);
    struct vr_frame frame;
    struct vr_pad pad;
    int main_hand = left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT, off_hand = !main_hand;

    memset(&input, 0, sizeof(input));
    frame_of(&frame);
    frame.hand[main_hand].trigger = 1.0f;
    frame.hand[off_hand].trigger = 0.5f;
    frame.hand[main_hand].buttons = VR_BUTTON_LOWER | VR_BUTTON_UPPER | VR_BUTTON_GRIP | VR_BUTTON_STICK;
    frame.hand[off_hand].buttons = VR_BUTTON_LOWER | VR_BUTTON_UPPER | VR_BUTTON_GRIP | VR_BUTTON_STICK;
    frame.hand[off_hand].stick[0] = 0.5f;
    frame.hand[off_hand].stick[1] = -1.0f;
    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
    CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255, "the main trigger fires (%d)", pad.analog[VR_PAD_RIGHT_TRIGGER]);
    CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 128, "the off trigger throws, as far as pulled (%d)",
        pad.analog[VR_PAD_LEFT_TRIGGER]);
    CHECK(pad.analog[VR_PAD_A] == 255 && pad.analog[VR_PAD_X] == 255 && pad.analog[VR_PAD_B] == 255,
        "the main hand's lower button jumps, its upper acts and reloads, its grip strikes");
    CHECK(pad.analog[VR_PAD_BLACK] == 255 && pad.analog[VR_PAD_Y] == 255,
        "the off hand's lower button switches grenades, its upper weapons");
    CHECK(pad.analog[VR_PAD_WHITE] == 255, "without gestures, the off grip is the flashlight");
    CHECK((pad.buttons & (VR_PAD_RIGHT_THUMB | VR_PAD_LEFT_THUMB)) == (VR_PAD_RIGHT_THUMB | VR_PAD_LEFT_THUMB),
        "the main stick's click zooms, the off stick's crouches");
    CHECK(!(pad.buttons & (VR_PAD_START | VR_PAD_BACK)), "no Start or Back");
    /* (as the game would read the stick, a full push at most: 0.311 and 1 by its dead zone, a length of 1.047) */
    CHECK(abs(game_reads(pad.thumb[0]) - 9722) < 20 && abs(game_reads(pad.thumb[1]) + 31291) < 20, "the off stick moves (%d, %d)",
        game_reads(pad.thumb[0]), game_reads(pad.thumb[1]));
    CHECK(pad.thumb[2] == 0 && pad.thumb[3] == 0, "the right stick stays still (the turn is the heading's)");

    /* the main hand alone presses nothing of the off hand's */
    frame_of(&frame);
    frame.hand[main_hand].trigger = 1.0f;
    frame.hand[main_hand].buttons = VR_BUTTON_LOWER;
    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
    CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 0 && pad.analog[VR_PAD_BLACK] == 0, "the main hand throws nothing");
    CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255 && pad.analog[VR_PAD_A] == 255, "but fires and jumps");
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    struct vr_input input;
    struct vr_input_settings settings;
    struct vr_frame frame;
    struct vr_pad pad;
    int index;

    CASE("gameplay") {
        gameplay_buttons(0);
        gameplay_buttons(1);
        return 0;
    }
    CASE("move") {
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        /* the hand aims a quarter turn right of the head: ahead of the head is the game's left */
        settings.move_turn = 1.5707963f;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].stick[1] = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[0] == -32767 && abs(pad.thumb[1]) <= 1, "forward is the game's left (%d, %d)", pad.thumb[0],
            pad.thumb[1]);
        frame.hand[VR_HAND_LEFT].stick[0] = 1.0f;
        frame.hand[VR_HAND_LEFT].stick[1] = 0.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(abs(pad.thumb[0]) <= 1 && pad.thumb[1] == 32767, "right of the head is the game's forward (%d, %d)",
            pad.thumb[0], pad.thumb[1]);
        /* wherever the weapon points, the push the game reads goes where the stick does, as far: its dead zone is the
           stick's, not each part's of what is turned */
        frame.hand[VR_HAND_LEFT].stick[0] = 0.0f;
        for (index = 0; index < 72; index++)
        {
            float length;
            int full = index & 1, ahead, right;

            settings.move_turn = (float)index * 0.0872665f;
            frame.hand[VR_HAND_LEFT].stick[1] = full ? 1.0f : 0.6f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            right = game_reads(pad.thumb[0]);
            ahead = game_reads(pad.thumb[1]);
            length = sqrtf((float)right * right + (float)ahead * ahead);
            CHECK(fabsf(length - (full ? 32767.0f : 14698.0f)) < 60, "as far (%d: %f)", index, length);
            CHECK(fabsf(right + length * sinf(settings.move_turn)) < 60 &&
                fabsf(ahead - length * cosf(settings.move_turn)) < 60, "and that way (%d: %d, %d)", index, right, ahead);
        }
        frame.hand[VR_HAND_LEFT].stick[1] = 0.2f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[0] == 0 && pad.thumb[1] == 0, "a stick in its dead zone is still");
        /* and how far the weapon has turned since, for vr_view.c to finish the turn */
        CHECK(input.moved_turn_valid && input.moved_turn == settings.move_turn, "the turn it was turned by is kept");
        settings.move_toward = VR_MOVE_WEAPON;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.moved_turn_valid, "none toward the weapon itself");
        settings.move_toward = VR_MOVE_HEAD;
        settings.walking = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.moved_turn_valid, "nor in a seat");
        return 0;
    }
    CASE("move-toward") {
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        frame_of(&frame);
        /* the head looks ahead, the weapon a quarter turn right of it, the stick's hand an eighth left of the head */
        settings.move_turn = 1.5707963f;
        frame.hand[VR_HAND_LEFT].stick[1] = 1.0f;
        yawed(0.7853982f, frame.hand[VR_HAND_LEFT].aim.orientation);
        yawed(-1.5707963f, frame.hand[VR_HAND_RIGHT].aim.orientation);
        settings.move_toward = VR_MOVE_WEAPON;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[0] == 0 && pad.thumb[1] == 32767, "toward the weapon: the game's own ahead (%d, %d)", pad.thumb[0],
            pad.thumb[1]);
        settings.move_toward = VR_MOVE_HAND;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(abs(game_reads(pad.thumb[0]) + 23170) < 20 && abs(game_reads(pad.thumb[1]) + 23170) < 20,
            "toward the hand, 135 degrees left of the weapon (%d, %d)", pad.thumb[0], pad.thumb[1]);
        /* the head turns with nothing else: the hand still leads the same way (move_turn is the head's from the weapon) */
        yawed(0.5f, frame.head.orientation);
        settings.move_turn = 2.0707963f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(abs(game_reads(pad.thumb[0]) + 23170) < 20 && abs(game_reads(pad.thumb[1]) + 23170) < 20, "wherever the head looks (%d, %d)",
            pad.thumb[0], pad.thumb[1]);
        /* hanging straight down it points nowhere: as it last did */
        frame.hand[VR_HAND_LEFT].aim.orientation[0] = -0.7071068f;
        frame.hand[VR_HAND_LEFT].aim.orientation[1] = frame.hand[VR_HAND_LEFT].aim.orientation[2] = 0.0f;
        frame.hand[VR_HAND_LEFT].aim.orientation[3] = 0.7071068f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(abs(game_reads(pad.thumb[0]) + 23170) < 20 && abs(game_reads(pad.thumb[1]) + 23170) < 20, "pointing down, as before (%d, %d)",
            pad.thumb[0], pad.thumb[1]);
        /* ... till a recentre: another space's, so the head's until it points again */
        frame.recentres++;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(abs(game_reads(pad.thumb[0]) - vr_thumb(-sinf(settings.move_turn))) < 20, "recentred, the head's (%d)", pad.thumb[0]);
        /* in a seat, and walking after the head, the head's as ever */
        yawed(0.7853982f, frame.hand[VR_HAND_LEFT].aim.orientation);
        settings.walking = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(abs(pad.thumb[0] - vr_thumb(-sinf(settings.move_turn))) < 20, "a seat's is the head's (%d)", pad.thumb[0]);
        settings.walking = 1;
        settings.move_toward = VR_MOVE_WEAPON;
        frame.hand[VR_HAND_LEFT].stick[1] = 0.0f;
        yawed(0.0f, frame.head.orientation);
        settings.move_turn = 1.5707963f;
        settings.room = 1;
        settings.room_offset[1] = -0.6f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[0] < -9000 && abs(pad.thumb[1]) < 20, "the body goes after the head (%d, %d)", pad.thumb[0],
            pad.thumb[1]);
        return 0;
    }
    CASE("hand-lost")
    {
        /* the weapon's hand not seen for a moment (and on_foot so not known): the hands hold what they held */
        int left, toggled, opens, at;

        for (left = 0; left < 2; left++)
        for (toggled = 0; toggled < 2; toggled++)
        for (opens = 0; opens < 2; opens++)
        {
            int main_index = left ? VR_HAND_LEFT : VR_HAND_RIGHT;

            memset(&input, 0, sizeof(input));
            memset(&settings, 0, sizeof(settings));
            frame_of(&frame);
            settings.gestures = settings.physical = settings.on_foot = settings.walking = settings.dual = 1;
            settings.places = settings.drop = 1;
            settings.grip_toggle = toggled;
            settings.left_handed = left;
            frame.hand[0].buttons = frame.hand[1].buttons = VR_BUTTON_GRIP;
            vr_input_update(&input, &frame, &settings, 0, 1.0f / 90, &pad);
            input.holding = input.gripped = input.off_holding = input.off_gripped = 1;
            vr_input_update(&input, &frame, &settings, 0, 1.0f / 90, &pad);
            CHECK(input.holding && input.gripped && input.off_holding && input.off_gripped, "a weapon in each hand");
            frame.hand[main_index].tracked = 0;
            settings.on_foot = 0;
            if (opens)
                frame.hand[0].buttons = frame.hand[1].buttons = 0;
            vr_input_update(&input, &frame, &settings, 0, 1.0f / 90, &pad);
            vr_input_update(&input, &frame, &settings, 0, 1.0f / 90, &pad);
            /* (seen again, on_foot is known a frame later) */
            frame.hand[main_index].tracked = 1;
            vr_input_update(&input, &frame, &settings, 0, 1.0f / 90, &pad);
            settings.on_foot = 1;
            vr_input_update(&input, &frame, &settings, 0, 1.0f / 90, &pad);
            vr_input_update(&input, &frame, &settings, 0, 1.0f / 90, &pad);
            CHECK(input.holding && input.off_holding && !input.off_releases && !input.shoulder_grabs, "both still (%d %d)",
                input.holding, input.off_holding);
            CHECK(input.gripped == (!opens || toggled) && input.off_gripped == (!opens || toggled), "by their grips, if closed");
            /* bare hands stay bare */
            input.holding = input.gripped = input.off_holding = input.off_gripped = 0;
            frame.hand[main_index].tracked = 0;
            settings.on_foot = 0;
            vr_input_update(&input, &frame, &settings, 0, 1.0f / 90, &pad);
            CHECK(!input.holding && !input.off_holding, "a weapon out of nothing");
            /* seen for good and still not on foot (a film): the game's */
            frame.hand[main_index].tracked = 1;
            for (at = 0; at < 6; at++)
                vr_input_update(&input, &frame, &settings, 0, 1.0f / 90, &pad);
            CHECK(input.holding, "not the game's though seen");
            input.holding = 0;
            frame.hand[main_index].tracked = 0;
            /* dead or in a seat, as before: the game's */
            settings.walking = 0;
            input.off_holding = 1;
            vr_input_update(&input, &frame, &settings, 0, 1.0f / 90, &pad);
            CHECK(input.holding && !input.off_holding && !input.gripped, "not the game's in a seat");
        }
        return 0;
    }
    CASE("hand-kept")
    {
        /* the hand kept where it was while out of sight (vr_keep.c), then seen 40 cm away: no motion of its own */
        int at;
        float most = 0;

        memset(&input, 0, sizeof(input));
        memset(&settings, 0, sizeof(settings));
        frame_of(&frame);
        settings.gestures = settings.physical = settings.on_foot = settings.walking = 1;
        for (at = 0; at < 30; at++)
        {
            struct vr_hand *hand = &frame.hand[VR_HAND_RIGHT];

            hand->tracked = 1;
            hand->guessed = hand->kept = at >= 5 && at < 20;
            if (at == 8)
                hand->grip.position[0] += 0.1f; /* (the head moved) */
            if (at == 20)
                hand->grip.position[2] -= 0.4f;
            vr_input_update(&input, &frame, &settings, 0, 1.0f / 90, &pad);
            most = fmaxf(most, sqrtf(input.hand_velocity[VR_HAND_RIGHT][0] * input.hand_velocity[VR_HAND_RIGHT][0] +
                input.hand_velocity[VR_HAND_RIGHT][2] * input.hand_velocity[VR_HAND_RIGHT][2]));
        }
        CHECK(most < 0.01f, "it leapt (%f m/s)", most);
        frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.05f;
        vr_input_update(&input, &frame, &settings, 0, 1.0f / 90, &pad);
        CHECK(input.hand_moving[VR_HAND_RIGHT][2] < -4, "seen, it moves");
        /* a grip that opens meanwhile: the weapon stays till the hand is seen, then falls, or is put at the shoulder
        if the hand is there */
        for (at = 0; at < 2; at++)
        {
            struct vr_hand *hand = &frame.hand[VR_HAND_RIGHT];
            int step;

            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.physical = settings.drop = settings.dual = settings.places = settings.on_foot = settings.walking = 1;
            frame_of(&frame);
            hand->buttons = VR_BUTTON_GRIP;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            vr_input_weapon_taken(&input);
            input.gripped = 1;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            hand->guessed = hand->kept = 1;
            hand->buttons = 0;
            for (step = 0; step < 90; step++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.holding, "let fall unseen");
            hand->guessed = hand->kept = 0;
            if (at)
            {
                hand->grip.position[0] = frame.head.position[0] + 0.2f;
                hand->grip.position[1] = frame.head.position[1] - 0.05f;
                hand->grip.position[2] = frame.head.position[2] + 0.1f;
            }
            for (step = 0; step < 30; step++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(!input.holding && input.shoulder_kind == (at ? VR_SHOULDER_PUT : VR_SHOULDER_DROP), "seen: %s (%d, %d)",
                at ? "at the shoulder" : "it falls", input.holding, input.shoulder_kind);
        }
        return 0;
    }
    CASE("move-path") {
        float turned = 0.0f;
        int frames;

#define WALKED(DEGREES, TOLERANCE, ...) \
        CHECK(close_to(-atan2f(game_reads(pad.thumb[0]), game_reads(pad.thumb[1])) * 57.29578f, DEGREES, TOLERANCE), __VA_ARGS__)
#define LOOK(DEGREES, LONG) \
        for (frames = 0; frames < (int)((LONG) * 90.0f); frames++) \
        { \
            yawed((DEGREES) * 0.01745329f, frame.head.orientation); \
            settings.move_turn = turned + (DEGREES) * 0.01745329f; \
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad); \
        }
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.move_toward = VR_MOVE_PATH;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].stick[1] = 1.0f;
        LOOK(30.0f, 0.1f);
        WALKED(30.0f, 0.5f, "pushed, it goes where the head faces");
        LOOK(-40.0f, 1.9f);
        WALKED(30.0f, 0.5f, "a look aside leaves the way (%d, %d)", pad.thumb[0], pad.thumb[1]);
        LOOK(30.0f, 0.1f);
        LOOK(100.0f, 1.9f);
        WALKED(30.0f, 0.5f, "and another, its time begun anew (%d, %d)", pad.thumb[0], pad.thumb[1]);
        /* the thumb still turns it, from the way and not from the look */
        frame.hand[VR_HAND_LEFT].stick[0] = -1.0f;
        frame.hand[VR_HAND_LEFT].stick[1] = 0.0f;
        LOOK(100.0f, 0.02f);
        WALKED(120.0f, 0.5f, "the thumb to the left, left of the way (%d, %d)", pad.thumb[0], pad.thumb[1]);
        frame.hand[VR_HAND_LEFT].stick[0] = 0.0f;
        frame.hand[VR_HAND_LEFT].stick[1] = 1.0f;
        /* the head stays there: a turn, and the way comes along, not at once */
        LOOK(100.0f, 0.3f);
        CHECK(-atan2f(game_reads(pad.thumb[0]), game_reads(pad.thumb[1])) * 57.29578f < 60.0f, "it comes along by degrees");
        LOOK(100.0f, 2.5f);
        WALKED(100.0f, 1.0f, "the head stays, the way comes along (%d, %d)", pad.thumb[0], pad.thumb[1]);
        /* a little turn steers */
        LOOK(110.0f, 1.5f);
        WALKED(110.0f, 0.5f, "a little turn steers it (%d, %d)", pad.thumb[0], pad.thumb[1]);
        /* a snap turn: the world, and the way with it, whatever the head looks at */
        LOOK(150.0f, 0.5f);
        turned += 0.7853982f;
        LOOK(150.0f, 0.02f);
        WALKED(155.0f, 0.5f, "a snap turn turns the way (%d, %d)", pad.thumb[0], pad.thumb[1]);
        turned = 0.0f;
        /* let go and pushed again: where the head faces, at once */
        frame.hand[VR_HAND_LEFT].stick[1] = 0.0f;
        LOOK(150.0f, 0.02f);
        frame.hand[VR_HAND_LEFT].stick[1] = 1.0f;
        LOOK(150.0f, 0.02f);
        WALKED(150.0f, 0.5f, "pushed anew, where the head faces (%d, %d)", pad.thumb[0], pad.thumb[1]);
        /* the head past the back, the short way round */
        LOOK(-175.0f, 3.5f);
        WALKED(-175.0f, 1.0f, "past the back by the short way (%d, %d)", pad.thumb[0], pad.thumb[1]);
        /* a recentre is another space: the head's way */
        LOOK(-120.0f, 0.1f);
        frame.recentres++;
        LOOK(-120.0f, 0.02f);
        WALKED(-120.0f, 0.5f, "recentred, where the head faces (%d, %d)", pad.thumb[0], pad.thumb[1]);
        /* in a seat the head's, as ever */
        LOOK(-60.0f, 0.1f);
        settings.walking = 0;
        LOOK(-60.0f, 0.02f);
        CHECK(abs(pad.thumb[0] - vr_thumb(-sinf(settings.move_turn))) < 20, "a seat's is the head's (%d)", pad.thumb[0]);
        return 0;
    }
    CASE("run") {
        /* what stops it, and the way of it: 0 one hand, 1 both on the weapon, 2 looking aside alone, 3 firing,
           4 a grenade, 5 a reload, 6 the setting off, 7 not on foot, 8 crouched; as the hands hold, 9 a sword's trigger,
           10 both fists clenched, 11 by the hook's rope, 12 a weapon that fires, 13 the other hand's, 14 a trigger of the
           hand that steadies the weapon */
        for (index = 0; index < 15; index++)
        {
            static int const runs[15] = { 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0 };
            int frames;

            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0, 1);
            settings.on_foot = index != 7;
            settings.run_gesture = index != 6;
            settings.reload = index == 5 ? VR_RELOAD_BEGUN : 0;
            settings.physical = input.physical = index >= 9;
            settings.blade[VR_HAND_RIGHT] = index == 9;
            input.holding = index >= 9 && index != 10;
            input.off_holding = index == 13;
            input.hook[VR_HAND_LEFT].out = index == 11;
            for (frames = 0; frames < (int)(4.0f / SECONDS); frames++)
            {
                float t = (float)frames * SECONDS, swing = 0.12f * sinf(t * 1.5f * 6.2832f);

                frame_of(&frame);
                frame.hand[VR_HAND_LEFT].stick[1] = 1.0f;
                input.supporting = index == 1 || index == 2 || index == 14;
                if (index == 1 || index == 14)
                    frame.hand[VR_HAND_LEFT].grip.position[0] += swing, frame.hand[VR_HAND_RIGHT].grip.position[0] += swing;
                else if (index == 2)
                    yawed(swing * 3.0f, frame.head.orientation);
                else
                    frame.hand[VR_HAND_LEFT].grip.position[1] += swing;
                if (index == 3)
                    frame.hand[VR_HAND_RIGHT].buttons |= VR_BUTTON_TRIGGER;
                if (index == 9 || index == 10 || index == 12)
                    frame.hand[VR_HAND_RIGHT].buttons |= VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
                if (index == 10 || index == 13 || index == 14)
                    frame.hand[VR_HAND_LEFT].buttons |= VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
                if (index == 4)
                    input.grenade_held[VR_HAND_LEFT] = 1;
                if (index == 8)
                    input.crouch_on = 1, settings.crouch_toggle = settings.walking = 1;
                vr_running(&input, &frame, &settings, VR_HAND_RIGHT, VR_HAND_LEFT, frame.hand[VR_HAND_LEFT].stick, SECONDS);
            }
            CHECK((input.run.scale > 1.3f) == runs[index] && (runs[index] || input.run.scale == 1.0f),
                "the arms run, or not (%d: %f)", index, input.run.scale);
        }
        /* through the whole of a frame, and what the running arms do not do */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0, 1);
        settings.on_foot = settings.run_gesture = 1;
        settings.punch_speed = VR_PUNCH_LIGHT;
        settings.touching[VR_HAND_LEFT] = VR_TOUCH_FOE;
        settings.touching[VR_HAND_RIGHT] = VR_TOUCH_ANY;
        for (index = 0; index < (int)(4.0f / SECONDS); index++)
        {
            frame_of(&frame);
            frame.hand[VR_HAND_LEFT].stick[1] = 1.0f;
            frame.hand[VR_HAND_LEFT].grip.position[1] += 0.12f * sinf((float)index * SECONDS * 1.5f * 6.2832f);
            frame.hand[VR_HAND_LEFT].grip.position[2] += -0.24f * sinf((float)index * SECONDS * 1.5f * 6.2832f);
            /* (the weapon's hand comes forward now and then, as a light punch would) */
            if (index > (int)(2.0f / SECONDS))
                frame.hand[VR_HAND_RIGHT].grip.position[2] -= 2.4f * SECONDS * (float)(index % 60 < 14 ? index % 60 : 0);
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            if (index > (int)(1.0f / SECONDS))
                CHECK(input.run.running && !pad.analog[VR_PAD_B], "it runs, and strikes no one (frame %d)", index);
        }
        return 0;
    }

    CASE("crouch-toggle") {
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.crouch_toggle = 1;
        frame_of(&frame);
        for (index = 0; index < 60; index++)
        {
            /* pressed at 5 to 15, and at 30 to 40 */
            frame.hand[VR_HAND_LEFT].buttons = (index >= 5 && index < 15) || (index >= 30 && index < 40) ? VR_BUTTON_STICK : 0;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(((pad.buttons & VR_PAD_LEFT_THUMB) != 0) == (index >= 5 && index < 30),
                "a press crouches till another (frame %d: %x)", index, pad.buttons);
        }
        /* in a seat the button is the button, and out of it the player stands */
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_STICK;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.buttons & VR_PAD_LEFT_THUMB, "crouched again");
        frame.hand[VR_HAND_LEFT].buttons = 0;
        settings.walking = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!(pad.buttons & VR_PAD_LEFT_THUMB), "not in a seat");
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_STICK;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.buttons & VR_PAD_LEFT_THUMB, "a seat's button is held");
        frame.hand[VR_HAND_LEFT].buttons = 0;
        settings.walking = 1;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!(pad.buttons & VR_PAD_LEFT_THUMB), "standing, out of it");
        return 0;
    }
    CASE("recentre") {
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        CHECK(vr_input_bindings_parse("off.lower=recentre", settings.bindings) == 0, "recentre is an action");
        frame_of(&frame);
        for (index = 0; index < 20; index++)
        {
            frame.hand[VR_HAND_LEFT].buttons = index >= 5 && index < 15 ? VR_BUTTON_LOWER : 0;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.recentre_presses == (index >= 5 ? 1u : 0u), "a press is one recentre (frame %d: %lu)", index,
                input.recentre_presses);
            CHECK(!pad.buttons && !pad.analog[VR_PAD_BLACK] && !pad.analog[VR_PAD_WHITE], "and presses nothing");
        }
        /* the space turned round and moved under still hands: no punch */
        frame.recentres++;
        frame.hand[VR_HAND_RIGHT].grip.position[2] -= 2.0f;
        for (index = 0; index < 10; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_B] == 0 && vr_distance(input.hand_velocity[VR_HAND_RIGHT], frame.head.position) < 0.01f,
                "a hand in another space has not moved");
        }
        return 0;
    }
    CASE("fists") {
        /* the free hand, closed, goes out at 5 m/s: `fists`, whether that is its own blow; what it touches; whether its
        grip would take that; the blows of its own and the melees that come of it */
        static struct { int fists, closed, touching, reach, punches, melees, pull; } const tried[] = {
            { 1, 1, VR_TOUCH_FOE, 0, 1, 0 }, { 0, 1, VR_TOUCH_FOE, 0, 0, 1 }, { 1, 0, VR_TOUCH_FOE, 0, 0, 1 },
            { 1, 1, VR_TOUCH_NONE, 0, 0, 0 }, { 1, 1, VR_TOUCH_ANY, 0, 1, 0 }, { 1, 1, VR_TOUCH_ANY, 1, 0, 0 },
            { 1, 1, VR_TOUCH_FOE, 1, 1, 0 },
            /* (it has hold of a vehicle's driver) */
            { 1, 1, VR_TOUCH_FOE, 0, 0, 0, 1 } };
        int which;
        float punch[3];

        for (which = 0; which < (int)(sizeof(tried) / sizeof(tried[0])); which++)
        {
            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.physical = settings.on_foot = 1;
            settings.fists = tried[which].fists;
            frame_of(&frame);
            frame.hand[VR_HAND_LEFT].grip.position[2] = -0.2f;
            if (tried[which].closed)
                frame.hand[VR_HAND_LEFT].buttons |= VR_BUTTON_GRIP;
            for (index = 0; index < 60; index++)
            {
                settings.touching[VR_HAND_LEFT] = index > 32 ? tried[which].touching : VR_TOUCH_NONE;
                settings.board_reach[VR_HAND_LEFT] = index > 32 && tried[which].reach;
                settings.board_pull[VR_HAND_LEFT] = tried[which].pull;
                if (index >= 30 && index < 38)
                    frame.hand[VR_HAND_LEFT].grip.position[2] -= 5.0f * SECONDS;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            }
            memcpy(punch, input.punch[VR_HAND_LEFT], sizeof(punch));
            CHECK((int)input.punches[VR_HAND_LEFT] == tried[which].punches && (int)input.strikes == tried[which].melees,
                "%d: %d punches, %d melees", which, (int)input.punches[VR_HAND_LEFT], (int)input.strikes);
            CHECK(!tried[which].punches || (punch[2] < -4.0f && punch[2] > -5.1f), "%d: as fast as the hand (%f)", which, punch[2]);
        }
        return 0;
    }
    CASE("touch") {
        /* a strike by what the hand touches, whichever way it goes: across, down, up, not back; none in the air */
        static float const ways[5][3] =
            { { -1.0f, 0.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f, 1.0f } };
        int way, touching, axis, struck, turned;

        for (way = 0; way < 5; way++)
        {
            for (touching = 0; touching < 2; touching++)
            {
                memset(&input, 0, sizeof(input));
                settings = settings_of(0, 0.5f, 1);
                settings.touching[VR_HAND_RIGHT] = touching ? VR_TOUCH_ANY : VR_TOUCH_NONE;
                frame_of(&frame);
                for (index = 0, struck = 0; index < 20; index++)
                {
                    for (axis = 0; axis < 3 && index >= 2 && index < 8; axis++)
                        frame.hand[VR_HAND_RIGHT].grip.position[axis] += ways[way][axis] * 3.5f * SECONDS;
                    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                    struck |= pad.analog[VR_PAD_B] == 255;
                }
                CHECK(struck == (touching && way != 4), "way %d, touching %d (%d)", way, touching, struck);
            }
        }
        /* a foe struck the weapon's own way (down): less speed is enough, not another way, nor for what is no foe */
        for (way = 0; way < 4; way++)
        {
            for (touching = VR_TOUCH_ANY; touching <= VR_TOUCH_FOE; touching++)
            {
                memset(&input, 0, sizeof(input));
                settings = settings_of(0, 0.5f, 1);
                settings.touching[VR_HAND_RIGHT] = touching;
                settings.strike_way[VR_HAND_RIGHT][1] = -1.0f;
                settings.strike_way[VR_HAND_RIGHT][2] = 0.0f;
                frame_of(&frame);
                for (index = 0, struck = 0; index < 20; index++)
                {
                    for (axis = 0; axis < 3 && index >= 2 && index < 12; axis++)
                        frame.hand[VR_HAND_RIGHT].grip.position[axis] += ways[way][axis] * 2.0f * SECONDS;
                    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                    struck |= pad.analog[VR_PAD_B] == 255;
                }
                CHECK(struck == (touching == VR_TOUCH_FOE && way == 1), "2 m/s way %d, touching %d (%d)", way, touching,
                    struck);
            }
        }
        /* the weapon's own way is from the head: turned left, ahead is to the left */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.touching[VR_HAND_RIGHT] = VR_TOUCH_FOE;
        frame_of(&frame);
        yawed(1.5707963f, frame.head.orientation);
        for (index = 0, struck = 0; index < 20; index++)
        {
            if (index >= 2 && index < 12)
                frame.hand[VR_HAND_RIGHT].grip.position[0] -= 2.0f * SECONDS;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            struck |= pad.analog[VR_PAD_B] == 255;
        }
        CHECK(struck, "ahead is where the head faces");
        /* the swing slows before it touches: still a strike, not one long over */
        for (touching = 0; touching < 2; touching++)
        {
            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.touching[VR_HAND_RIGHT] = VR_TOUCH_NONE;
            frame_of(&frame);
            for (index = 0, struck = 0; index < 60; index++)
            {
                if (index >= 2 && index < 10)
                    frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.05f;
                if (index == (touching ? 14 : 30))
                    settings.touching[VR_HAND_RIGHT] = VR_TOUCH_ANY;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                struck |= pad.analog[VR_PAD_B] == 255;
            }
            CHECK(struck == touching, "touched %s (%d)", touching ? "as the arm slows" : "long after", struck);
        }
        /* the weapon swung about the hand: its end strikes, 70 cm out, the hand slower; flicked by the wrist alone, not */
        for (turned = 0; turned < 2; turned++)
        {
            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.touch_along[VR_HAND_RIGHT] = 0.7f;
            frame_of(&frame);
            for (index = 0, struck = 0; index < 20; index++)
            {
                if (index >= 2 && index < 14)
                {
                    yawed((index - 1) * 5.0f * SECONDS, frame.hand[VR_HAND_RIGHT].aim.orientation);
                    frame.hand[VR_HAND_RIGHT].grip.position[0] -= (turned ? 1.8f : 0.6f) * SECONDS;
                }
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                struck |= pad.analog[VR_PAD_B] == 255;
            }
            CHECK(struck == turned, "%s (%d)", turned ? "swung with the arm" : "flicked by the wrist", struck);
        }
        /* pressed on against what it struck: one strike; drawn back and out again, another */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        frame_of(&frame);
        for (index = 0; index < 120; index++)
        {
            if (index >= 2 && index < 90)
                frame.hand[VR_HAND_RIGHT].grip.position[2] -= 3.5f * SECONDS;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(input.strikes == 1, "one swing, one strike (%lu)", input.strikes);
        for (index = 0; index < 8; index++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 3.5f * SECONDS;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(input.strikes == 2, "another swing, another (%lu)", input.strikes);
        /* the tracking lost and found further off, twice: no arm is so fast */
        memset(&input, 0, sizeof(input));
        frame_of(&frame);
        for (index = 0; index < 20; index++)
        {
            if (index == 4 || index == 5)
                frame.hand[VR_HAND_RIGHT].grip.position[1] += 0.3f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(input.strikes == 0, "the tracking's jump is no strike (%lu)", input.strikes);
        /* a hand at rest beside the body, on what it touches: a jump of 7.5 or 12 cm in a frame, drifting about
        or not; the arm let down on a body that lies there; one on a foe is a blow */
        for (way = 0; way < 4; way++)
        {
            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.touching[VR_HAND_RIGHT] = VR_TOUCH_FOE;
            frame_of(&frame);
            for (index = 0; index < 60; index++)
            {
                frame.hand[VR_HAND_RIGHT].grip.position[1] += (way & 2 ? 0.6f : 0.0f) * SECONDS * (index % 20 < 10 ? 1.0f : -1.0f);
                if (index == 30)
                    frame.hand[VR_HAND_RIGHT].grip.position[1] += way & 1 ? 0.12f : 0.075f;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            }
            CHECK(input.strikes == 0, "a small jump is no strike (%d: %lu)", way, input.strikes);
        }
        for (touching = VR_TOUCH_ANY; touching <= VR_TOUCH_FOE; touching++)
        {
            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.touching[VR_HAND_RIGHT] = touching;
            frame_of(&frame);
            frame.hand[VR_HAND_RIGHT].grip.position[0] = frame.head.position[0] + 0.2f;
            frame.hand[VR_HAND_RIGHT].grip.position[2] = frame.head.position[2] - 0.1f;
            for (index = 0; index < 40; index++)
            {
                if (index >= 2 && index < 20)
                    frame.hand[VR_HAND_RIGHT].grip.position[1] -= 2.6f * SECONDS;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            }
            CHECK(input.strikes == (touching == VR_TOUCH_FOE), "an arm let down on %s (%lu)",
                touching == VR_TOUCH_FOE ? "a foe" : "a body", input.strikes);
        }
        /* a blow whose hand the cameras lose for 90 ms strikes; a hand not seen for longer does not,
        nor as it is seen again, far off, and carries on */
        for (way = 0; way < 2; way++)
        {
            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.touching[VR_HAND_RIGHT] = VR_TOUCH_NONE;
            frame_of(&frame);
            for (index = 0; index < 60; index++)
            {
                int moves = index >= 20 && index < 32;

                frame.hand[VR_HAND_RIGHT].guessed = way ? index < 33 : index >= 23 && index < 31;
                if (moves)
                    frame.hand[VR_HAND_RIGHT].grip.position[2] -= 2.6f * SECONDS;
                if (index >= 30)
                    settings.touching[VR_HAND_RIGHT] = VR_TOUCH_ANY;
                if (way && index == 33)
                    frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.1f;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            }
            CHECK(input.strikes == (unsigned long)!way, "%s (%lu)", way ? "a hand the runtime guesses at" :
                "lost in the middle of the blow", input.strikes);
        }
        return 0;
    }
    CASE("punch-speed") {
        static struct { float setting, speed; int strikes; } const punches[] =
        {
            { VR_PUNCH_LIGHT, 1.4f, 0 }, { VR_PUNCH_LIGHT, 2.1f, 1 }, { VR_PUNCH_SPEED, 2.1f, 0 }, { VR_PUNCH_SPEED, 3.0f, 1 },
            { VR_PUNCH_HARD, 3.0f, 0 }, { VR_PUNCH_HARD, 4.2f, 1 }
        };
        int punch;

        for (punch = 0; punch < 6; punch++)
        {
            int struck = 0;

            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.punch_speed = punches[punch].setting;
            frame_of(&frame);
            for (index = 0; index < 20; index++)
            {
                if (index >= 2 && index < 16)
                    frame.hand[VR_HAND_RIGHT].grip.position[2] -= punches[punch].speed * SECONDS;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                struck |= pad.analog[VR_PAD_B] == 255;
            }
            CHECK(struck == punches[punch].strikes, "%.1f m/s with %.1f set (%d)", punches[punch].speed,
                punches[punch].setting, struck);
        }
        return 0;
    }
    CASE("menus") {
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_LOWER;
        frame.hand[VR_HAND_RIGHT].stick[1] = 1.0f;
        frame.hand[VR_HAND_RIGHT].trigger = 1.0f;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_TRIGGER | VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_A] == 255 && pad.analog[VR_PAD_B] == 0, "either hand's lower button is A");
        CHECK(pad.thumb[1] == 32767, "either stick moves about the menus");
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 0 && pad.analog[VR_PAD_X] == 0 && pad.analog[VR_PAD_B] == 0,
            "no trigger, grip or action in the menus");
        CHECK(input.pointer_hand == VR_HAND_RIGHT && input.clicks == 1, "the main hand points and its trigger clicks");
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        CHECK(input.clicks == 1, "a trigger held clicks once");
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_UPPER | VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_B] == 255 && pad.analog[VR_PAD_A] == 0, "the upper button is B");
        CHECK(input.pointer_hand == VR_HAND_LEFT && input.clicks == 1, "the other trigger takes the pointer, unclicked");
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        CHECK(input.clicks == 2, "then it clicks");
        /* (the game, then a menu again: the main hand points, no clicks kept) */
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        CHECK(input.pointer_hand == VR_HAND_RIGHT && input.clicks == 0, "a menu opens with the main hand, no clicks");
        return 0;
    }
    CASE("menu-button") {
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_MENU;
        for (index = 0; index < 20; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(!(pad.buttons & (VR_PAD_START | VR_PAD_BACK)), "nothing while a press may yet be long");
        }
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.buttons & VR_PAD_START, "a short press is Start, as it is let go");
        for (index = 0; index < 30 && (pad.buttons & VR_PAD_START); index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(index >= 7 && index <= 10, "held a tenth of a second for a tick to see (%d frames)", index + 1);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_MENU;
        for (index = 0; index < 120; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            if (pad.buttons & VR_PAD_BACK)
                break;
        }
        CHECK(index >= 88 && index <= 91 && !(pad.buttons & VR_PAD_START), "held a second, Back (frame %d)", index + 1);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.buttons & VR_PAD_BACK, "and Back stays while held");
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!(pad.buttons & (VR_PAD_START | VR_PAD_BACK)), "let go after a long press, neither");
        return 0;
    }
    CASE("room") {
        /* room scale: the body walks after the head, in the head's axes, with hysteresis */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.room = 1;
        frame_of(&frame);
        settings.room_offset[0] = 0.05f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.room_walking && pad.thumb[0] == 0 && pad.thumb[1] == 0, "a lean of 5 cm: still");
        CHECK(!input.stick_moving, "the stick still");
        settings.room_offset[0] = 0.3f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.room_walking && game_reads(pad.thumb[0]) > 15000 && abs(game_reads(pad.thumb[1])) < 100,
            "a step of 30 cm to the right: walks right (%d %d)", pad.thumb[0], pad.thumb[1]);
        settings.room_offset[0] = 0.05f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.room_walking && game_reads(pad.thumb[0]) > 0 && game_reads(pad.thumb[0]) < 8000,
            "walking, 5 cm away: slower, not stopped, the game reads it (%d)", pad.thumb[0]);
        settings.room_offset[0] = 0.02f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.room_walking && pad.thumb[0] == 0, "2 cm away: stops");
        settings.room_offset[0] = 0;
        settings.room_offset[1] = -0.6f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[1] == 32767 && abs(game_reads(pad.thumb[0])) < 100, "60 cm ahead: walks ahead, at full (%d %d)",
            pad.thumb[0], pad.thumb[1]);
        /* the head turned a quarter to the left: a step to the room's left is ahead of it */
        yawed(1.5707963f, frame.head.orientation);
        settings.room_offset[0] = -0.6f;
        settings.room_offset[1] = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[1] > 32000 && abs(game_reads(pad.thumb[0])) < 200, "turned left, a step left is ahead (%d %d)",
            pad.thumb[0], pad.thumb[1]);
        /* the off stick pushed: it moves, the step waits */
        frame.hand[VR_HAND_LEFT].stick[0] = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.room_walking && pad.thumb[0] == 32767 && pad.thumb[1] == 0, "the stick's move (%d %d)",
            pad.thumb[0], pad.thumb[1]);
        /* without room scale, nothing */
        frame.hand[VR_HAND_LEFT].stick[0] = 0;
        settings.room = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.room_walking && pad.thumb[0] == 0 && pad.thumb[1] == 0, "off: still");
        /* in the menus, never */
        settings.room = 1;
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        CHECK(!input.room_walking, "not in the menus");
        return 0;
    }
    CASE("seat") {
        /* in a seat the main stick is the pad's right stick, and turns nothing */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.seat_stick = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].stick[0] = 0.8f;
        frame.hand[VR_HAND_RIGHT].stick[1] = -1.0f;
        frame.hand[VR_HAND_LEFT].stick[1] = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[2] == 26213 && pad.thumb[3] == -32767, "the right stick as the main (%d %d)", pad.thumb[2],
            pad.thumb[3]);
        CHECK(input.turn == 0 && !input.snapped, "no snap");
        CHECK(pad.thumb[0] == 0 && pad.thumb[1] == 32767, "the off stick the left (%d %d)", pad.thumb[0], pad.thumb[1]);
        /* out of it, the main stick turns again, and the right stick is still */
        settings.seat_stick = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[2] == 0 && pad.thumb[3] == 0, "the right stick still (%d %d)", pad.thumb[2], pad.thumb[3]);
        CHECK(close_to(input.turn, -0.5f, 1e-6f), "a snap (%f)", (double)input.turn);
        return 0;
    }
    CASE("drive") {
        /* driving, the off stick's sideways steers (vr_view.c): the pad's left stick has the throttle alone, and the
        main stick still turns */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.drive = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].stick[0] = 1.0f;
        frame.hand[VR_HAND_LEFT].stick[1] = 0.5f;
        frame.hand[VR_HAND_RIGHT].stick[0] = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[0] == 0 && pad.thumb[1] == 16383, "the throttle alone (%d %d)", pad.thumb[0], pad.thumb[1]);
        CHECK(close_to(input.turn, -0.5f, 1e-6f), "a snap (%f)", (double)input.turn);
        /* on foot again, the off stick strafes */
        settings.drive = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(game_reads(pad.thumb[0]) > 31200, "strafing (%d)", pad.thumb[0]);
        return 0;
    }
    CASE("pedals") {
        /* a hand on the wheel (vr_wheel.c): its trigger is a pedal, the right's the throttle, the left's the brake,
        and presses nothing */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.drive = settings.handles = settings.seated = 1;
        settings.wheel = 1 << VR_HAND_RIGHT;
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].trigger = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[1] == 32767, "the right: ahead (%d)", pad.thumb[1]);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 0, "and no trigger's own action");
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[1] == 32767, "the left, not on the wheel, is no brake (%d)", pad.thumb[1]);
        settings.wheel = 3;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[1] == 0, "both: neither (%d)", pad.thumb[1]);
        frame.hand[VR_HAND_RIGHT].trigger = 0.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[1] < -32000, "the left: back (%d)", pad.thumb[1]);
        settings.wheel = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[1] == 0, "let go: no pedal (%d)", pad.thumb[1]);
        return 0;
    }
    CASE("sticks") {
        /* a hand on a vehicle's stick (vr_wheel.c): its push is the pad's left stick, sideways too, from the first of it,
        and either hand's trigger fires */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.drive = settings.handles = settings.seated = 1;
        settings.walking = 0;
        settings.throw_gesture = settings.physical = settings.bare_hands = 1;
        settings.sticks = 3;
        frame_of(&frame);
        settings.stick_push[0] = 0.01f;
        settings.stick_push[1] = -1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[0] > VR_STICK_DEAD_RANGE && pad.thumb[0] < VR_STICK_DEAD_RANGE + 500, "a little to the right moves (%d)",
            pad.thumb[0]);
        CHECK(pad.thumb[1] < -32700, "back (%d)", pad.thumb[1]);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 0, "no shot");
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons |= VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255 && pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "the left's fires, no grenade (%d %d)",
            pad.analog[VR_PAD_RIGHT_TRIGGER], pad.analog[VR_PAD_LEFT_TRIGGER]);
        CHECK(pad.thumb[1] < -32700, "and brakes nothing (%d)", pad.thumb[1]);
        /* the moving hand's thumb still moves it, to the sides too */
        settings.stick_push[0] = settings.stick_push[1] = 0.0f;
        frame.hand[VR_HAND_LEFT].stick[0] = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[0] > 32700 && pad.thumb[1] == 0, "the thumb to the right (%d %d)", pad.thumb[0], pad.thumb[1]);
        frame.hand[VR_HAND_LEFT].stick[0] = 0.0f;
        /* (the wrist aims, vr_wheel.c: not the turning hand's thumb) */
        frame.hand[VR_HAND_RIGHT].stick[1] = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[3] == 0 && pad.thumb[2] == 0, "the other thumb aims nothing (%d %d)", pad.thumb[3], pad.thumb[2]);
        frame.hand[VR_HAND_RIGHT].stick[0] = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.turn == 0.0f, "nor snaps the view of a hand on its stick (%f)", (double)input.turn);
        /* off its stick, that thumb is the pad's, and one that lay there snaps nothing either */
        settings.sticks = 1 << VR_HAND_LEFT;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.turn == 0.0f, "nor as the hand lets go (%f)", (double)input.turn);
        settings.seat_stick = 1;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[2] > 32700 && input.turn == 0.0f, "off it, the pad's look (%d)", pad.thumb[2]);
        settings.seat_stick = 0;
        frame.hand[VR_HAND_RIGHT].stick[0] = 0.0f;
        frame.hand[VR_HAND_RIGHT].stick[1] = 0.0f;
        settings.sticks = 0;
        settings.stick_push[0] = settings.stick_push[1] = 0.0f;
        frame.hand[VR_HAND_RIGHT].trigger = 0.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 0 && pad.thumb[1] == 0 && pad.thumb[3] == 0, "let go: none of it");
        return 0;
    }
    CASE("turn") {
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].stick[0] = 0.9f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(close_to(input.turn, -0.5f, 1e-6f), "a push right snaps right (%f)", (double)input.turn);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.turn == 0, "held, once");
        frame.hand[VR_HAND_RIGHT].stick[0] = 0.5f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].stick[0] = 0.9f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.turn == 0, "not let back far enough, none");
        frame.hand[VR_HAND_RIGHT].stick[0] = 0.1f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].stick[0] = -0.8f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(close_to(input.turn, 0.5f, 1e-6f), "let back, a push left snaps left (%f)", (double)input.turn);
        frame.hand[VR_HAND_LEFT].stick[0] = 1.0f;
        frame.hand[VR_HAND_RIGHT].stick[0] = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].stick[0] = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.turn == 0, "the off stick moves, it does not turn");
        settings = settings_of(0, 0, 1);
        frame.hand[VR_HAND_RIGHT].stick[0] = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(close_to(input.turn, -2.0f * SECONDS, 1e-6f), "smoothly at the rate (%f)", (double)input.turn);
        frame.hand[VR_HAND_RIGHT].stick[0] = 0.1f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.turn == 0, "not within the dead zone");
        frame.hand[VR_HAND_RIGHT].stick[0] = 1.0f;
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        CHECK(input.turn == 0, "nor in the menus");
        return 0;
    }
    CASE("gestures") {
        int strikes = 0;

        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        frame_of(&frame);
        /* a punch: 4.5 m/s ahead for a few frames */
        for (index = 0; index < 40; index++)
        {
            if (index >= 2 && index < 6)
                frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.05f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            strikes += pad.analog[VR_PAD_B] == 255;
            /* (the second alone could be the tracking's jump: VR_PUNCH_PATH) */
            if (index == 4)
                CHECK(pad.analog[VR_PAD_B] == 255, "a punch ahead strikes by its third frame");
        }
        CHECK(strikes >= 8 && strikes <= 10, "one strike, held a tenth of a second (%d frames)", strikes);
        CHECK(input.melee_hand == VR_HAND_RIGHT, "the main hand's (%d)", input.melee_hand);
        CHECK(input.strikes == 1, "counted once (%lu)", input.strikes);
        /* slow, or drawn back, or the off hand: none */
        for (index = 0; index < 20; index++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.02f;
            frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.05f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_B] == 0, "1.8 m/s is no punch, nor the off hand's");
        }
        for (index = 0; index < 4; index++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] += 0.05f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_B] == 0, "a hand drawn back is no strike");
        }

        /* the flashlight: the off grip at the head */
        memset(&input, 0, sizeof(input));
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_WHITE] == 0, "the off grip at the body is no flashlight");
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        /* (by the ear is a shoulder, not the flashlight) */
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.15f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = 0.0f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = 0.05f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_WHITE] == 0, "the off grip by the ear is no flashlight");
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.02f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.02f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = -0.15f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_WHITE] == 255, "the off grip at the visor is");
        for (index = 0; index < 30; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_WHITE] == 0, "once, not as long as held (a toggle)");

        /* the crouch: the head lowered from standing */
        memset(&input, 0, sizeof(input));
        frame_of(&frame);
        frame.head.position[1] = 0.1f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.head.position[1] = -0.15f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!(pad.buttons & VR_PAD_LEFT_THUMB), "a nod is no crouch");
        frame.head.position[1] = -0.25f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.buttons & VR_PAD_LEFT_THUMB, "35 cm down from the highest is");
        frame.head.position[1] = -0.17f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.buttons & VR_PAD_LEFT_THUMB, "and stays until the head rises past the hysteresis");
        frame.head.position[1] = -0.1f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!(pad.buttons & VR_PAD_LEFT_THUMB), "risen, not");
        frame.head.position[1] = -0.25f;
        frame.recentres = 1;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!(pad.buttons & VR_PAD_LEFT_THUMB), "a recentre takes the standing height again");
        /* a jump, or the toes: over the standing height for less than it takes to be another */
        memset(&input, 0, sizeof(input));
        frame_of(&frame);
        frame.head.position[1] = 0.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        for (index = 0; index < (int)(0.8f / SECONDS); index++)
        {
            float t = (float)index * SECONDS / 0.8f;

            frame.head.position[1] = 1.6f * t * (1.0f - t);
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        frame.head.position[1] = 0.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!(pad.buttons & VR_PAD_LEFT_THUMB), "a jump of 40 cm leaves no crouch");
        CHECK(close_to(input.standing, 0.0f, 1e-4f), "nor another standing height (%f)", input.standing);
        frame.head.position[1] = 0.08f;
        for (index = 0; index < (int)(2.5f / SECONDS); index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(close_to(input.standing, 0.0f, 1e-4f), "nor do the toes (%f)", input.standing);
        /* the player straightened: theirs from then on, taken gently */
        for (index = 0; index < (int)(1.0f / SECONDS); index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.standing > 0.002f && input.standing < 0.02f, "straightened, it eases (%f)", input.standing);
        for (index = 0; index < (int)(5.0f / SECONDS); index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(close_to(input.standing, 0.08f, 1e-3f), "to the head's (%f)", input.standing);
        /* a seated player got up */
        frame.head.position[1] = 0.5f;
        for (index = 0; index < (int)(0.4f / SECONDS); index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(close_to(input.standing, 0.08f, 1e-3f), "on the way up, not yet (%f)", input.standing);
        for (index = 0; index < (int)(0.2f / SECONDS); index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(close_to(input.standing, 0.5f, 1e-4f), "up, at once (%f)", input.standing);
        /* a real jump is the game's: its button pressed a moment, once */
        for (index = 0; index < 4; index++)
        {
            int frames, pressed = 0, presses = 0, was = 0;

            memset(&input, 0, sizeof(input));
            frame_of(&frame);
            settings.jump_gesture = index != 1;
            settings.on_foot = index != 2;
            settings.gestures = index != 3;
            for (frames = 0; frames < (int)(2.0f / SECONDS); frames++)
            {
                /* the knees given 15 cm in a quarter of a second, and pushed to 2 m/s */
                float t = (float)frames * SECONDS - 0.8f;

                frame.head.position[1] = t < 0.0f ? 0.0f : t < 0.25f ? -0.15f * sinf(t * 6.2832f) :
                    t < 0.4f ? -0.15f + 6.67f * (t - 0.25f) * (t - 0.25f) :
                    t < 0.8f ? 2.0f * (t - 0.4f) - 4.9f * (t - 0.4f) * (t - 0.4f) : 0.0f;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                was = pressed && was;
                if (pad.analog[VR_PAD_A])
                    pressed++;
                if (pad.analog[VR_PAD_A] && !was)
                    presses++;
                was = pad.analog[VR_PAD_A] != 0;
            }
            CHECK(presses == (index == 0) && input.jumps == (unsigned long)(index == 0),
                "a jump presses once, by the setting, on foot, with the gestures (%d: %d presses)", index, presses);
            CHECK(index || fabsf((float)pressed * SECONDS - 0.1f) < 0.03f, "for a tenth of a second (%d frames)", pressed);
        }
        settings.jump_gesture = 0;
        settings.on_foot = settings.gestures = 1;
        frame_of(&frame);
        frame.head.position[1] = 0.5f;
        /* known without the gestures too (the eyes go by it) */
        memset(&input, 0, sizeof(input));
        settings.gestures = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.standing_valid, "without the gestures too");
        settings.gestures = 1;
        frame.recentres = 1;
        /* the headset taken off, held high, and put on by a player who sits */
        frame.head.position[1] = 0.6f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.focused = 0;
        frame.head.position[1] = -0.5f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.focused = 1;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!(pad.buttons & VR_PAD_LEFT_THUMB), "and so does putting the headset on");

        /* without gestures: none of them */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 0);
        frame_of(&frame);
        for (index = 0; index < 4; index++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.05f;
            frame.head.position[1] -= 0.2f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_B] == 0 && !(pad.buttons & VR_PAD_LEFT_THUMB), "no gestures");
        }
        return 0;
    }
    CASE("hands") {
        float orientation[4], forward[3];
        static float const ahead[3] = {0, 0, -1};

        /* a holster: the main grip pressed at the right shoulder is a press there (vr_view.c puts the weapon away
        or draws one), once, not a melee nor the game's switch */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.18f;
        frame.hand[VR_HAND_RIGHT].grip.position[1] = -0.25f;
        frame.hand[VR_HAND_RIGHT].grip.position[2] = 0.05f;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.shoulder_grabs == 1 && input.shoulder_side == VR_HAND_RIGHT, "a press at the right shoulder (%lu, %d)",
            input.shoulder_grabs, input.shoulder_side);
        CHECK(pad.analog[VR_PAD_Y] == 0 && pad.analog[VR_PAD_B] == 0, "neither a switch nor a strike");
        frame.hand[VR_HAND_RIGHT].grip.position[0] = -0.18f;
        for (index = 0; index < 5; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.shoulder_grabs == 1 && pad.analog[VR_PAD_B] == 0, "held on, still one press, no strike (%lu)",
            input.shoulder_grabs);
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.shoulder_grabs == 2 && input.shoulder_side == VR_HAND_LEFT, "a press at the left shoulder (%lu, %d)",
            input.shoulder_grabs, input.shoulder_side);
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_B] == 255 && input.shoulder_grabs == 2, "before the body the grip strikes");
        /* (turned left, the right shoulder is ahead of where it was) */
        yawed(1.5707963f, frame.head.orientation);
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.05f;
        frame.hand[VR_HAND_RIGHT].grip.position[1] = -0.25f;
        frame.hand[VR_HAND_RIGHT].grip.position[2] = -0.18f;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.shoulder_grabs == 3 && input.shoulder_side == VR_HAND_RIGHT, "the shoulders turn with the head");
        /* where a player's hand let go over the shoulder, in the headset: by the ear, from before it to behind
        it, a little above and below the eyes; not before the chest, where the weapon is held */
        {
            static float const ears[][3] = {{0.15f, 0.0f, 0.0f}, {0.21f, 0.06f, 0.13f}, {0.12f, -0.05f, -0.09f},
                {-0.18f, 0.02f, 0.05f}};
            static float const chest[][3] = {{0.14f, -0.32f, -0.21f}, {0.14f, -0.2f, -0.25f}};
            unsigned long grabs;

            frame.head.orientation[1] = 0;
            frame.head.orientation[3] = 1;
            for (index = 0; index < 4; index++)
            {
                frame.hand[VR_HAND_RIGHT].buttons = 0;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                memcpy(frame.hand[VR_HAND_RIGHT].grip.position, ears[index], sizeof(ears[index]));
                frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
                grabs = input.shoulder_grabs;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                CHECK(input.shoulder_grabs == grabs + 1 && input.shoulder_side == (ears[index][0] > 0 ? VR_HAND_RIGHT :
                    VR_HAND_LEFT), "by the ear is a shoulder (%d: %lu, %d)", index, input.shoulder_grabs,
                    input.shoulder_side);
            }
            for (index = 0; index < 2; index++)
            {
                frame.hand[VR_HAND_RIGHT].buttons = 0;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                memcpy(frame.hand[VR_HAND_RIGHT].grip.position, chest[index], sizeof(chest[index]));
                frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
                grabs = input.shoulder_grabs;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                CHECK(input.shoulder_grabs == grabs, "before the chest is none (%d: %lu)", index, input.shoulder_grabs);
            }
            frame.hand[VR_HAND_RIGHT].buttons = 0;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }

        /* the hand points along its aim pose (not its grip pose, along the handle), its barrel turned up by
           the pitch */
        frame_of(&frame);
        yawed(1.0f, frame.hand[VR_HAND_RIGHT].grip.orientation);
        vr_hand_pointing(&frame.hand[VR_HAND_RIGHT], 0.5f, orientation);
        vr_rotate(orientation, ahead, forward);
        CHECK(close_to(forward[0], 0, 1e-4f) && close_to(forward[1], sinf(0.5f), 1e-4f) &&
            close_to(forward[2], -cosf(0.5f), 1e-4f), "the aim's -z turned 0.5 up (%f, %f, %f)", (double)forward[0],
            (double)forward[1], (double)forward[2]);

        /* the rumble: the body's, a hand on the weapon feels both motors, a free one the heavy; each weapon's shots
        the hands that hold it */
        {
            float motors[VR_HAND_COUNT][2];
            float const body[2] = { 0.2f, 0.9f }, still[2] = { 0.0f, 0.0f }, shot[2] = { 0.3f, 0.7f },
                second[2] = { 0.6f, 0.1f }, stronger[2] = { 0.1f, 0.95f };
            int const left = 1 << VR_HAND_LEFT, right = 1 << VR_HAND_RIGHT;

#define MOTORS(hand, heavy, light) (close_to(motors[hand][0], heavy, 1e-6f) && close_to(motors[hand][1], light, 1e-6f))
            vr_rumble_hands(body, still, still, 0, 0, motors);
            CHECK(MOTORS(VR_HAND_RIGHT, 0.2f, 0.9f) && MOTORS(VR_HAND_LEFT, 0.2f, 0.0f),
                "one hand: the weapon's feels both motors, the other the heavy");
            vr_rumble_hands(body, still, still, 0, left | right, motors);
            CHECK(MOTORS(VR_HAND_RIGHT, 0.2f, 0.9f) && MOTORS(VR_HAND_LEFT, 0.2f, 0.9f), "both hands on it: both feel both");
            vr_rumble_hands(body, still, still, 1, 0, motors);
            CHECK(MOTORS(VR_HAND_LEFT, 0.2f, 0.9f) && MOTORS(VR_HAND_RIGHT, 0.2f, 0.0f), "left-handed: mirrored");
            vr_rumble_hands(still, shot, still, 0, 0, motors);
            CHECK(MOTORS(VR_HAND_RIGHT, 0.3f, 0.7f) && MOTORS(VR_HAND_LEFT, 0.0f, 0.0f), "the weapon in hand's shot: its hand only");
            vr_rumble_hands(still, shot, still, 0, left | right, motors);
            CHECK(MOTORS(VR_HAND_RIGHT, 0.3f, 0.7f) && MOTORS(VR_HAND_LEFT, 0.3f, 0.7f), "held with both hands: both");
            vr_rumble_hands(still, shot, still, 0, left, motors);
            CHECK(MOTORS(VR_HAND_LEFT, 0.3f, 0.7f) && MOTORS(VR_HAND_RIGHT, 0.0f, 0.0f),
                "a mounted gun held by the left grip: the left hand only");
            vr_rumble_hands(still, still, second, 0, 0, motors);
            CHECK(MOTORS(VR_HAND_LEFT, 0.6f, 0.1f) && MOTORS(VR_HAND_RIGHT, 0.0f, 0.0f),
                "the other hand's weapon's shot: that hand only");
            vr_rumble_hands(still, still, second, 1, 0, motors);
            CHECK(MOTORS(VR_HAND_RIGHT, 0.6f, 0.1f) && MOTORS(VR_HAND_LEFT, 0.0f, 0.0f), "left-handed: the other hand the right");
            vr_rumble_hands(body, stronger, second, 0, 0, motors);
            CHECK(MOTORS(VR_HAND_RIGHT, 0.2f, 0.95f) && MOTORS(VR_HAND_LEFT, 0.6f, 0.1f),
                "all at once: each hand the strongest of its own");
#undef MOTORS
        }
        return 0;
    }
    CASE("haptic-mix") {
        struct vr_haptic_mix mix;
        float amplitude, seconds, frequency;

        memset(&mix, 0, sizeof(mix));
        CHECK(!vr_haptic_mix_next(&mix, 1.0, &amplitude, &seconds, &frequency), "nothing asked for: nothing sent");
        /* a shot, then a light tick inside it: the shot goes on */
        vr_haptic_mix_add(&mix, 1.0, 0.8f, 0.10f, 110.0f);
        CHECK(vr_haptic_mix_next(&mix, 1.0, &amplitude, &seconds, &frequency) && amplitude == 0.8f &&
            close_to(seconds, 0.10f, 1e-4f) && frequency == 110.0f, "the shot, at once (%f %f)", (double)amplitude, (double)seconds);
        CHECK(!vr_haptic_mix_next(&mix, 1.01, &amplitude, &seconds, &frequency), "sent once");
        vr_haptic_mix_add(&mix, 1.02, 0.2f, 0.20f, 0.0f);
        CHECK(!vr_haptic_mix_next(&mix, 1.02, &amplitude, &seconds, &frequency), "a lighter one does not cut it");
        CHECK(vr_haptic_mix_next(&mix, 1.11, &amplitude, &seconds, &frequency) && amplitude == 0.2f &&
            close_to(seconds, 0.11f, 1e-4f), "the shot over, what is left of the lighter (%f %f)", (double)amplitude, (double)seconds);
        /* a stronger one takes over at once, and gives back */
        vr_haptic_mix_add(&mix, 1.12, 0.6f, 0.03f, 0.0f);
        CHECK(vr_haptic_mix_next(&mix, 1.12, &amplitude, &seconds, &frequency) && amplitude == 0.6f, "a stronger one at once");
        CHECK(vr_haptic_mix_next(&mix, 1.16, &amplitude, &seconds, &frequency) && amplitude == 0.2f &&
            close_to(seconds, 0.06f, 1e-4f), "and the lighter again");
        CHECK(!vr_haptic_mix_next(&mix, 1.3, &amplitude, &seconds, &frequency), "all over");
        /* a pulse a tick, each as strong, renewed */
        vr_haptic_mix_add(&mix, 2.0, 0.3f, 0.05f, 0.0f);
        vr_haptic_mix_next(&mix, 2.0, &amplitude, &seconds, &frequency);
        vr_haptic_mix_add(&mix, 2.033, 0.3f, 0.05f, 0.0f);
        CHECK(vr_haptic_mix_next(&mix, 2.033, &amplitude, &seconds, &frequency) && close_to(seconds, 0.05f, 1e-4f), "renewed");
        /* the motors: each tick's in place of the last, a weaker one too, and a tick over them comes and goes */
        vr_haptic_mix_motors(&mix, 2.5, 1.0f, 0.05f, 110.0f);
        CHECK(vr_haptic_mix_next(&mix, 2.5, &amplitude, &seconds, &frequency) && amplitude == 1.0f, "a shot's first tick");
        vr_haptic_mix_motors(&mix, 2.533, 0.5f, 0.05f, 200.0f);
        CHECK(vr_haptic_mix_next(&mix, 2.533, &amplitude, &seconds, &frequency) && amplitude == 0.5f &&
            close_to(seconds, 0.05f, 1e-4f) && frequency == 200.0f, "its second, weaker, at once (%f %f)", (double)amplitude, (double)seconds);
        vr_haptic_mix_add(&mix, 2.54, 0.7f, 0.01f, 0.0f);
        CHECK(vr_haptic_mix_next(&mix, 2.54, &amplitude, &seconds, &frequency) && amplitude == 0.7f, "a stronger touch over it");
        CHECK(vr_haptic_mix_next(&mix, 2.56, &amplitude, &seconds, &frequency) && amplitude == 0.5f, "and the motors again");
        vr_haptic_mix_motors(&mix, 2.566, 0.0f, 0.05f, 0.0f);
        CHECK(!vr_haptic_mix_next(&mix, 2.566, &amplitude, &seconds, &frequency), "at rest: nothing more");
        /* more than are kept: the weakest gives way, and none to a weaker */
        memset(&mix, 0, sizeof(mix));
        for (index = 0; index < VR_HAPTIC_VOICES; index++)
            vr_haptic_mix_add(&mix, 3.0, 0.3f + 0.05f * (float)index, 1.0f, 0.0f);
        vr_haptic_mix_add(&mix, 3.0, 0.1f, 9.0f, 0.0f);
        CHECK(!vr_haptic_mix_next(&mix, 4.5, &amplitude, &seconds, &frequency), "a weaker one finds no place");
        vr_haptic_mix_add(&mix, 5.0, 4.0f, 0.1f, 0.0f);
        CHECK(vr_haptic_mix_next(&mix, 5.0, &amplitude, &seconds, &frequency) && amplitude == 1.0f, "no more than all");
        vr_haptic_mix_add(&mix, 6.0, 0.0f, 0.1f, 0.0f);
        vr_haptic_mix_add(&mix, 6.0, 0.5f, 0.0f, 0.0f);
        CHECK(!vr_haptic_mix_next(&mix, 6.0, &amplitude, &seconds, &frequency), "of no strength or no time: none");
        return 0;
    }
    CASE("feel") {
        /* a shot as the controllers feel it: how strong, how low, and its kick (the values are the tags') */
        float const light[2] = { 0.0f, 0.75f }, heavy[2] = { 0.8f, 0.0f }, even[2] = { 0.5f, 0.5f }, none[2] = { 0.0f, 0.0f };
        float amplitude, low, high, middle, peak, trough;
        struct vr_kick kick;
        int tick;

        vr_rumble_feel(light, 0.0f, &amplitude, &high);
        CHECK(close_to(amplitude, 0.75f, 1e-6f), "a new shot as strong as its motor (%f)", (double)amplitude);
        vr_rumble_feel(heavy, 0.0f, &amplitude, &low);
        CHECK(close_to(amplitude, 0.8f, 1e-6f), "the heavy motor as well (%f)", (double)amplitude);
        vr_rumble_feel(even, 0.0f, &amplitude, &middle);
        CHECK(low >= 80.0f && low < middle && middle < high && high <= 320.0f, "the heavy motor's the lower (%f %f %f Hz)",
            (double)low, (double)middle, (double)high);
        vr_rumble_feel(none, 0.5f, &amplitude, &low);
        CHECK(amplitude == 0.0f && low == 0.0f, "no motor, nothing (%f)", (double)amplitude);
        vr_rumble_feel(even, 0.5f, &amplitude, &low);
        CHECK(close_to(amplitude, 0.5f, 1e-6f), "one that lasts stays as strong (%f)", (double)amplitude);

        /* the assault rifle: a shot every second tick, 0.75 fading out in 0.1 s, on what is left of the last one */
        {
            float previous = 0.0f;

            peak = trough = 0.0f;
            for (tick = 0; tick < 12; tick++)
            {
                float motors[2] = { 0.0f, 0.0f };

                motors[1] = tick % 2 ? 0.5f : 0.75f + (tick ? 0.25f : 0.0f);
                vr_rumble_feel(motors, previous, &amplitude, &high);
                previous = motors[1];
                if (tick % 2)
                    trough = amplitude;
                else
                    peak = amplitude;
            }
            CHECK(peak >= 3.0f * trough && trough > 0.0f, "an automatic weapon's shots are felt apart (%f, %f)", (double)peak,
                (double)trough);
        }

        /* the kick: the sniper rifle's shake (0.025 units, 0.2 s) a strong one, over within 0.15 s */
        memset(&kick, 0, sizeof(kick));
        CHECK(vr_kick_next(&kick) == 0.0f, "no shot, no kick");
        vr_kick_start(&kick, 0.025f, 0.0f, 0.2f);
        amplitude = vr_kick_next(&kick);
        CHECK(amplitude > 0.8f && amplitude < 0.9f, "the sniper rifle's kick (%f)", (double)amplitude);
        for (tick = 1; tick < 5; tick++)
        {
            float next = vr_kick_next(&kick);

            CHECK(next < amplitude, "it fades (%d: %f, %f)", tick, (double)amplitude, (double)next);
            amplitude = next;
        }
        CHECK(vr_kick_next(&kick) == 0.0f, "and is over");
        vr_kick_start(&kick, 0.0f, 0.009f, 0.05f);
        amplitude = vr_kick_next(&kick);
        CHECK(amplitude > 0.2f && amplitude < 0.3f, "the assault rifle's a light one, of its turn (%f)", (double)amplitude);
        vr_kick_start(&kick, 0.05f, 0.017f, 0.5f);
        CHECK(vr_kick_next(&kick) == 1.0f, "the Scorpion's no stronger than the motor");
        vr_kick_start(&kick, 0.0f, 0.009f, 0.05f);
        CHECK(vr_kick_next(&kick) > 0.7f, "a light one leaves a stronger one its own");
        memset(&kick, 0, sizeof(kick));
        vr_kick_start(&kick, 0.0f, 0.0f, 0.2f);
        vr_kick_start(&kick, 0.03f, 0.0f, 0.0f);
        CHECK(vr_kick_next(&kick) == 0.0f, "a shot that does not shake the camera does not kick");
        return 0;
    }
    CASE("ray") {
        struct vr_pose aim, panel;
        float u = -1, v = -1;

        memset(&aim, 0, sizeof(aim));
        memset(&panel, 0, sizeof(panel));
        aim.orientation[3] = panel.orientation[3] = 1;
        panel.position[2] = -2;
        CHECK(vr_ray_panel(&aim, &panel, 2.4f, 1.8f, &u, &v) && close_to(u, 0.5f, 1e-5f) && close_to(v, 0.5f, 1e-5f),
            "straight ahead, the middle (%f, %f)", (double)u, (double)v);
        yawed(atanf(0.6f / 2), aim.orientation);
        CHECK(vr_ray_panel(&aim, &panel, 2.4f, 1.8f, &u, &v) && close_to(u, 0.25f, 1e-5f) && close_to(v, 0.5f, 1e-5f),
            "turned left, left of the middle (%f)", (double)u);
        memset(aim.orientation, 0, sizeof(aim.orientation));
        aim.orientation[3] = 1;
        aim.position[1] = 0.45f;
        CHECK(vr_ray_panel(&aim, &panel, 2.4f, 1.8f, &u, &v) && close_to(v, 0.25f, 1e-5f), "higher, nearer the top (%f)",
            (double)v);
        aim.position[1] = 1.0f;
        CHECK(!vr_ray_panel(&aim, &panel, 2.4f, 1.8f, &u, &v), "above it, not on it");
        aim.position[1] = 0;
        yawed(3.14159265f, aim.orientation);
        CHECK(!vr_ray_panel(&aim, &panel, 2.4f, 1.8f, &u, &v), "pointing away, not");
        memset(aim.orientation, 0, sizeof(aim.orientation));
        aim.orientation[3] = 1;
        aim.position[2] = -3;
        CHECK(!vr_ray_panel(&aim, &panel, 2.4f, 1.8f, &u, &v), "behind it, not");
        /* a panel turned to face along +x, the hand left of it pointing right */
        yawed(-1.5707963f, panel.orientation);
        panel.position[0] = 2;
        panel.position[2] = 0;
        aim.position[2] = -0.3f;
        yawed(-1.5707963f, aim.orientation);
        CHECK(vr_ray_panel(&aim, &panel, 2.4f, 1.8f, &u, &v) && close_to(v, 0.5f, 1e-5f) && close_to(u, 0.375f, 1e-5f),
            "a turned panel (%f, %f)", (double)u, (double)v);
        return 0;
    }
    CASE("bindings") {
        unsigned char bindings[VR_ROLE_COUNT][VR_CONTROL_COUNT];

        CHECK(vr_input_bindings_parse("", bindings) == 0, "nothing to read");
        CHECK(bindings[VR_ROLE_MAIN][VR_CONTROL_TRIGGER] == VR_BIND_FIRE &&
            bindings[VR_ROLE_MAIN][VR_CONTROL_GRIP] == VR_BIND_MELEE &&
            bindings[VR_ROLE_MAIN][VR_CONTROL_LOWER] == VR_BIND_JUMP &&
            bindings[VR_ROLE_MAIN][VR_CONTROL_UPPER] == VR_BIND_ACTION &&
            bindings[VR_ROLE_MAIN][VR_CONTROL_CLICK] == VR_BIND_ZOOM, "the main hand's defaults");
        CHECK(bindings[VR_ROLE_OFF][VR_CONTROL_TRIGGER] == VR_BIND_THROW_GRENADE &&
            bindings[VR_ROLE_OFF][VR_CONTROL_GRIP] == VR_BIND_FLASHLIGHT &&
            bindings[VR_ROLE_OFF][VR_CONTROL_LOWER] == VR_BIND_SWITCH_GRENADE &&
            bindings[VR_ROLE_OFF][VR_CONTROL_UPPER] == VR_BIND_SWITCH_WEAPON &&
            bindings[VR_ROLE_OFF][VR_CONTROL_CLICK] == VR_BIND_CROUCH, "the off hand's");
        CHECK(vr_input_bindings_parse(" main.lower=action,off.click=none;main.upper=jump\t", bindings) == 0,
            "three items, all understood");
        CHECK(bindings[VR_ROLE_MAIN][VR_CONTROL_LOWER] == VR_BIND_ACTION &&
            bindings[VR_ROLE_MAIN][VR_CONTROL_UPPER] == VR_BIND_JUMP &&
            bindings[VR_ROLE_OFF][VR_CONTROL_CLICK] == VR_BIND_NONE, "each in its place");
        CHECK(bindings[VR_ROLE_MAIN][VR_CONTROL_TRIGGER] == VR_BIND_FIRE &&
            bindings[VR_ROLE_OFF][VR_CONTROL_UPPER] == VR_BIND_SWITCH_WEAPON, "the others the defaults");
        CHECK(vr_input_bindings_parse("main.lower=fly side.grip=melee main.wing=jump junk main.lower main.click=zoomed",
            bindings) == 6, "six not understood (%d)", vr_input_bindings_parse("main.lower=fly side.grip=melee "
            "main.wing=jump junk main.lower main.click=zoomed", bindings));
        CHECK(bindings[VR_ROLE_MAIN][VR_CONTROL_LOWER] == VR_BIND_JUMP &&
            bindings[VR_ROLE_MAIN][VR_CONTROL_CLICK] == VR_BIND_ZOOM, "and left out");

        /* in the game: the buttons as bound */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 0);
        vr_input_bindings_parse("main.lower=action main.upper=jump main.trigger=jump off.trigger=fire "
            "main.click=scoreboard off.grip=zoom", settings.bindings);
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_LOWER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_X] == 255 && pad.analog[VR_PAD_A] == 0, "the lower button acts");
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_UPPER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_A] == 255 && pad.analog[VR_PAD_X] == 0, "the upper jumps");
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_TRIGGER;
        frame.hand[VR_HAND_RIGHT].trigger = 0.9f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_A] == 255 && pad.analog[VR_PAD_RIGHT_TRIGGER] == 0, "the main trigger jumps, firing not");
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].trigger = 0.5f;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_STICK;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 128 && pad.analog[VR_PAD_LEFT_TRIGGER] == 0,
            "the off trigger fires, as far as pulled (%d)", pad.analog[VR_PAD_RIGHT_TRIGGER]);
        CHECK((pad.buttons & VR_PAD_BACK) && !(pad.buttons & VR_PAD_RIGHT_THUMB), "the main click shows the scores");
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK((pad.buttons & VR_PAD_RIGHT_THUMB) && pad.analog[VR_PAD_WHITE] == 0, "the off grip zooms");

        /* with the gestures, the off grip's action is the tap at the head's */
        memset(&input, 0, sizeof(input));
        settings.gestures = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!(pad.buttons & VR_PAD_RIGHT_THUMB), "the off grip away from the head does nothing");
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.02f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.02f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = -0.15f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK((pad.buttons & VR_PAD_RIGHT_THUMB) && pad.analog[VR_PAD_WHITE] == 0, "at the visor it zooms");
        return 0;
    }
    CASE("labels") {
        char label[64];
        int icon;

#define LABEL(weapon_hand, lettered, icon, text) \
        CHECK(vr_input_label(&settings, weapon_hand, lettered, icon, label, sizeof(label)) && !strcmp(label, text), text)
        CHECK(vr_input_bindings_parse("", settings.bindings) == 0, "the defaults");
        settings.left_handed = settings.move_stick = 0;
        settings.gestures = 1;
        LABEL(VR_HAND_RIGHT, 1, 18, "B");
        LABEL(VR_HAND_RIGHT, 1, 22, "A");
        LABEL(VR_HAND_RIGHT, 1, 24, "Y");
        LABEL(VR_HAND_RIGHT, 1, 25, "X");
        LABEL(VR_HAND_RIGHT, 1, 19, "L Trigger");
        LABEL(VR_HAND_RIGHT, 1, 20, "R Trigger");
        LABEL(VR_HAND_RIGHT, 1, 26, "L Stick");
        LABEL(VR_HAND_RIGHT, 1, 27, "R Stick");
        LABEL(VR_HAND_RIGHT, 1, 30, "L Stick");
        LABEL(VR_HAND_RIGHT, 1, 31, "R Stick");
        LABEL(VR_HAND_RIGHT, 1, 12, "Menu");
        LABEL(VR_HAND_RIGHT, 1, 13, "Menu");
        LABEL(VR_HAND_RIGHT, 1, 28, "A");
        LABEL(VR_HAND_RIGHT, 1, 29, "B");
        /* a pad's own buttons are the actions they are on it */
        LABEL(VR_HAND_RIGHT, 1, 2, "B");
        LABEL(VR_HAND_RIGHT, 1, 3, "Y");
        LABEL(VR_HAND_RIGHT, 1, 7, "R Trigger");
        /* the gestures' */
        LABEL(VR_HAND_RIGHT, 1, 23, "Punch");
        LABEL(VR_HAND_RIGHT, 1, 21, "L Grip at helmet");
        settings.gestures = 0;
        LABEL(VR_HAND_RIGHT, 1, 23, "R Grip");
        LABEL(VR_HAND_RIGHT, 1, 21, "L Grip");
        /* both controllers with the same letters (Index) */
        LABEL(VR_HAND_RIGHT, 0, 18, "R B");
        LABEL(VR_HAND_RIGHT, 0, 25, "L A");
        /* the weapon in the left hand: the triggers' and the grips' alone */
        LABEL(VR_HAND_LEFT, 1, 20, "L Trigger");
        LABEL(VR_HAND_LEFT, 1, 19, "R Trigger");
        LABEL(VR_HAND_LEFT, 1, 23, "L Grip");
        LABEL(VR_HAND_LEFT, 1, 18, "B");
        settings.left_handed = 1;
        LABEL(VR_HAND_LEFT, 1, 18, "Y");
        LABEL(VR_HAND_LEFT, 1, 31, "L Stick");
        LABEL(VR_HAND_LEFT, 1, 30, "R Stick");
        settings.left_handed = 0;
        /* as they are set */
        CHECK(vr_input_bindings_parse("main.lower=action main.upper=jump off.click=none", settings.bindings) == 0, "set");
        LABEL(VR_HAND_RIGHT, 1, 18, "A");
        LABEL(VR_HAND_RIGHT, 1, 22, "B");
        LABEL(VR_HAND_RIGHT, 1, 26, "Unbound");
        for (icon = -1; icon < 256; icon++)
        {
            int named = (icon >= 0 && icon < 8) || (icon >= 12 && icon < 32);

            CHECK(vr_input_label(&settings, VR_HAND_RIGHT, 1, icon, label, sizeof(label)) == named, "the icons with a name");
        }
#undef LABEL
        return 0;
    }
    CASE("reload") {
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.physical = 1;
        settings.reload_gesture = settings.can_reload[VR_ROLE_MAIN] = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_weapon_taken(&input);
        frame.hand[VR_HAND_RIGHT].grip.position[1] = -0.3f;
        frame.hand[VR_HAND_RIGHT].grip.position[2] = -0.4f;
        /* at the hip, away from the weapon: the grip takes a magazine, and nothing is pressed yet */
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.25f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.7f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.magazine && input.magazines_taken == 1, "taken at the hip (%d)", input.magazine);
        CHECK(!pad.buttons && !pad.analog[VR_PAD_X], "nothing pressed yet");
        /* brought to the weapon: the reload's press, once */
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.1f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.3f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = -0.45f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.reload[VR_ROLE_MAIN] && !input.reload[VR_ROLE_OFF] && !input.magazine && input.reloads == 1, "the reload");
        CHECK(!pad.buttons && !pad.analog[VR_PAD_X], "no action, which by a vehicle would board it");
        for (index = 0; index < 60; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.reload[VR_ROLE_MAIN] && input.reloads == 1, "one press, held on it is only a hold");
        /* let go on the way: nothing */
        frame.hand[VR_HAND_LEFT].buttons = 0;
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.25f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.7f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = 0.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.magazine && input.magazines_taken == 2, "taken again");
        /* the hand's grip counts as closed till it is all but open; not seen for a moment, or the weapon not sure for a
        frame that it needs one, it keeps the magazine */
        CHECK(vr_input_kept(&input, &settings) == 1 << VR_HAND_LEFT, "that hand's grip kept (%d)", vr_input_kept(&input, &settings));
        frame.hand[VR_HAND_LEFT].tracked = 0;
        settings.can_reload[VR_ROLE_MAIN] = 0;
        for (index = 0; index < (int)(0.2f / SECONDS); index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.magazine, "not seen for 0.2 s: still there");
        frame.hand[VR_HAND_LEFT].tracked = 1;
        settings.can_reload[VR_ROLE_MAIN] = 1;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.magazine && input.magazines_taken == 2 && input.magazine_unsure == 0.0f, "seen again, the same one");
        frame.hand[VR_HAND_LEFT].tracked = 0;
        for (index = 0; index < (int)(0.4f / SECONDS); index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.magazine && !vr_input_kept(&input, &settings), "not seen for long: gone");
        frame.hand[VR_HAND_LEFT].tracked = 1;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.magazine && input.magazines_taken == 3, "and taken anew");
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.magazine, "let go");
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.1f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.3f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = -0.45f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.reload[VR_ROLE_MAIN] && input.reloads == 1, "nothing brought, nothing reloaded");
        /* a grip pressed elsewhere, or a weapon with nothing to take, or a weapon on the ground in reach, or the
        setting off: no magazine */
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.5f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.2f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = -0.2f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.magazine, "not at the hip");
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.25f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.7f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = 0.0f;
        settings.can_reload[VR_ROLE_MAIN] = 0;
        for (index = 0; index < 30; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.magazine, "nothing to take");
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        settings.can_reload[VR_ROLE_MAIN] = 1;
        settings.grab_reach[VR_HAND_LEFT] = 1;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.magazine, "a weapon on the ground comes first");
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        settings.grab_reach[VR_HAND_LEFT] = 0;
        settings.reload_gesture = 0;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.magazine, "the setting off");
        return 0;
    }
    CASE("scope-tap") {
        /* a finger on the scope: the flashlight's button, whatever the off grip's is, and not twice */
        int presses = 0;

        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.bindings[VR_ROLE_OFF][VR_CONTROL_GRIP] = VR_BIND_NONE;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_WHITE] == 0, "nothing yet");
        vr_input_light(&input);
        for (index = 0; index < 30; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            presses += pad.analog[VR_PAD_WHITE] == 255;
        }
        CHECK(presses >= 8 && presses <= 11, "pressed for a tenth of a second (%d frames)", presses);
        /* the hand is at the head: its grip closed as it leaves is no second press, but later it is one */
        settings = settings_of(0, 0.5f, 1);
        vr_input_light(&input);
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.02f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.02f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = -0.18f;
        for (index = 0, presses = 0; index < 60; index++)
        {
            frame.hand[VR_HAND_LEFT].buttons = index >= 20 ? VR_BUTTON_GRIP : 0;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            presses += index >= 15 && pad.analog[VR_PAD_WHITE] == 255;
        }
        CHECK(presses == 0, "the grip just after presses nothing (%d)", presses);
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_WHITE] == 255, "and later it does");
        return 0;
    }
    CASE("scope-trigger") {
        /* a trigger pulled at the scope's lamp is the lamp's until it is let go: no microphone (the hand is at the
           helmet too), no grenade in the hand, none thrown from the fore-end */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.talk_gesture = settings.throw_gesture = settings.physical = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_weapon_taken(&input);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        memcpy(frame.hand[VR_HAND_LEFT].grip.position, frame.head.position, sizeof(frame.head.position));
        frame.hand[VR_HAND_LEFT].grip.position[1] -= 0.1f;
        frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.15f;
        settings.scope = 1 << VR_HAND_LEFT;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        for (index = 0; index < 20; index++)
        {
            /* (it leaves the scope with its trigger held) */
            if (index == 10)
                settings.scope = 0;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(!input.talking && !input.grenade_held[VR_HAND_LEFT] && pad.analog[VR_PAD_LEFT_TRIGGER] == 0,
                "the lamp's alone (%d: %d, %d, %d)", index, input.talking, input.grenade_held[VR_HAND_LEFT],
                pad.analog[VR_PAD_LEFT_TRIGGER]);
        }
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.throws == 0, "nothing thrown as it is let go");
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.talking, "the next one, away from the scope, is the helmet's");
        /* one pulled before the hand came to the scope stays what it was */
        settings.scope = 1 << VR_HAND_LEFT;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.talking, "and stays so");
        /* on the fore-end */
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        memcpy(frame.hand[VR_HAND_LEFT].grip.position, frame.hand[VR_HAND_RIGHT].grip.position,
            sizeof(frame.hand[VR_HAND_LEFT].grip.position));
        frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.3f;
        memcpy(frame.hand[VR_HAND_LEFT].aim.position, frame.hand[VR_HAND_LEFT].grip.position,
            sizeof(frame.hand[VR_HAND_LEFT].aim.position));
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.supporting, "it holds the weapon too");
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.aimed_throws == 0 && pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "no grenade from the fore-end");
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        settings.scope = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.aimed_throws == 0, "nor with the eye away from it");
        /* the trigger as the game's button, held: whose it was as it was pulled, wherever the hand goes */
        for (index = 0; index < 2; index++)
        {
            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            frame_of(&frame);
            settings.scope = index << VR_HAND_LEFT;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            frame.hand[VR_HAND_LEFT].trigger = 1.0f;
            frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            settings.scope = !index << VR_HAND_LEFT;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK((pad.analog[VR_PAD_LEFT_TRIGGER] == 0) == index, "pulled %s the scope, it stays so (%d)",
                index ? "at" : "away from", pad.analog[VR_PAD_LEFT_TRIGGER]);
        }
        return 0;
    }
    CASE("reload-steps") {
        /* a weapon whose reload the hands do step by step (vr_render_reload) */
        struct vr_hand *left = &frame.hand[VR_HAND_LEFT], *right = &frame.hand[VR_HAND_RIGHT];

        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.physical = 1;
        settings.reload_gesture = settings.can_reload[VR_ROLE_MAIN] = 1;
        settings.reload = VR_RELOAD_HAS_STEPS;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_weapon_taken(&input);
        right->grip.position[1] = -0.3f;
        right->grip.position[2] = -0.4f;
        /* the hand by a part of the weapon: its grip is for that, not a hold with both */
        left->grip.position[0] = 0.1f;
        left->grip.position[1] = -0.3f;
        left->grip.position[2] = -0.55f;
        settings.reload |= VR_RELOAD_NEAR;
        CHECK(vr_input_kept(&input, &settings) == 1 << VR_HAND_LEFT, "that hand's grip kept");
        left->buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.hold == VR_HELD_ONE && !input.reload[VR_ROLE_MAIN], "not held with both, nothing pressed");
        /* the first step done: the button's press, once */
        settings.reload_presses++;
        settings.reload |= VR_RELOAD_BEGUN | VR_RELOAD_DRY;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.reload[VR_ROLE_MAIN] && !input.magazine, "the game reloads");
        for (index = 0; index < 60; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.reload[VR_ROLE_MAIN] && input.reloads == 0, "once");
        /* its magazine out: it does not fire; one from the hip, though the game needs none now, is not in till the
        weapon has taken it */
        right->trigger = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!pad.analog[VR_PAD_RIGHT_TRIGGER], "it fires without a magazine");
        right->trigger = 0.0f;
        settings.can_reload[VR_ROLE_MAIN] = 0;
        settings.reload &= ~VR_RELOAD_NEAR;
        left->buttons = 0;
        left->grip.position[0] = -0.25f;
        left->grip.position[1] = -0.7f;
        left->grip.position[2] = 0.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        left->buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.magazine, "no magazine at the hip");
        left->grip.position[0] = 0.1f;
        left->grip.position[1] = -0.3f;
        left->grip.position[2] = -0.45f;
        for (index = 0; index < 30; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.magazine && input.reloads == 0, "in before it is in");
        settings.reload = VR_RELOAD_HAS_STEPS | VR_RELOAD_BEGUN | VR_RELOAD_FED;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.magazine && !input.reload[VR_ROLE_MAIN], "in the hand and the weapon both");
        right->trigger = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER], "it does not fire again");
        /* the gestures off: the hands press nothing */
        settings.reload_gesture = 0;
        settings.reload_presses++;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.reload[VR_ROLE_MAIN], "pressed with the setting off");
        return 0;
    }
    CASE("whip") {
        struct vr_hand *right = &frame.hand[VR_HAND_RIGHT], *left = &frame.hand[VR_HAND_LEFT];
        float pitch = 0.0f;
        unsigned long whips;

/* a hand pitched to DEGREES (up over 0) over MILLISECONDS, slow at both ends, moving DOWN metres meanwhile */
#define TO(HAND, DEGREES, MILLISECONDS, DOWN) do { \
        int step_, steps_ = (int)((MILLISECONDS) * 0.001f / SECONDS + 0.5f); float from_ = pitch, was_ = 0.0f; \
        for (step_ = 1; step_ <= steps_; step_++) { \
            float part_ = 0.5f - 0.5f * cosf(3.14159265f * step_ / steps_); \
            pitch = from_ + ((DEGREES) - from_) * part_; \
            (HAND)->aim.orientation[0] = sinf(pitch * 0.00872665f) * cosf(tilt * 0.5f); \
            (HAND)->aim.orientation[1] = -sinf(pitch * 0.00872665f) * sinf(tilt * 0.5f) * -1.0f; \
            (HAND)->aim.orientation[2] = cosf(pitch * 0.00872665f) * sinf(tilt * 0.5f); \
            (HAND)->aim.orientation[3] = cosf(pitch * 0.00872665f) * cosf(tilt * 0.5f); \
            memcpy((HAND)->grip.orientation, (HAND)->aim.orientation, sizeof((HAND)->grip.orientation)); \
            (HAND)->grip.position[1] -= (DOWN) * (part_ - was_); was_ = part_; \
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad); } } while (0)
#define STILL(STEPS) do { int step_; for (step_ = 0; step_ < (STEPS); step_++) \
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad); } while (0)
/* a whip: 25 degrees up in 0.15 s, 75 down in 0.11 (1070 a second at its fastest), and back */
#define WHIP(HAND) do { TO(HAND, 25.0f, 150, 0.0f); TO(HAND, -50.0f, 110, 0.05f); STILL(9); TO(HAND, 0.0f, 300, -0.05f); STILL(60); } while (0)
/* what must do nothing */
#define NONE_OF(WHAT) do { STILL(60); CHECK(input.whips[VR_HAND_RIGHT] == whips, "%s (%lu)", WHAT, input.whips[VR_HAND_RIGHT]); \
            whips = input.whips[VR_HAND_RIGHT]; } while (0)
        float tilt = 0.0f;

        /* one weapon, in the right hand: the other is free to reload it */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.physical = settings.drop = settings.dual = 1;
        settings.reload_gesture = settings.can_reload[VR_ROLE_MAIN] = settings.can_reload[VR_ROLE_OFF] = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_weapon_taken(&input);
        right->grip.position[1] = -0.3f;
        right->grip.position[2] = -0.4f;
        right->buttons = VR_BUTTON_GRIP;
        STILL(60);
        whips = 0;
        WHIP(right);
        NONE_OF("one weapon whipped");
        /* one with no magazine to hold: whipped, and nothing at the hip */
        settings.reload = VR_RELOAD_WHIPPED;
        STILL(60);
        WHIP(right);
        CHECK(input.whips[VR_HAND_RIGHT] == 1, "the needler, whipped alone (%lu)", input.whips[VR_HAND_RIGHT]);
        left->grip.position[0] = -0.25f;
        left->grip.position[1] = -0.7f;
        left->grip.position[2] = 0.0f;
        STILL(2);
        left->buttons = VR_BUTTON_GRIP;
        STILL(2);
        CHECK(!input.magazine, "a magazine that cannot be seen");
        settings.reload = 0;
        left->buttons = 0;
        STILL(2);
        left->buttons = VR_BUTTON_GRIP;
        STILL(2);
        CHECK(input.magazine, "one that can");
        left->buttons = 0;
        STILL(60);
        input.whips[VR_HAND_RIGHT] = 0;
        /* a weapon in the left hand too */
        settings.shoulder_full[VR_HAND_LEFT] = 1;
        at_shoulder(&frame, VR_HAND_LEFT, VR_HAND_LEFT);
        left->buttons = VR_BUTTON_GRIP;
        STILL(1);
        CHECK(input.off_holding, "a weapon in each hand");
        settings.shoulder_full[VR_HAND_LEFT] = 0;
        left->grip.position[0] = -0.3f;
        left->grip.position[1] = -0.3f;
        left->grip.position[2] = -0.4f;
        STILL(90);
        /* its weapon alone, at the stop, once, and no action */
        TO(right, 25.0f, 150, 0.0f);
        CHECK(!input.whips[VR_HAND_RIGHT], "not at the top");
        TO(right, -50.0f, 110, 0.05f);
        STILL(4);
        CHECK(input.whips[VR_HAND_RIGHT] == 1 && input.reload[VR_ROLE_MAIN] && !input.reload[VR_ROLE_OFF],
            "the whip reloads (%lu)", input.whips[VR_HAND_RIGHT]);
        CHECK(!pad.buttons && !pad.analog[VR_PAD_X], "no action");
        TO(right, 0.0f, 150, -0.05f);
        STILL(60);
        CHECK(input.whips[VR_HAND_RIGHT] == 1 && !input.reload[VR_ROLE_MAIN], "once, and it ends");
        /* held tilted: about the hand's own side to side */
        tilt = 0.9f;
        TO(right, 0.0f, 50, 0.0f);
        STILL(60);
        WHIP(right);
        CHECK(input.whips[VR_HAND_RIGHT] == 2, "a slanted one too (%lu)", input.whips[VR_HAND_RIGHT]);
        tilt = 0.0f;
        TO(right, 0.0f, 50, 0.0f);
        STILL(60);
        WHIP(right);
        CHECK(input.whips[VR_HAND_RIGHT] == 3, "straight again (%lu)", input.whips[VR_HAND_RIGHT]);
        whips = 3;
        /* lowered to the floor and kept there, and back; up and down gently */
        TO(right, -70.0f, 400, 0.1f);
        NONE_OF("aimed down at a foe");
        STILL(180);
        NONE_OF("kept at the floor");
        TO(right, 0.0f, 200, -0.1f);
        NONE_OF("raised");
        TO(right, 18.0f, 200, 0.0f);
        TO(right, -18.0f, 300, 0.05f);
        NONE_OF("up and down gently");
        TO(right, 0.0f, 300, -0.05f);
        STILL(60);
        /* a weaker one: only with nothing left in the weapon */
        TO(right, 25.0f, 150, 0.0f);
        TO(right, -32.0f, 110, 0.05f);
        STILL(4);
        NONE_OF("a weak one with rounds left");
        TO(right, 0.0f, 300, -0.05f);
        STILL(60);
        settings.can_reload[VR_ROLE_MAIN] = VR_RELOAD_EMPTY;
        TO(right, 25.0f, 150, 0.0f);
        TO(right, -32.0f, 110, 0.05f);
        STILL(60);
        CHECK(input.whips[VR_HAND_RIGHT] == whips + 1, "a weak one of an empty weapon");
        whips++;
        settings.can_reload[VR_ROLE_MAIN] = 1;
        TO(right, 0.0f, 300, -0.05f);
        STILL(60);
        /* a runner's arms, one against the other, each stroke as sharp as a whip */
        for (index = 0; index < 8; index++)
        {
            int step;

            for (step = 0; step < 26; step++)
            {
                left->grip.position[1] += (index & 1 ? 0.6f : -0.6f) / 26.0f;
                right->grip.position[1] -= (index & 1 ? 0.6f : -0.6f) / 26.0f;
                if (step < 13)
                    pitch = index & 1 ? 25.0f - 75.0f * step / 12.0f : -50.0f + 75.0f * step / 12.0f;
                right->aim.orientation[0] = sinf(pitch * 0.00872665f);
                right->aim.orientation[1] = right->aim.orientation[2] = 0.0f;
                right->aim.orientation[3] = cosf(pitch * 0.00872665f);
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            }
        }
        NONE_OF("running arms");
        TO(right, 0.0f, 300, 0.0f);
        STILL(60);
        /* just after a blow of the other hand, and as the weapon came */
        input.strikes++;
        WHIP(right);
        NONE_OF("after a blow");
        settings.weapon++;
        TO(right, 25.0f, 150, 0.0f);
        TO(right, -50.0f, 110, 0.05f);
        NONE_OF("a weapon just drawn");
        TO(right, 0.0f, 300, -0.05f);
        STILL(60);
        /* a full weapon, the trigger held, the setting off */
        settings.can_reload[VR_ROLE_MAIN] = 0;
        WHIP(right);
        NONE_OF("a full weapon");
        settings.can_reload[VR_ROLE_MAIN] = 1;
        right->buttons |= VR_BUTTON_TRIGGER;
        WHIP(right);
        right->buttons = VR_BUTTON_GRIP;
        NONE_OF("one that fires");
        settings.reload_gesture = 0;
        WHIP(right);
        settings.reload_gesture = 1;
        NONE_OF("the setting off");
        /* the left's reloads the left's */
        pitch = 0.0f;
        TO(left, 25.0f, 150, 0.0f);
        TO(left, -50.0f, 110, 0.05f);
        STILL(4);
        CHECK(input.whips[VR_HAND_LEFT] == 1 && input.reload[VR_ROLE_OFF] && !input.reload[VR_ROLE_MAIN],
            "the left's whip reloads the left's (%lu)", input.whips[VR_HAND_LEFT]);
        TO(left, 0.0f, 300, -0.05f);
        STILL(60);
        /* a shotgun fired, its pump the hand's: no shot till it was worked,
        by one whip too, which reloads nothing and does with a full weapon */
        input.off_holding = 0;
        settings.can_reload[VR_ROLE_MAIN] = 0;
        settings.reload = VR_RELOAD_PUMP;
        pitch = 0.0f;
        whips = input.whips[VR_HAND_RIGHT];
        right->buttons = VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
        right->trigger = 1.0f;
        STILL(60);
        CHECK(!pad.analog[VR_PAD_RIGHT_TRIGGER], "it does not fire");
        WHIP(right);
        CHECK(input.whips[VR_HAND_RIGHT] == whips + 1 && !input.reload[VR_ROLE_MAIN], "whipped: pumped, not reloaded (%lu)",
            input.whips[VR_HAND_RIGHT] - whips);
        right->buttons = VR_BUTTON_GRIP;
        right->trigger = 0.0f;
        /* pumped before the game's time between two shots is over: a pull is kept */
        settings.reload = VR_RELOAD_WAITS;
        STILL(5);
        CHECK(!pad.analog[VR_PAD_RIGHT_TRIGGER], "none pulled");
        right->buttons = VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
        right->trigger = 1.0f;
        STILL(3);
        right->buttons = VR_BUTTON_GRIP;
        right->trigger = 0.0f;
        STILL(15);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255, "kept till it is ready");
        settings.reload = 0;
        STILL(5);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255, "and a moment more");
        STILL(10);
        CHECK(!pad.analog[VR_PAD_RIGHT_TRIGGER], "once");
        return 0;
#undef TO
#undef STILL
#undef WHIP
#undef NONE_OF
    }
    CASE("each") {
        struct vr_hand *right = &frame.hand[VR_HAND_RIGHT], *left = &frame.hand[VR_HAND_LEFT];
        int layout, main_hand, hand;

        /* a weapon in each hand, by either layout and with either hand's the one in hand: the button above, under
           each hand, reloads that hand's weapon and does nothing to the other's */
        for (layout = 0; layout < 2; layout++)
        {
            for (main_hand = 0; main_hand < VR_HAND_COUNT; main_hand++)
            {
                memset(&input, 0, sizeof(input));
                settings = settings_of(layout, 0.5f, 1);
                settings.physical = settings.drop = settings.dual = settings.places = 1;
                frame_of(&frame);
                right->grip.position[0] = 0.3f;
                left->grip.position[0] = -0.3f;
                right->grip.position[1] = left->grip.position[1] = -0.4f;
                right->grip.position[2] = left->grip.position[2] = -0.4f;
                right->buttons = left->buttons = VR_BUTTON_GRIP;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                input.left_handed = main_hand == VR_HAND_LEFT;
                input.holding = input.gripped = input.off_holding = input.off_gripped = 1;
                for (index = 0; index < 20; index++)
                    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                CHECK(input.off_holding && input.holding, "a weapon in each");
                for (hand = 0; hand < VR_HAND_COUNT; hand++)
                {
                    int role = hand == main_hand ? VR_ROLE_MAIN : VR_ROLE_OFF;
                    /* (the layout's action is under its own hand) */
                    int acts = hand == (layout ? VR_HAND_LEFT : VR_HAND_RIGHT);

                    frame.hand[hand].buttons = VR_BUTTON_GRIP | VR_BUTTON_UPPER;
                    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                    CHECK(!input.reload[!role], "never the other's (%d %d %d)", layout, main_hand, hand);
                    if (acts && role == VR_ROLE_MAIN)
                        CHECK(pad.analog[VR_PAD_X] == 255 && !input.reload[role] && !input.acting,
                            "the action in the main hand: the game's, which acts or reloads it");
                    else
                        CHECK(pad.analog[VR_PAD_X] == 0 && input.reload[role] && input.acting == acts,
                            "its own reloads (%d %d %d: %d, %d)", layout, main_hand, hand, input.reload[role], input.acting);
                    for (index = 0; index < 60; index++)
                        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                    CHECK(!input.reload[role], "once a press");
                    frame.hand[hand].buttons = VR_BUTTON_GRIP;
                    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                    CHECK(!input.acting, "let go");
                }
                CHECK(!input.weapon_switches && !pad.analog[VR_PAD_Y], "and no switch (%lu)", input.weapon_switches);
                /* the grenades' switch, under the hand the weapons' is under: the other hand's weapon, and no grenade */
                hand = layout ? VR_HAND_RIGHT : VR_HAND_LEFT;
                frame.hand[hand].buttons = VR_BUTTON_GRIP | VR_BUTTON_LOWER;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                CHECK(input.reload[hand == main_hand ? VR_ROLE_OFF : VR_ROLE_MAIN] &&
                    !input.reload[hand == main_hand ? VR_ROLE_MAIN : VR_ROLE_OFF] && !input.acting,
                    "the other hand's reloads (%d %d)", layout, main_hand);
                CHECK(pad.analog[VR_PAD_BLACK] == 0 && pad.analog[VR_PAD_X] == 0, "no grenade is changed");
                for (index = 0; index < 60; index++)
                    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                CHECK(!input.reload[VR_ROLE_MAIN] && !input.reload[VR_ROLE_OFF], "once a press of it");
            }
        }
        /* one weapon: the switch and the action, as ever */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.physical = settings.drop = settings.dual = settings.places = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_weapon_taken(&input);
        left->buttons = VR_BUTTON_UPPER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.weapon_switches == 1 && !input.reload[VR_ROLE_OFF] && !input.reload[VR_ROLE_MAIN], "the switch");
        left->buttons = VR_BUTTON_LOWER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_BLACK] == 255 && !input.reload[VR_ROLE_OFF] && !input.reload[VR_ROLE_MAIN], "the grenades");
        left->buttons = 0;
        right->buttons = VR_BUTTON_UPPER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_X] == 255 && !input.reload[VR_ROLE_OFF] && !input.acting, "the action");
        return 0;
    }
    CASE("hips") {
        unsigned long grabs;

        /* the weapons at the hips, the magazines over the shoulders (vr.holsters) */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.physical = settings.hip_holsters = 1;
        settings.reload_gesture = settings.can_reload[VR_ROLE_MAIN] = 1;
        settings.shoulder_full[VR_HAND_LEFT] = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_weapon_taken(&input);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.holding && input.gripped, "the right hand holds the weapon");
        /* the free hand over its shoulder: a magazine, no weapon; brought to the weapon, the reload */
        at_shoulder(&frame, VR_HAND_LEFT, VR_HAND_LEFT);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        grabs = input.shoulder_grabs;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.magazine && input.shoulder_grabs == grabs && !input.left_handed, "a magazine over the shoulder (%d, %lu)",
            input.magazine, input.shoulder_grabs - grabs);
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.1f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.35f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = -0.4f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.reloads == 1 && input.reload[VR_ROLE_MAIN], "brought: the reload (%lu)", input.reloads);
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        /* the weapon let go at the right hip: kept there */
        at_hip(&frame, VR_HAND_LEFT, VR_HAND_LEFT);
        at_hip(&frame, VR_HAND_RIGHT, VR_HAND_RIGHT);
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        grabs = input.shoulder_grabs;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.holding && input.shoulder_grabs == grabs + 1 && input.shoulder_kind == VR_SHOULDER_PUT &&
            input.shoulder_side == VR_HAND_RIGHT, "let go at the right hip: kept there (%d, %d)", input.shoulder_kind,
            input.shoulder_side);
        settings.shoulder_full[VR_HAND_RIGHT] = 1;
        settings.can_reload[VR_ROLE_MAIN] = 0;
        /* before the belly, or over the shoulder: none drawn */
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.04f;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.holding, "the body's middle is no hip");
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        at_hip(&frame, VR_HAND_RIGHT, VR_HAND_RIGHT);
        frame.hand[VR_HAND_RIGHT].grip.position[2] = -0.40f;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.holding, "ahead of the body is no hip");
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        at_shoulder(&frame, VR_HAND_RIGHT, VR_HAND_RIGHT);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.holding, "the shoulder keeps no weapon");
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        /* crouched by a weapon on the ground: that one, not the hip's */
        at_hip(&frame, VR_HAND_RIGHT, VR_HAND_RIGHT);
        settings.grab_reach[VR_HAND_RIGHT] = 1;
        grabs = input.shoulder_grabs;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.shoulder_grabs == grabs && input.grabbing[VR_HAND_RIGHT], "the weapon in reach comes first");
        memset(input.grabbing, 0, sizeof(input.grabbing));
        settings.grab_reach[VR_HAND_RIGHT] = 0;
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        /* the left hand draws the left hip's */
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.holding && input.gripped && input.left_handed && input.shoulder_kind == VR_SHOULDER_DRAW &&
            input.shoulder_side == VR_HAND_LEFT, "drawn from the left hip (%d, %d, %d)", input.holding,
            input.shoulder_kind, input.shoulder_side);
        return 0;
    }
    CASE("talk") {
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.talk_gesture = 1;
        frame_of(&frame);
        /* the off trigger pressed away from the helmet: the grenade, no microphone */
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] != 0 && !input.talking, "away from the helmet, the grenade");
        /* brought to the helmet still held: a wind-up, still the grenade */
        memcpy(frame.hand[VR_HAND_LEFT].grip.position, frame.head.position, sizeof(frame.head.position));
        frame.hand[VR_HAND_LEFT].grip.position[1] -= 0.1f;
        frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.15f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] != 0 && !input.talking, "a wind-up stays the grenade");
        /* let go and pressed there: the microphone, no grenade, for as long as it is held, wherever the hand */
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.talking && pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "at the helmet, the microphone");
        frame.hand[VR_HAND_LEFT].grip.position[1] -= 0.5f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.talking && pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "held on, wherever the hand goes");
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.talking && pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "let go, silent");
        /* without the setting (open mic, or no voice) the helmet is nothing */
        settings.talk_gesture = 0;
        memcpy(frame.hand[VR_HAND_LEFT].grip.position, frame.head.position, sizeof(frame.head.position));
        frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.15f;
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.talking && pad.analog[VR_PAD_LEFT_TRIGGER] != 0, "without the setting, the grenade");
        /* a button bound to it: held, the microphone, and it presses no pad button */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        vr_input_bindings_parse("off.upper=talk", settings.bindings);
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_UPPER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.talking, "the bound button talks");
        for (index = 0; index < VR_PAD_ANALOG_COUNT; index++)
            CHECK(pad.analog[index] == 0, "no pad button (%d)", index);
        CHECK(pad.buttons == 0, "no digital button");
        /* the menus close it */
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        CHECK(!input.talking, "not in the menus");
        return 0;
    }
    CASE("throw-by-arm") {
        int rules;

        /* a VR server's rules: the arm's throw presses nothing, on another server the game's button */
        for (rules = 0; rules < 2; rules++)
        {
            int pressed = 0;

            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.throw_gesture = 1;
            settings.drop = rules;
            frame_of(&frame);
            frame.hand[VR_HAND_LEFT].trigger = 1.0f;
            frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
            for (index = 0; index < 8; index++)
            {
                frame.hand[VR_HAND_LEFT].grip.position[1] += 0.02f;
                frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.03f;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            }
            CHECK(input.grenade_held[VR_HAND_LEFT] && input.throws == 0, "held (%d)", rules);
            frame.hand[VR_HAND_LEFT].trigger = 0.0f;
            frame.hand[VR_HAND_LEFT].buttons = 0;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.throws == 1 && !input.grenade_held[VR_HAND_LEFT], "thrown the frame it is let go (%d)", rules);
            for (index = 0; index < 20; index++)
            {
                pressed += pad.analog[VR_PAD_LEFT_TRIGGER] != 0;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            }
            CHECK((pressed == 0) == rules, "the game's button (%d: %d)", rules, pressed);
        }
        return 0;
    }
    CASE("throw") {
        int thrown = 0;

        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.throw_gesture = 1;
        frame_of(&frame);
        /* the off trigger held takes a grenade, and throws nothing */
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        for (index = 0; index < 10; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "a grenade held is not thrown (%d)",
                pad.analog[VR_PAD_LEFT_TRIGGER]);
        }
        /* let go still, it is kept */
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        for (index = 0; index < 20; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "let go still, it is kept");
        }
        /* a swing ahead and up at 3.2 m/s, the hand still for two frames, then let go: thrown, as the hand slows
        to let go */
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        for (index = 0; index < 7; index++)
        {
            if (index < 5)
            {
                frame.hand[VR_HAND_LEFT].grip.position[1] += 0.02f;
                frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.03f;
            }
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "not thrown while held");
        }
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        for (index = 0; index < 30; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            thrown += pad.analog[VR_PAD_LEFT_TRIGGER] == 255;
            if (index == 0)
                CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 255, "let go after a swing, thrown at once");
        }
        CHECK(thrown >= 8 && thrown <= 10, "one throw, held a tenth of a second (%d frames)", thrown);
        CHECK(input.throws == 1 && input.throw_hand == VR_HAND_LEFT, "one throw, the left hand's (%lu, %d)",
            input.throws, input.throw_hand);
        /* the throw's velocity the swing's at its fastest (smoothed), not the slowing hand's as it let go; its
        place the hand's as it let go */
        {
            float speed = sqrtf(input.throw_velocity[VR_HAND_LEFT][0] * input.throw_velocity[VR_HAND_LEFT][0] +
                input.throw_velocity[VR_HAND_LEFT][1] * input.throw_velocity[VR_HAND_LEFT][1] + input.throw_velocity[VR_HAND_LEFT][2] * input.throw_velocity[VR_HAND_LEFT][2]);

            CHECK(speed > 2.0f && speed < 3.3f && input.throw_velocity[VR_HAND_LEFT][1] > 0.0f && input.throw_velocity[VR_HAND_LEFT][2] < 0.0f &&
                close_to(input.throw_velocity[VR_HAND_LEFT][1] / input.throw_velocity[VR_HAND_LEFT][2], -2.0f / 3.0f, 0.01f),
                "the swing's way at its fastest (%f: %f %f %f)", (double)speed, (double)input.throw_velocity[VR_HAND_LEFT][0],
                (double)input.throw_velocity[VR_HAND_LEFT][1], (double)input.throw_velocity[VR_HAND_LEFT][2]);
            CHECK(close_to(input.throw_place[VR_HAND_LEFT][1], frame.hand[VR_HAND_LEFT].grip.position[1], 1e-6f) &&
                close_to(input.throw_place[VR_HAND_LEFT][2], frame.hand[VR_HAND_LEFT].grip.position[2], 1e-6f),
                "let go where the hand was");
        }
        /* a slow swing, 0.9 m/s: kept */
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        for (index = 0; index < 10; index++)
        {
            frame.hand[VR_HAND_LEFT].grip.position[2] += 0.01f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "let go after a slow swing, it is kept");
        /* lost by the tracking in the swing, as it is let go: thrown */
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        for (index = 0; index < 4; index++)
        {
            frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.04f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        frame.hand[VR_HAND_LEFT].tracked = 0;
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 255, "let go untracked after a swing, thrown");
        for (index = 0; index < 20; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].tracked = 1;

        /* the menus: the trigger held through them, both hands moved there, then let go in the game: neither a
        throw nor a punch (the hands' speeds start again) */
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.5f;
        frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.5f;
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_B] == 0, "no punch from where the hand was before the menus");
        CHECK(!input.grenade_held[VR_HAND_LEFT], "the grenade put back in the menus");
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 0 && pad.analog[VR_PAD_B] == 0,
            "nor a throw (%d, %d)", pad.analog[VR_PAD_LEFT_TRIGGER], pad.analog[VR_PAD_B]);
        /* (no grenade held: the main hand moved in the menus is no punch back in the game) */
        for (index = 0; index < 60; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.5f;
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_B] == 0, "no punch from where the main hand was before the menus");
        CHECK(fabsf(input.hand_velocity[VR_HAND_RIGHT][2]) < 0.01f, "nor any speed of it (%f)",
            input.hand_velocity[VR_HAND_RIGHT][2]);

        /* the main hand's punch while a grenade is held, or just let go, is none (a throw's swing is no melee); a
        punch once VR_PUNCH_CALM has passed is */
        for (index = 0; index < 90; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        for (index = 0; index < 3; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        for (index = 0; index < 4; index++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.05f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_B] == 0, "no punch while a grenade is held");
        }
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        frame_of(&frame);
        for (index = 0; index < 9; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        for (index = 0; index < 4; index++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.05f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_B] == 0, "nor just after it is let go");
        }
        frame_of(&frame);
        for (index = 0; index < 45; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        for (index = 0; index < 4; index++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.05f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(pad.analog[VR_PAD_B] == 255, "a punch once the throw has passed");

        /* the arm lowered fast (2.5 m/s, down), then let go: kept; hurled at the ground (6 m/s): thrown */
        for (index = 0; index < 90; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        for (thrown = 0; thrown < 2; thrown++)
        {
            unsigned long throws = input.throws;

            frame_of(&frame);
            for (index = 0; index < 60; index++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            frame.hand[VR_HAND_LEFT].trigger = 1.0f;
            frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            for (index = 0; index < 12; index++)
            {
                frame.hand[VR_HAND_LEFT].grip.position[1] -= (thrown ? 6.0f : 2.5f) * SECONDS;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            }
            frame.hand[VR_HAND_LEFT].trigger = 0.0f;
            frame.hand[VR_HAND_LEFT].buttons = 0;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.throws == throws + thrown, thrown ? "hurled at the ground, thrown" : "lowered, kept");
        }
        /* clicked as the arm already moves fast (3 m/s, a run's or a gesture's): kept, no swing with the grenade */
        {
            unsigned long throws = input.throws, taken = input.grenades_taken;

            frame_of(&frame);
            for (index = 0; index < 60; index++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            for (index = 0; index < 15; index++)
            {
                frame.hand[VR_HAND_LEFT].grip.position[2] -= 3.0f * SECONDS;
                frame.hand[VR_HAND_LEFT].buttons = index >= 12 && index < 14 ? VR_BUTTON_TRIGGER : 0;
                frame.hand[VR_HAND_LEFT].trigger = frame.hand[VR_HAND_LEFT].buttons ? 1.0f : 0.0f;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            }
            CHECK(input.grenades_taken == taken + 1 && input.throws == throws, "clicked in a moving hand: kept");
        }
        /* none left: the swing throws none, and takes none */
        {
            unsigned long throws = input.throws, taken = input.grenades_taken;

            settings.grenades = 0;
            frame_of(&frame);
            for (index = 0; index < 60; index++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            frame.hand[VR_HAND_LEFT].trigger = 1.0f;
            frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
            for (index = 0; index < 8; index++)
            {
                frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.04f;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            }
            frame.hand[VR_HAND_LEFT].trigger = 0.0f;
            frame.hand[VR_HAND_LEFT].buttons = 0;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.throws == throws && input.grenades_taken == taken && !input.grenade_held[VR_HAND_LEFT],
                "none left, none thrown");
            settings.grenades = 1;
        }
        frame_of(&frame);
        for (index = 0; index < 60; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);

        /* without the setting, the trigger throws as a pad's, as far as pulled */
        settings.throw_gesture = 0;
        frame.hand[VR_HAND_LEFT].trigger = 0.5f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 128, "without it the trigger throws (%d)",
            pad.analog[VR_PAD_LEFT_TRIGGER]);
        return 0;
    }
    CASE("throw-aimed") {
        /* the hands as they hold: the right holds the weapon, the left it too */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.throw_gesture = 1;
        settings.physical = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_weapon_taken(&input);
        frame.hand[VR_HAND_LEFT].grip.position[0] = frame.hand[VR_HAND_RIGHT].grip.position[0];
        frame.hand[VR_HAND_LEFT].grip.position[1] = frame.hand[VR_HAND_RIGHT].grip.position[1];
        frame.hand[VR_HAND_LEFT].grip.position[2] = frame.hand[VR_HAND_RIGHT].grip.position[2] - 0.3f;
        frame.hand[VR_HAND_LEFT].aim.position[0] = frame.hand[VR_HAND_LEFT].grip.position[0];
        frame.hand[VR_HAND_LEFT].aim.position[1] = frame.hand[VR_HAND_LEFT].grip.position[1];
        frame.hand[VR_HAND_LEFT].aim.position[2] = frame.hand[VR_HAND_LEFT].grip.position[2];
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        /* (its trigger already held as it takes hold: a grenade put back, not thrown) */
        CHECK(!vr_input_bindings_parse("off.lower=throw_grenade", settings.bindings), "bound");
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_LOWER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.grenade_held[VR_HAND_LEFT] && input.grenades_taken == 1, "a grenade in the free hand");
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP | VR_BUTTON_LOWER;
        for (index = 0; index < 3; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.supporting && !input.grenade_held[VR_HAND_LEFT] && pad.analog[VR_PAD_LEFT_TRIGGER] == 0,
                "the hand takes the weapon: its grenade put back (%d, %d)", input.supporting,
                pad.analog[VR_PAD_LEFT_TRIGGER]);
        }
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 0 && input.aimed_throws == 0, "nor thrown as it is let go");
        /* pressed with both on the weapon: at once, once, with no arm's throw */
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP | VR_BUTTON_LOWER;
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 255 && input.aimed_throws == 1 && input.throws == 0 &&
            !input.grenade_held[VR_HAND_LEFT], "both on the weapon: thrown where it points (%d, %lu, %lu)",
            pad.analog[VR_PAD_LEFT_TRIGGER], input.aimed_throws, input.throws);
        for (index = 0; index < 30; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 0 && input.aimed_throws == 1, "held on, not again");
        /* the hand leaves the weapon with its trigger still held, in a swing, and lets go: no second one */
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_LOWER;
        for (index = 0; index < 10; index++)
        {
            frame.hand[VR_HAND_LEFT].grip.position[0] -= 0.05f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        frame.hand[VR_HAND_LEFT].buttons = 0;
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.throws == 0 && pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "none thrown as it leaves the weapon");
        /* the trigger of the hand that steadies the weapon throws none (16 in one evening, not one of them meant) */
        frame.hand[VR_HAND_LEFT].grip.position[0] = frame.hand[VR_HAND_RIGHT].grip.position[0];
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_bindings_parse("", settings.bindings);
        for (index = 0; index < 60; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.supporting, "back on the weapon");
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        for (index = 0; index < 20; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.aimed_throws == 1 && !input.grenade_held[VR_HAND_LEFT] && pad.analog[VR_PAD_LEFT_TRIGGER] == 0,
                "its trigger: none (%lu)", input.aimed_throws);
        }
        return 0;
    }
    CASE("board") {
        int held = 0, physical;

        for (physical = 0; physical < 2; physical++)
        {
            /* the empty hand's grip on a vehicle holds the action until the player sits, by a VR server's rules too */
            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.physical = settings.places = physical;
            frame_of(&frame);
            frame.hand[VR_HAND_LEFT].grip.position[0] = -0.6f;
            settings.board_reach[VR_HAND_LEFT] = settings.board_reach[VR_HAND_RIGHT] = 1;
            settings.shoulder_full[VR_HAND_LEFT] = 1;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_X] == 0, "a hand there alone gets in nothing");
            frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_X] == 255 && input.boarding[VR_HAND_LEFT], "the grip gets in at once (%d)", physical);
            CHECK(!input.magazine && !input.shoulder_grabs, "and takes nothing else");
            settings.board_reach[VR_HAND_LEFT] = 0;
            settings.on_foot = 0;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_X] == 0, "seated, it does not get out again");
            CHECK(input.boarding[VR_HAND_LEFT], "held on for the wheel");
            frame.hand[VR_HAND_LEFT].buttons = 0;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(!input.boarding[VR_HAND_LEFT], "to the grip's end");
            /* a seat that never comes: 0.6 s */
            settings.on_foot = settings.board_reach[VR_HAND_LEFT] = 1;
            frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
            for (held = index = 0; index < 90; index++)
            {
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                held += pad.analog[VR_PAD_X] == 255;
            }
            CHECK(held >= 53 && held <= 55, "the action held 0.6 s (%d frames)", held);
            /* at the helmet the lamp, and by the other hand's weapon its support */
            frame.hand[VR_HAND_LEFT].buttons = 0;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            memcpy(frame.hand[VR_HAND_LEFT].grip.position, frame.head.position, sizeof(frame.head.position));
            frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(!input.boarding[VR_HAND_LEFT], "at the helmet it is the lamp's");
            /* a vehicle that a foe drives: the grip is vr_board.c's, no action and nothing else's; at the helmet the lamp's */
            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.physical = settings.places = physical;
            frame_of(&frame);
            frame.hand[VR_HAND_LEFT].grip.position[0] = -0.6f;
            settings.board_hold[VR_HAND_LEFT] = settings.shoulder_full[VR_HAND_LEFT] = 1;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_X] == 0 && !input.boarding[VR_HAND_LEFT] && !input.magazine && !input.shoulder_grabs,
                  "a foe's vehicle is held, not got in (%d)", physical);
        }
        /* an empty hand that reaches for a seat, or a weapon to take, strikes a foe alone; one with a weapon all */
        {
            int reach, touching, armed, struck;

            for (reach = 0; reach < 3; reach++)
            {
                for (touching = VR_TOUCH_ANY; touching <= VR_TOUCH_FOE; touching++)
                {
                    for (armed = 0; armed < 2; armed++)
                    {
                        memset(&input, 0, sizeof(input));
                        settings = settings_of(0, 0.5f, 1);
                        settings.physical = settings.places = 1;
                        settings.touching[VR_HAND_RIGHT] = VR_TOUCH_NONE;
                        settings.touching[VR_HAND_LEFT] = touching;
                        settings.board_reach[VR_HAND_LEFT] = reach == 1;
                        settings.grab_reach[VR_HAND_LEFT] = reach == 2;
                        frame_of(&frame);
                        /* (armed: held by its grip all along) */
                        settings.dual = 1;
                        settings.shoulder_full[VR_HAND_LEFT] = 0;
                        input.off_holding = input.off_gripped = armed;
                        input.off_side = VR_HAND_LEFT;
                        frame.hand[VR_HAND_LEFT].buttons = armed ? VR_BUTTON_GRIP : 0;
                        input.held[VR_HAND_LEFT] = frame.hand[VR_HAND_LEFT].buttons;
                        for (struck = index = 0; index < 20; index++)
                        {
                            frame.hand[VR_HAND_LEFT].grip.position[2] -= 5.0f * SECONDS;
                            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                            struck |= input.strikes != 0;
                        }
                        CHECK(input.off_holding == armed, "the weapon kept in the hand (%d)", armed);
                        CHECK(struck == (!reach || armed || touching == VR_TOUCH_FOE),
                            "reach %d, touching %d, armed %d (%d)", reach, touching, armed, struck);
                    }
                }
            }
        }
        /* the weapon's hand, its grip closed about it all along, gets in nothing */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.physical = settings.places = 1;
        frame_of(&frame);
        settings.on_foot = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        settings.on_foot = 1;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        for (index = 0; index < 10; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        settings.board_reach[VR_HAND_RIGHT] = 1;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.holding && pad.analog[VR_PAD_X] == 0 && !input.boarding[VR_HAND_RIGHT], "the hand with the weapon");
        return 0;
    }
    CASE("grab") {
        int held = 0;

        /* the off grip with a weapon in its reach holds the action, there, VR_GRAB_SECONDS at most */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.9f;
        settings.grab_reach[VR_HAND_LEFT] = 1;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        for (index = 0; index < 90; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            held += pad.analog[VR_PAD_X] == 255;
            if (index == 0)
                CHECK(pad.analog[VR_PAD_X] == 255 && pad.analog[VR_PAD_WHITE] == 0, "the grip takes it at once");
        }
        CHECK(held >= 53 && held <= 55, "the action held 0.6 s (%d frames)", held);
        /* the weapon comes: to the hand that took it, which now aims */
        vr_input_weapon_taken(&input);
        CHECK(input.left_handed == 1 && input.swaps == 1, "the weapon goes to the left hand (%d, %lu)", input.left_handed,
            input.swaps);
        /* out of its reach, the action is let go */
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_X] == 255, "the left (now the main) grip takes one too, without a strike");
        CHECK(pad.analog[VR_PAD_B] == 0, "no strike while it takes (%d)", pad.analog[VR_PAD_B]);
        settings.grab_reach[VR_HAND_LEFT] = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_X] == 0 && pad.analog[VR_PAD_B] == 0, "taken (out of reach): let go, still no strike");
        /* a weapon that comes long after a grab (a switch, a new life) stays in the aiming hand */
        frame.hand[VR_HAND_LEFT].buttons = 0;
        for (index = 0; index < 120; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        input.grab_hand = VR_HAND_RIGHT;
        vr_input_weapon_taken(&input);
        CHECK(input.left_handed == 1 && input.swaps == 1, "no grab of late: the hands stay");
        /* the grip with nothing in reach: the main's strikes, the off's does nothing */
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_X] == 0, "out of reach the right grip takes nothing (%d)", pad.analog[VR_PAD_X]);
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_X] == 0 && pad.analog[VR_PAD_B] == 255, "the main grip strikes out of reach");
        return 0;
    }
    CASE("layout") {
        /* the weapon in the left hand (handed over or taken), the right-handed's layout: the triggers and the grips
        go with the weapon, the sticks and the face buttons stay on their controllers */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 0);
        input.left_handed = input.left_handed_valid = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_RIGHT].trigger = 0.5f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_LOWER | VR_BUTTON_GRIP;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_UPPER;
        frame.hand[VR_HAND_LEFT].stick[1] = -1.0f;
        frame.hand[VR_HAND_RIGHT].stick[0] = 0.9f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255 && pad.analog[VR_PAD_LEFT_TRIGGER] == 128,
            "the left trigger fires, the right throws (%d, %d)", pad.analog[VR_PAD_RIGHT_TRIGGER],
            pad.analog[VR_PAD_LEFT_TRIGGER]);
        CHECK(pad.analog[VR_PAD_B] == 255 && pad.analog[VR_PAD_WHITE] == 0, "the left grip strikes");
        CHECK(pad.analog[VR_PAD_BLACK] == 255 && pad.analog[VR_PAD_A] == 0,
            "the left lower button still switches grenades, it does not jump");
        CHECK(pad.analog[VR_PAD_X] == 255 && pad.analog[VR_PAD_Y] == 0, "the right upper button still acts");
        CHECK(pad.thumb[1] == -32767, "the left stick still moves (%d)", pad.thumb[1]);
        CHECK(close_to(input.turn, -0.5f, 1e-6f), "the right stick still turns (%f)", (double)input.turn);
        frame.hand[VR_HAND_LEFT].buttons = 0;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_WHITE] == 255 && pad.analog[VR_PAD_B] == 0, "the right grip is the flashlight");
        return 0;
    }
    CASE("bare") {
        /* the hands bare: the trigger fires nothing, the stick's click zooms nothing, the grip still strikes */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.bare_hands = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].trigger = 1.0f;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_TRIGGER | VR_BUTTON_STICK | VR_BUTTON_GRIP;
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 0 && !(pad.buttons & VR_PAD_RIGHT_THUMB),
            "bare hands neither fire nor zoom (%d)", pad.analog[VR_PAD_RIGHT_TRIGGER]);
        CHECK(pad.analog[VR_PAD_B] == 255 && pad.analog[VR_PAD_LEFT_TRIGGER] == 255, "but strike and throw");
        settings.bare_hands = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255 && (pad.buttons & VR_PAD_RIGHT_THUMB), "a weapon in hand fires");
        return 0;
    }
    CASE("hold") {
        /* both hands on the weapon: where the other hand's grip takes hold, and that it keeps it however the
           hands turn, part or are lost, until it lets go (twice: with the hands as they hold, and as the game's) */
        static struct vr_input const none;
        int frames;
        float const *main_at = frame.hand[VR_HAND_RIGHT].grip.position;
        float *off_at = frame.hand[VR_HAND_LEFT].grip.position;
        int physical;

        for (physical = 0; physical < 2; physical++)
        {
            settings = settings_of(0, 0, 1);
            settings.physical = physical;
#define HOLDS(buttons_, x, y, z) (frame.hand[VR_HAND_LEFT].buttons = (buttons_), off_at[0] = main_at[0] + (x), \
    off_at[1] = main_at[1] + (y), off_at[2] = main_at[2] + (z), \
    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad), input.hold)
#define AFRESH() (input = none, frame_of(&frame), frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP, \
    (void)HOLDS(0, 0, 0, -0.35f), vr_input_weapon_taken(&input), HOLDS(0, 0, 0, -0.35f))
            /* a rifle: by its fore-end ahead of the main hand, at its handle, nowhere else */
            CHECK(AFRESH() == VR_HELD_ONE, "a hand that does not close holds nothing");
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f) == VR_HELD_BOTH, "closed on the fore-end: both");
            /* the player's report: a rifle turned all the way to the right, the left hand far across, by the
               face, wide apart, behind: it must not come off */
            yawed(-1.5f, frame.hand[VR_HAND_RIGHT].aim.orientation);
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f) == VR_HELD_BOTH, "the wrist turned 86 degrees off it");
            CHECK(HOLDS(VR_BUTTON_GRIP, -0.35f, 0, 0) == VR_HELD_BOTH, "the hands turned the other way");
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, -0.95f) == VR_HELD_BOTH, "95 cm apart");
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, 0.35f) == VR_HELD_BOTH, "behind the main hand");
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, -0.05f) == VR_HELD_BOTH, "hand to hand");
            CHECK(HOLDS(VR_BUTTON_GRIP, -main_at[0], -main_at[1], -main_at[2] - 0.1f) == VR_HELD_BOTH, "before the face");
            frame.hand[VR_HAND_LEFT].tracked = 0;
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, 0) == VR_HELD_BOTH, "out of the headset's sight");
            frame.hand[VR_HAND_LEFT].tracked = 1;
            CHECK(HOLDS(0, 0, 0, 0.35f) == VR_HELD_ONE, "the grip let go: one hand");
            /* let go for less than a quarter of a second, the hand never left; longer, it did */
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, 0.35f) == VR_HELD_BOTH, "slackened a frame: held on");
            for (frames = 0; frames < 27; frames++)
                CHECK(HOLDS(0, 0, 0, 0.35f) == VR_HELD_ONE, "let go");
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, 0.35f) == VR_HELD_ONE, "closed behind the main hand: nothing");
            AFRESH();
            HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f);
            HOLDS(0, 0, 0, -0.35f);
            CHECK(HOLDS(VR_BUTTON_GRIP, -0.35f, 0, 0) == VR_HELD_ONE, "closed again elsewhere: nothing");
            AFRESH();
            CHECK(HOLDS(VR_BUTTON_GRIP, -0.25f, 0, 0) == VR_HELD_ONE, "a rifle: beside it holds nothing");
            AFRESH();
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, -0.7f) == VR_HELD_ONE, "a rifle: 70 cm ahead holds nothing");
            AFRESH();
            frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.0f;
            frame.hand[VR_HAND_RIGHT].grip.position[1] = -0.05f;
            frame.hand[VR_HAND_RIGHT].grip.position[2] = 0.25f;
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f) == VR_HELD_ONE, "at the head it is the flashlight");
            /* taken at its handle, then its fore-end; not back */
            AFRESH();
            CHECK(HOLDS(VR_BUTTON_GRIP, -0.1f, 0, 0) == VR_HELD_SUPPORT &&
                HOLDS(VR_BUTTON_GRIP, -0.1f, 0, 0) == VR_HELD_SUPPORT, "a rifle: at its handle");
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f) == VR_HELD_BOTH, "slid to its fore-end");
            CHECK(HOLDS(VR_BUTTON_GRIP, -0.1f, 0, 0) == VR_HELD_BOTH, "not back to its handle");
            /* a fist that goes by takes nothing, one that comes to rest there does */
            AFRESH();
            HOLDS(0, -1.0f, 0, -0.35f);
            for (frames = 0; frames < 16; frames++)
                CHECK(HOLDS(VR_BUTTON_GRIP, -0.9f + 0.1f * (float)frames, 0, -0.35f) == VR_HELD_ONE, "a punch holds the weapon");
            for (frames = 0; frames < 30; frames++)
                HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f);
            CHECK(input.hold == VR_HELD_BOTH, "a fist brought to the fore-end holds it");

            /* a weapon held under or beside its handle (a plasma pistol's own place) */
            settings.off_place[1] = -0.11f;
            settings.off_place[2] = -0.16f;
            settings.weapon = 2;
            AFRESH();
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, -0.11f, -0.16f) == VR_HELD_SUPPORT, "under a plasma pistol");
            CHECK(HOLDS(VR_BUTTON_GRIP, -0.6f, 0, -0.5f) == VR_HELD_SUPPORT, "far from it, it is held still");
            AFRESH();
            CHECK(HOLDS(VR_BUTTON_GRIP, -0.25f, 0, 0) == VR_HELD_SUPPORT, "the controllers' rings touching");
            AFRESH();
            CHECK(HOLDS(VR_BUTTON_GRIP, 0.25f, 0, 0) == VR_HELD_SUPPORT, "the hands crossed");
            AFRESH();
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, -0.2f, -0.28f) == VR_HELD_SUPPORT, "15 cm past its own place");
            AFRESH();
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0.1f, -0.33f) == VR_HELD_ONE, "a pistol is not held ahead of it");

            /* another weapon comes to the hand: held on where the hand is on that one too */
            AFRESH();
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, -0.05f, -0.2f) == VR_HELD_SUPPORT, "held");
            settings.off_place[1] = 0.0f;
            settings.off_place[2] = -0.35f;
            settings.weapon = 3;
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, -0.05f, -0.2f) == VR_HELD_BOTH, "a rifle in its stead: its fore-end");
            HOLDS(VR_BUTTON_GRIP, -0.5f, 0, 0.2f);
            settings.weapon = 4;
            CHECK(HOLDS(VR_BUTTON_GRIP, -0.5f, 0, 0.2f) == VR_HELD_ONE, "the hand nowhere near the next one");
            /* no weapon that both may hold */
            AFRESH();
            HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f);
            settings.weapon = 0;
            CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f) == VR_HELD_ONE, "no weapon held");
        }
        /* the hands as they hold: a press holds, another lets go (vr.grip_toggle) */
        settings = settings_of(0, 0, 1);
        settings.physical = settings.grip_toggle = 1;
        AFRESH();
        CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f) == VR_HELD_BOTH && HOLDS(0, 0, 0, -0.35f) == VR_HELD_BOTH &&
            HOLDS(0, -0.6f, 0, 0) == VR_HELD_BOTH, "a press holds on");
        CHECK(HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f) == VR_HELD_ONE && HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f) == VR_HELD_ONE,
            "another lets go");
        /* the main hand lets go: the other, wherever it has turned, has the weapon alone */
        settings.grip_toggle = 0;
        AFRESH();
        input.gripped = 1;
        HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f);
        HOLDS(VR_BUTTON_GRIP, -0.5f, 0, 0.3f);
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        CHECK(HOLDS(VR_BUTTON_GRIP, -0.5f, 0, 0.3f) == VR_HELD_ONE && input.left_handed && input.holding,
            "handed over from anywhere");
        /* the grip that holds the weapon takes no weapon from the ground, one elsewhere does */
        settings.places = 1;
        settings.grab_reach[VR_HAND_LEFT] = 1;
        AFRESH();
        HOLDS(VR_BUTTON_GRIP, 0, 0, -0.35f);
        CHECK(!input.grab_requests && input.supporting, "a weapon taken with the hand on another");
        AFRESH();
        HOLDS(VR_BUTTON_GRIP, -0.6f, 0, 0);
        CHECK(input.grab_requests == 1 && !input.supporting, "a weapon on the ground not taken");
#undef HOLDS
#undef AFRESH
        return 0;
    }
    CASE("held-aim") {
        /* where the weapon points in both hands */
        static float const ahead[3] = { 0.0f, 0.0f, -1.0f }, across[3] = { 1.0f, 0.0f, 0.0f };
        float orientation[4], forward[3];
        int frames;
        float const rifle[3] = { -0.016f, 0.014f, -0.357f }, pistol[3] = { 0.0f, -0.11f, -0.16f };
        float place[3], before[3], pointing[4], angle, most;
        struct vr_held_aim held;
        struct vr_hand *main_hand = &frame.hand[VR_HAND_RIGHT], *off_hand = &frame.hand[VR_HAND_LEFT];
        int axis;

#define AIMS(how, where) (frame.index++, vr_held_aim(&held, &frame, 0, (how), (where), 0.0f, orientation), \
    vr_rotate(orientation, ahead, forward))
        memset(&held, 0, sizeof(held));
        frame_of(&frame);
        frame.display_period = SECONDS;
        /* the other hand just where the weapon has it: the weapon points as the main hand does */
        yawed(0.4f, main_hand->aim.orientation);
        vr_rotate(main_hand->aim.orientation, rifle, place);
        for (axis = 0; axis < 3; axis++)
            off_hand->grip.position[axis] = main_hand->grip.position[axis] + place[axis];
        AIMS(VR_HELD_BOTH, rifle);
        CHECK(vr_quaternion_angle(orientation, main_hand->aim.orientation) < 2e-3f, "turned with the hand in its place");
        /* the hands turned all the way round, the main wrist 80 degrees at most behind: the fore-end stays in the
           other hand, the weapon turns evenly, no jump */
        vr_rotate(orientation, ahead, before);
        for (frames = 0, most = 0.0f; frames <= 180; frames++)
        {
            float yaw = 0.4f - (float)frames * 0.0174533f * 1.5f, wrist = 0.4f + (yaw - 0.4f) * 0.7f, lies[3], miss = 0.0f;

            if (yaw - wrist < -1.4f)
                wrist = yaw + 1.4f;
            yawed(wrist, main_hand->aim.orientation);
            yawed(yaw, pointing);
            vr_rotate(pointing, rifle, place);
            for (axis = 0; axis < 3; axis++)
                off_hand->grip.position[axis] = main_hand->grip.position[axis] + place[axis];
            AIMS(VR_HELD_BOTH, rifle);
            vr_rotate(orientation, rifle, lies);
            for (axis = 0; axis < 3; axis++)
                miss += (lies[axis] - place[axis]) * (lies[axis] - place[axis]);
            CHECK(sqrtf(miss) < 2e-3f, "the fore-end %f m from the hand at %f", (double)sqrtf(miss), (double)yaw);
            angle = forward[0] * before[0] + forward[1] * before[1] + forward[2] * before[2];
            angle = angle < 1.0f ? acosf(angle) : 0.0f;
            most = angle > most ? angle : most;
            memcpy(before, forward, sizeof(before));
            /* (upright still: the hands level) */
            vr_rotate(orientation, across, lies);
            CHECK(fabsf(lies[1]) < 0.12f, "rolled %f at %f", (double)lies[1], (double)yaw);
        }
        CHECK(most < 0.05f, "it jumped %f radians in a frame", (double)most);
        /* the other hand out of sight: as it lay against the main hand; found again, it comes to it */
        yawed(0.0f, main_hand->aim.orientation);
        off_hand->grip.position[0] = main_hand->grip.position[0] - 0.25f;
        off_hand->grip.position[1] = main_hand->grip.position[1];
        off_hand->grip.position[2] = main_hand->grip.position[2] - 0.25f;
        AIMS(VR_HELD_BOTH, rifle);
        memcpy(before, forward, sizeof(before));
        CHECK(before[0] < -0.6f, "to the left (%f)", (double)before[0]);
        off_hand->tracked = 0;
        AIMS(VR_HELD_BOTH, rifle);
        CHECK(close_to(forward[0], before[0], 1e-3f) && close_to(forward[2], before[2], 1e-3f), "jumped as the hand was lost");
        yawed(-0.5f, main_hand->aim.orientation);
        AIMS(VR_HELD_BOTH, rifle);
        CHECK(close_to(atan2f(forward[0], -forward[2]) - atan2f(before[0], -before[2]), 0.5f, 2e-3f), "not as the main hand turns");
        off_hand->tracked = 1;
        memcpy(before, forward, sizeof(before));
        AIMS(VR_HELD_BOTH, rifle);
        CHECK(close_to(forward[0], before[0], 0.05f), "jumped as the hand was found");
        for (frames = 0; frames < 15; frames++)
            AIMS(VR_HELD_BOTH, rifle);
        CHECK(forward[0] < -0.6f, "not to the hand found (%f)", (double)forward[0]);
        /* nor does the line to a hand kept where it was beside the head (vr_keep.c) aim it, whichever of the two */
        for (axis = 0; axis < 2; axis++)
        {
            struct vr_hand *kept = axis ? main_hand : off_hand;

            yawed(0.0f, main_hand->aim.orientation);
            for (frames = 0; frames < 30; frames++)
                AIMS(VR_HELD_BOTH, rifle);
            memcpy(before, forward, sizeof(before));
            kept->kept = kept->guessed = 1;
            off_hand->grip.position[0] += 0.5f;
            AIMS(VR_HELD_BOTH, rifle);
            CHECK(close_to(forward[0], before[0], 1e-3f) && close_to(forward[2], before[2], 1e-3f), "aimed by a hand unseen");
            off_hand->grip.position[0] -= 0.5f;
            kept->kept = kept->guessed = 0;
        }
        for (frames = 0; frames < 30; frames++)
            AIMS(VR_HELD_BOTH, rifle);
        /* let go, it comes to the main hand's in a tenth of a second or so, not at once */
        memcpy(before, forward, sizeof(before));
        AIMS(VR_HELD_ONE, rifle);
        CHECK(close_to(forward[0], before[0], 0.05f), "jumped as it was let go");
        for (frames = 0; frames < 15; frames++)
        {
            AIMS(VR_HELD_ONE, rifle);
            CHECK(forward[0] * before[0] + forward[1] * before[1] + forward[2] * before[2] > 0.98f, "jumped in frame %d", frames);
            memcpy(before, forward, sizeof(before));
        }
        CHECK(vr_quaternion_angle(orientation, main_hand->aim.orientation) < 1e-3f, "not the main hand's");
        /* (however often in one frame) */
        memcpy(before, forward, sizeof(before));
        yawed(1.0f, main_hand->aim.orientation);
        vr_held_aim(&held, &frame, 0, VR_HELD_ONE, rifle, 0.0f, orientation);
        vr_rotate(orientation, ahead, forward);
        CHECK(close_to(forward[0], before[0], 1e-6f), "turned within the frame");

        /* a pistol: as the main hand points as the other takes hold, whichever way that one is turned; then
           between the two hands' turns; and the main hand's alone once the other is turned far */
        yawed(0.2f, main_hand->aim.orientation);
        yawed(1.2f, off_hand->aim.orientation);
        for (frames = 0; frames < 200; frames++)
            AIMS(VR_HELD_SUPPORT, pistol);
        CHECK(vr_quaternion_angle(orientation, main_hand->aim.orientation) < 2e-3f, "not as the main hand points");
        yawed(1.4f, off_hand->aim.orientation);
        for (frames = 0; frames < 200; frames++)
            AIMS(VR_HELD_SUPPORT, pistol);
        CHECK(close_to(vr_quaternion_angle(orientation, main_hand->aim.orientation), 0.1f, 2e-3f), "not between the hands");
        yawed(1.2f + 2.2f, off_hand->aim.orientation);
        for (frames = 0; frames < 200; frames++)
            AIMS(VR_HELD_SUPPORT, pistol);
        CHECK(vr_quaternion_angle(orientation, main_hand->aim.orientation) < 2e-3f, "a hand turned far turns it");
#undef AIMS
        return 0;
    }
    CASE("pass") {
        struct vr_hand *right = &frame.hand[VR_HAND_RIGHT], *left = &frame.hand[VR_HAND_LEFT];
        unsigned long passes, grabs;
        int way;

/* a rifle held by both hands, the left on its fore-end, in LEFT_AT's hands' places */
#define BOTH() do { \
        memset(&input, 0, sizeof(input)); \
        settings = settings_of(0, 0.5f, 1); \
        settings.physical = settings.drop = settings.dual = settings.places = settings.handle_known = 1; \
        frame_of(&frame); \
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad); \
        vr_input_weapon_taken(&input); \
        right->grip.position[0] = left->grip.position[0] = 0.1f; \
        right->grip.position[1] = left->grip.position[1] = -0.3f; \
        right->grip.position[2] = -0.25f; \
        left->grip.position[2] = -0.6f; \
        memcpy(settings.handle, right->grip.position, sizeof(settings.handle)); \
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad); \
        right->buttons = left->buttons = VR_BUTTON_GRIP; \
        for (index = 0; index < 40; index++) \
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad); \
        CHECK(input.supporting && input.gripped && input.hold == VR_HELD_BOTH && !input.left_handed, "held by both"); \
        passes = input.passes; } while (0)
#define STEP() vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad)

        /* a hand closed since before the weapon came to it, the left on the fore-end since: opened, it lets go too */
        BOTH();
        input.gripped = 0;
        STEP();
        right->buttons = 0;
        STEP();
        CHECK(input.fore && input.left_handed && input.passes == passes + 1, "let go by a hand closed from the first");
        /* the right hand opens: the left keeps it by the fore-end; it fires for neither, falls not */
        BOTH();
        grabs = input.shoulder_grabs;
        right->buttons = 0;
        STEP();
        CHECK(input.fore && input.left_handed && input.holding && input.passes == passes + 1 && !input.supporting,
            "kept by the fore-end (%d, %d, %d)", input.fore, input.left_handed, input.holding);
        left->trigger = 1.0f;
        left->buttons = VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
        STEP();
        CHECK(!pad.analog[VR_PAD_RIGHT_TRIGGER] && !pad.analog[VR_PAD_LEFT_TRIGGER], "no hand on its handle: no shot");
        left->trigger = 0.0f;
        left->buttons = VR_BUTTON_GRIP;
        /* the right one is free: beside the face its trigger takes a grenade */
        settings.grenades = settings.throw_gesture = 1;
        right->grip.position[0] = 0.4f;
        right->grip.position[1] = -0.1f;
        right->grip.position[2] = 0.0f;
        for (index = 0; index < 90; index++)
            STEP();
        right->buttons = VR_BUTTON_TRIGGER;
        right->trigger = 1.0f;
        STEP();
        CHECK(input.grenade_held[VR_HAND_RIGHT] && input.fore, "a grenade in the free hand");
        right->buttons = 0;
        right->trigger = 0.0f;
        STEP();
        /* its action acts and reloads nothing */
        right->buttons = VR_BUTTON_UPPER;
        STEP();
        CHECK(input.acting && !pad.analog[VR_PAD_X] && !input.reload[VR_ROLE_MAIN] && !input.reload[VR_ROLE_OFF],
            "the action acts alone");
        /* closed away from the handle: nothing taken; closed at it, 10 cm off: both hold it again, and it fires */
        right->buttons = VR_BUTTON_GRIP;
        for (index = 0; index < 5; index++)
            STEP();
        CHECK(input.fore && input.left_handed, "closed elsewhere");
        right->buttons = 0;
        STEP();
        right->grip.position[0] = 0.2f;
        right->grip.position[1] = -0.3f;
        right->grip.position[2] = -0.25f;
        for (index = 0; index < 30; index++)
            STEP();
        right->buttons = VR_BUTTON_GRIP;
        STEP();
        CHECK(!input.fore && !input.left_handed && input.gripped && input.supporting && input.hold == VR_HELD_BOTH &&
            input.passes == passes + 2 && input.shoulder_grabs == grabs, "taken by its handle (%d, %d, %d)", input.fore,
            input.left_handed, input.hold);
        right->buttons |= VR_BUTTON_TRIGGER;
        right->trigger = 1.0f;
        STEP();
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255 && input.hold == VR_HELD_BOTH, "it fires");
        /* a player whose hand rests open on the handle: the finger that pulls holds it, let go of only after */
        right->buttons = VR_BUTTON_TRIGGER;
        STEP();
        CHECK(!input.left_handed && input.holding && !input.gripped && pad.analog[VR_PAD_RIGHT_TRIGGER] == 255,
            "the finger on the trigger holds it");
        right->buttons = 0;
        right->trigger = 0.0f;
        STEP();
        CHECK(input.fore && input.left_handed && input.holding && input.passes == passes + 3,
            "and off it, the left keeps it (%d, %d)", input.fore, input.left_handed);
        /* that hand lay lightly on it, and did not move: its grip counts as closed as it did */
        CHECK(vr_input_kept(&input, &settings) == 1 << VR_HAND_LEFT, "the light hand's grip kept");
        left->buttons = 0;
        for (index = 0; index < 60; index++)
            STEP();
        CHECK(!input.holding && !vr_input_kept(&input, &settings), "till it opens");
        /* the finger alone, and the left opens; then the finger: it falls, and is not stuck to an open hand */
        BOTH();
        right->buttons = VR_BUTTON_TRIGGER;
        right->trigger = 1.0f;
        STEP();
        left->buttons = 0;
        for (index = 0; index < 30; index++)
            STEP();
        CHECK(input.holding && !input.left_handed, "the finger has it alone");
        right->buttons = 0;
        right->trigger = 0.0f;
        for (index = 0; index < 60; index++)
            STEP();
        CHECK(!input.holding && input.shoulder_kind == VR_SHOULDER_DROP, "no hand on it: it falls");

        /* the trigger pulled at the handle takes it too, its grip open */
        BOTH();
        right->buttons = 0;
        for (index = 0; index < 20; index++)
            STEP();
        right->buttons = VR_BUTTON_TRIGGER;
        right->trigger = 1.0f;
        STEP();
        CHECK(!input.fore && !input.left_handed && !input.gripped && pad.analog[VR_PAD_RIGHT_TRIGGER] == 255 &&
            !input.grenade_held[VR_HAND_RIGHT], "the finger takes it, and fires");
        /* off it, it is that hand's while it lies on the handle, and the left's as it is lifted */
        right->buttons = 0;
        right->trigger = 0.0f;
        right->thumb = 0.75f;
        for (index = 0; index < 30; index++)
            STEP();
        CHECK(!input.fore && !input.left_handed && input.holding, "a hand that lies on it");
        right->thumb = 0.0f;
        STEP();
        CHECK(input.fore && input.left_handed && input.holding, "lifted: the left's");

        /* the left opens as well: it falls; but with the right hand still lying on the handle, that one has it */
        for (way = 0; way < 3; way++)
        {
            BOTH();
            grabs = input.shoulder_grabs;
            right->buttons = 0;
            right->thumb = way ? 0.75f : 0.0f;
            right->grip.position[0] = way == 2 ? 0.4f : 0.1f;
            STEP();
            for (index = 0; index < 60; index++)
                STEP();
            left->buttons = 0;
            for (index = 0; index < 60; index++)
                STEP();
            if (way == 1)
                CHECK(input.holding && !input.left_handed && !input.fore && input.shoulder_grabs == grabs, "it has it");
            else
                CHECK(!input.holding && input.shoulder_kind == VR_SHOULDER_DROP, "both open: it falls (%d)", way);
            CHECK(!input.fore, "by the fore-end no more");
        }

        /* a magazine in the free hand, or a step of the reload: held by its handle, in the left */
        for (way = 0; way < 2; way++)
        {
            BOTH();
            right->buttons = 0;
            STEP();
            if (way)
                input.magazine = 1;
            else
                settings.reload = VR_RELOAD_BEGUN;
            STEP();
            CHECK(!input.fore && input.left_handed && input.holding, "in the left hand by its handle (%d)", way);
        }

        /* a pistol, or a hand at the rifle's handle: that hand takes it by the handle at once */
        BOTH();
        settings.off_place[2] = -0.02f;
        settings.off_place[1] = -0.1f;
        left->grip.position[2] = -0.3f;
        STEP();
        right->buttons = 0;
        STEP();
        CHECK(!input.fore && input.left_handed && input.holding && input.passes == passes + 1, "a pistol changes hands");
        left->buttons |= VR_BUTTON_TRIGGER;
        left->trigger = 1.0f;
        STEP();
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255, "and fires there");
        return 0;
#undef BOTH
#undef STEP
    }
    CASE("physical") {
        unsigned long grabs;
        int hits = 0, held_hand, still;

        /* the hands as they hold: a weapon that came at a new life is held, though its grip is not */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.physical = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.physical && !input.holding, "no weapon yet, the hands empty");
        vr_input_weapon_taken(&input);
        CHECK(input.holding && !input.gripped, "a new life's weapon: held, not by its grip (%d, %d)", input.holding,
            input.gripped);
        /* the hand that holds it fires; the empty hand's trigger is the grenade's */
        frame.hand[VR_HAND_RIGHT].trigger = 1.0f;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255 && pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "the weapon's hand fires");
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 255 && pad.analog[VR_PAD_RIGHT_TRIGGER] == 0,
            "the empty hand's trigger, a grenade");
        /* its grip pressed takes hold (no strike); let go away from the shoulders, the weapon goes back to its own */
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.holding && input.gripped && pad.analog[VR_PAD_B] == 0, "gripped, no strike (%d)", pad.analog[VR_PAD_B]);
        grabs = input.shoulder_grabs;
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.holding && input.shoulder_grabs == grabs + 1 && input.shoulder_kind == VR_SHOULDER_PUT &&
            input.shoulder_side == -1, "let go: put back at its own shoulder (%d, %lu, %d, %d)", input.holding,
            input.shoulder_grabs, input.shoulder_kind, input.shoulder_side);
        /* empty: the main trigger is a grenade, the stick's click zooms nothing */
        frame.hand[VR_HAND_RIGHT].trigger = 1.0f;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_TRIGGER | VR_BUTTON_STICK;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 0 && pad.analog[VR_PAD_LEFT_TRIGGER] == 255 &&
            !(pad.buttons & VR_PAD_RIGHT_THUMB), "empty hands: a grenade, no shot, no zoom (%d, %d)",
            pad.analog[VR_PAD_RIGHT_TRIGGER], pad.analog[VR_PAD_LEFT_TRIGGER]);
        /* a grip at a shoulder that keeps nothing draws nothing */
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        at_shoulder(&frame, VR_HAND_RIGHT, VR_HAND_RIGHT);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        grabs = input.shoulder_grabs;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.holding && input.shoulder_grabs == grabs, "an empty shoulder: nothing drawn");
        /* at a shoulder that keeps a weapon, drawn into the hand, held by its grip */
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        settings.shoulder_full[VR_HAND_RIGHT] = 1;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.holding && input.gripped && input.shoulder_grabs == grabs + 1 &&
            input.shoulder_kind == VR_SHOULDER_DRAW && input.shoulder_side == VR_HAND_RIGHT && !input.left_handed,
            "drawn from the right shoulder (%d, %lu, %d, %d)", input.holding, input.shoulder_grabs, input.shoulder_kind,
            input.shoulder_side);
        /* carried to the left shoulder and let go there: kept there */
        at_shoulder(&frame, VR_HAND_RIGHT, VR_HAND_LEFT);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.holding, "carried while the grip is held");
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.holding && input.shoulder_kind == VR_SHOULDER_PUT && input.shoulder_side == VR_HAND_LEFT,
            "let go at the left shoulder (%d, %d, %d)", input.holding, input.shoulder_kind, input.shoulder_side);
        /* the left hand draws it there: the left now aims */
        settings.shoulder_full[VR_HAND_RIGHT] = 0;
        settings.shoulder_full[VR_HAND_LEFT] = 1;
        frame_of(&frame);
        at_shoulder(&frame, VR_HAND_LEFT, VR_HAND_LEFT);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.holding && input.left_handed && input.swaps == 1 && input.shoulder_kind == VR_SHOULDER_DRAW &&
            input.shoulder_side == VR_HAND_LEFT, "the left hand drew it (%d, %d, %lu)", input.holding,
            input.left_handed, input.swaps);
        settings.shoulder_full[VR_HAND_LEFT] = 0;
        /* the right hand holds it too, at the left: its trigger presses nothing */
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        frame.hand[VR_HAND_RIGHT].grip.position[0] = -0.12f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
        frame.hand[VR_HAND_RIGHT].trigger = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.supporting && pad.analog[VR_PAD_LEFT_TRIGGER] == 255 && pad.analog[VR_PAD_RIGHT_TRIGGER] == 0,
            "held with both, the other hand's trigger throws as a pad's (%d, %d)", input.supporting,
            pad.analog[VR_PAD_LEFT_TRIGGER]);
        /* nor its punch (the weapon's draw past) */
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        frame.hand[VR_HAND_RIGHT].trigger = 0.0f;
        for (index = 0; index < 50; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        for (index = 0; index < 4; index++)
        {
            frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.04f;
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.04f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            hits += pad.analog[VR_PAD_B] == 255;
        }
        CHECK(hits > 0, "both hands thrust together: the weapon's hand strikes");
        for (index = 0; index < 60; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        hits = 0;
        for (index = 0; index < 4; index++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.04f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            hits += pad.analog[VR_PAD_B] == 255;
        }
        frame.hand[VR_HAND_RIGHT].grip.position[2] = frame.hand[VR_HAND_LEFT].grip.position[2];
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(hits == 0, "the hand that holds it too (a foregrip) strikes nothing alone (%d)", hits);
        /* letting go of it, still, the other hand strikes nothing from where it was before it held it */
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.supporting && pad.analog[VR_PAD_B] == 0, "let go of it, no strike (%d)", pad.analog[VR_PAD_B]);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        /* the left lets go: handed over to the right, held still */
        grabs = input.shoulder_grabs;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.left_handed && input.swaps == 2 && input.holding && input.gripped && input.shoulder_grabs == grabs,
            "handed over to the right (%d, %lu, %d)", input.left_handed, input.swaps, input.holding);
        /* the empty left hand punches */
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        for (index = 0; index < 60; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        hits = 0;
        for (index = 0; index < 4; index++)
        {
            frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.04f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            hits += pad.analog[VR_PAD_B] == 255;
        }
        CHECK(hits > 0 && input.holding, "the empty hand's punch strikes (%d)", hits);
        CHECK(input.melee_hand == VR_HAND_LEFT, "the left hand's strike (%d)", input.melee_hand);
        /* the empty left hand takes a weapon from the ground: to that hand, by its grip */
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        for (index = 0; index < 60; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.9f;
        settings.grab_reach[VR_HAND_LEFT] = 1;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_X] == 255, "the left grip takes it (%d)", pad.analog[VR_PAD_X]);
        vr_input_weapon_taken(&input);
        settings.grab_reach[VR_HAND_LEFT] = 0;
        CHECK(input.left_handed && input.holding && input.gripped, "taken into the left hand, by its grip");
        /* with the grip as a toggle: let go, still held; a press lets go */
        settings.grip_toggle = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.holding, "toggled: held with the grip let go");
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.holding && input.shoulder_kind == VR_SHOULDER_PUT, "toggled: a press lets go");
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        /* in a seat the hands hold as the game's: the trigger fires (the seat's gun); back on foot, held */
        settings.grip_toggle = 0;
        settings.on_foot = 0;
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.physical && pad.analog[VR_PAD_RIGHT_TRIGGER] == 255, "in a seat the trigger fires (%d)",
            pad.analog[VR_PAD_RIGHT_TRIGGER]);
        settings.on_foot = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.physical && input.holding && !input.gripped, "on foot again: held, not by its grip");
        /* by a VR server's rules, let go away from the shoulders as it swings ahead: it falls, thrown so */
        frame_of(&frame);
        for (still = 0; still < 30; still++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        held_hand = input.left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT;
        settings.drop = 1;
        vr_input_weapon_taken(&input);
        frame.hand[held_hand].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[held_hand].grip.position[2] -= 0.05f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[held_hand].grip.position[2] -= 0.05f;
        frame.hand[held_hand].buttons = 0;
        grabs = input.shoulder_grabs;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.holding && input.shoulder_grabs == grabs + 1 && input.shoulder_kind == VR_SHOULDER_DROP &&
            input.shoulder_side == -1, "a VR server's rules: let go, it falls (%d, %lu, %d, %d)", input.holding,
            input.shoulder_grabs, input.shoulder_kind, input.shoulder_side);
        {
            float velocity[3];

            memcpy(velocity, input.drop_velocity, sizeof(velocity));
            CHECK(velocity[2] < -0.5f && fabsf(velocity[0]) < 0.01f && fabsf(velocity[1]) < 0.01f,
                "thrown ahead as the hand swung (%f, %f, %f)", velocity[0], velocity[1], velocity[2]);
        }
        settings.drop = 0;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        /* the game's hands: always held, the grip strikes */
        settings.physical = 0;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.physical && !input.holding && pad.analog[VR_PAD_B] == 255, "the game's hands: the grip strikes");
        return 0;
    }
    CASE("calm") {
        /* by a VR server's rules, a weapon hurled away: the arm's swing on is no punch, a punch VR_PUNCH_CALM later is */
        int punches = 0, still;

        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.physical = settings.on_foot = settings.drop = 1;
        frame_of(&frame);
        for (index = 0; index < 60; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_weapon_taken(&input);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.holding && input.gripped, "the weapon held by its grip");
        for (index = 0; index < 8; index++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.02f;
            if (index == 3)
                frame.hand[VR_HAND_RIGHT].buttons = 0;
            if (index > 3)
                frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.02f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            punches += pad.analog[VR_PAD_B] != 0;
        }
        CHECK(!input.holding && input.shoulder_kind == VR_SHOULDER_DROP, "hurled away (%d)", input.holding);
        CHECK(punches == 0, "the arm's swing on is no punch (%d)", punches);
        frame_of(&frame);
        for (index = 0; index < 60; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        for (index = 0; index < 6; index++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.04f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(pad.analog[VR_PAD_B] == 255, "a punch with the empty hand later is");

        /* the place of a hand that moves slowly jumps 4 cm ahead for a frame: the tracking's, no punch */
        frame_of(&frame);
        for (index = 0; index < 90; index++)
        {
            if (index >= 60)
                frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.5f * SECONDS;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.04f;
        for (index = 0; index < 5; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_B] == 0, "a jump of the tracking is no punch");
        }

        /* out of a seat, the hand let go of the wheel swings up: no punch */
        settings.on_foot = 0;
        settings.seated = 1;
        frame_of(&frame);
        for (index = 0; index < 90; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        settings.on_foot = 1;
        settings.seated = 0;
        for (index = 0; index < 8; index++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.04f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_B] == 0, "out of a seat, no punch");
        }

        /* the grip slackens with the hand still, then closes: held; open for longer: it falls */
        for (still = 0; still < 2; still++)
        {
            unsigned long grabs;

            frame_of(&frame);
            vr_input_weapon_taken(&input);
            frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
            for (index = 0; index < 60; index++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.holding && input.gripped, "held by its grip again");
            grabs = input.shoulder_grabs;
            frame.hand[VR_HAND_RIGHT].buttons = 0;
            for (index = 0; index < 10; index++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.holding && input.shoulder_grabs == grabs, "a grip slackened a moment lets nothing fall");
            if (!still)
                frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
            for (index = 0; index < 20; index++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.holding == !still && input.shoulder_grabs == grabs + (still ? 1 : 0),
                "closed again it is held, left open it falls (%d, %lu)", input.holding, input.shoulder_grabs - grabs);
        }

        /* the player dies with a grenade in hand: none thrown when the button is let go in a swing */
        settings.throw_gesture = 1;
        settings.grenades = 1;
        frame_of(&frame);
        for (index = 0; index < 60; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.3f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.1f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = 0.0f;
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        for (index = 0; index < 3; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.grenade_held[VR_HAND_LEFT], "a grenade in hand");
        settings.grenades = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.grenade_held[VR_HAND_LEFT], "dead: it is in no hand");
        return 0;
    }
    CASE("dual") {
        unsigned long grabs;
        int still;

        /* in a game with no network, by a VR server's rules: the right hand holds its weapon */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.physical = 1;
        settings.drop = settings.dual = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_weapon_taken(&input);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.holding && input.gripped && !input.off_holding, "the right hand holds its weapon");
        /* the left hand draws from the left shoulder: it holds that weapon itself, the right keeps its own */
        settings.shoulder_full[VR_HAND_LEFT] = 1;
        at_shoulder(&frame, VR_HAND_LEFT, VR_HAND_LEFT);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        grabs = input.shoulder_grabs;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.off_holding && input.off_side == VR_HAND_LEFT && input.shoulder_grabs == grabs &&
            input.holding && !input.left_handed && input.swaps == 0, "the left hand holds the shoulder's weapon (%d, %d, %lu, %d)",
            input.off_holding, input.off_side, input.shoulder_grabs, input.left_handed);
        settings.shoulder_full[VR_HAND_LEFT] = 0;
        /* the left hand at the right: not a support; the left trigger is that weapon's, no grenade */
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.12f;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.off_holding && !input.supporting && !input.off_at_weapon && pad.analog[VR_PAD_LEFT_TRIGGER] == 0,
            "the left trigger: no grenade (%d, %d, %d)", input.supporting, input.off_at_weapon,
            pad.analog[VR_PAD_LEFT_TRIGGER]);
        CHECK(input.off_side == VR_HAND_LEFT && input.off_trigger == 1.0f && input.off_transfers == 0,
            "told: the left shoulder's, its trigger pulled (%d, %f, %lu)", input.off_side, input.off_trigger,
            input.off_transfers);
        /* the right hand lets go: the left's weapon is the one in hand, the left aims */
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        grabs = input.shoulder_grabs;
        for (still = 0; still < 20; still++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.off_holding && input.off_transfers == 1 && input.holding && input.gripped && input.left_handed &&
            input.shoulder_grabs == grabs + 1, "the right let go: the left's weapon in hand (%d, %lu, %d, %d)",
            input.off_holding, input.off_transfers, input.holding, input.left_handed);
        /* the right hand draws from the right shoulder, then lets go: back to that shoulder, nothing else */
        settings.shoulder_full[VR_HAND_RIGHT] = 1;
        frame.hand[VR_HAND_LEFT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        at_shoulder(&frame, VR_HAND_RIGHT, VR_HAND_RIGHT);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.off_holding && input.off_side == VR_HAND_RIGHT, "the right hand holds the right shoulder's weapon");
        /* (drawn, that shoulder keeps nothing now) */
        settings.shoulder_full[VR_HAND_RIGHT] = 0;
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        grabs = input.shoulder_grabs;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.off_holding && input.holding && input.left_handed && input.off_transfers == 1 &&
            input.shoulder_grabs == grabs, "the right let go: its weapon back, the left's kept (%d, %d, %d, %lu)",
            input.off_holding, input.holding, input.left_handed, input.off_transfers);
        CHECK(input.off_releases == 1 && input.off_release_side == VR_HAND_RIGHT,
            "let go at the free right shoulder: kept there (%lu, %d)", input.off_releases, input.off_release_side);
        /* drawn again, and let go there once another weapon is kept there: kept there (the other one moving
           to the free shoulder), and with both shoulders keeping one, it falls */
        settings.shoulder_full[VR_HAND_RIGHT] = 1;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.off_holding, "the right hand holds the right shoulder's weapon again");
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.off_holding && input.off_releases == 2 && input.off_release_side == VR_HAND_RIGHT,
            "let go at a shoulder that keeps another, the other free: kept there (%lu, %d)", input.off_releases,
            input.off_release_side);
        settings.shoulder_full[VR_HAND_LEFT] = 1;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.off_holding, "the right hand holds the right shoulder's weapon once more");
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        settings.shoulder_full[VR_HAND_LEFT] = 0;
        CHECK(!input.off_holding && input.off_releases == 3 && input.off_release_side == -1,
            "let go at a shoulder with both keeping one: it falls (%lu, %d)", input.off_releases,
            input.off_release_side);
        /* drawn again and let go before the head as it swings ahead: it falls, thrown so */
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        settings.shoulder_full[VR_HAND_RIGHT] = 0;
        CHECK(input.off_holding, "the right hand holds the right shoulder's weapon a third time");
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.2f;
        frame.hand[VR_HAND_RIGHT].grip.position[1] = -0.35f;
        frame.hand[VR_HAND_RIGHT].grip.position[2] = -0.35f;
        for (still = 0; still < 30; still++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.05f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.05f;
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.off_holding && input.off_releases == 4 && input.off_release_side == -1 &&
            input.off_drop_velocity[2] < -0.5f, "let go at no shoulder: it falls, thrown ahead (%lu, %d, %f)",
            input.off_releases, input.off_release_side, input.off_drop_velocity[2]);
        /* the main hand lets go at a shoulder that keeps another weapon: kept there, the other free; it falls
           with both keeping one */
        settings.shoulder_full[VR_HAND_LEFT] = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        at_shoulder(&frame, VR_HAND_LEFT, VR_HAND_LEFT);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = 0;
        grabs = input.shoulder_grabs;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.holding && input.shoulder_grabs == grabs + 1 && input.shoulder_kind == VR_SHOULDER_PUT &&
            input.shoulder_side == VR_HAND_LEFT, "let go at a full shoulder, the other free: put there (%d, %d)",
            input.holding, input.shoulder_kind);
        vr_input_weapon_taken(&input);
        settings.shoulder_full[VR_HAND_RIGHT] = 1;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = 0;
        grabs = input.shoulder_grabs;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.holding && input.shoulder_grabs == grabs + 1 && input.shoulder_kind == VR_SHOULDER_DROP,
            "let go at a shoulder with both keeping one: it falls (%d, %d)", input.holding, input.shoulder_kind);
        settings.shoulder_full[VR_HAND_LEFT] = settings.shoulder_full[VR_HAND_RIGHT] = 0;
        vr_input_weapon_taken(&input);
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        settings.shoulder_full[VR_HAND_RIGHT] = 1;
        at_shoulder(&frame, VR_HAND_RIGHT, VR_HAND_RIGHT);
        /* held again as those rules end (a network game begins): let go of */
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.off_holding, "the right hand holds it again");
        settings.dual = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.off_holding && input.holding && input.left_handed, "no dual wield: let go of (%d)", input.off_holding);
        /* not by those rules: the shoulder's weapon goes to the drawing hand, as always */
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.off_holding && input.shoulder_kind == VR_SHOULDER_DRAW && !input.left_handed,
            "no dual wield: drawn into the hand (%d, %d, %d)", input.off_holding, input.shoulder_kind, input.left_handed);
        return 0;
    }
    CASE("places") {
        unsigned long grabs;

        /* the weapons in their places (by a VR server's rules, the hands as they hold): the right hand holds a
           new life's weapon, not by its grip */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.physical = 1;
        settings.drop = settings.dual = settings.places = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_weapon_taken(&input);
        CHECK(input.places && input.holding && !input.gripped, "held, not by its grip");
        /* the switch button presses nothing: the main hand's exchange, once a press */
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_UPPER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.weapon_switches == 1 && pad.analog[VR_PAD_Y] == 0, "the switch: told once, not pressed (%lu, %d)",
            input.weapon_switches, pad.analog[VR_PAD_Y]);
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        /* the left grip at a weapon on the ground, the right not gripping its own: asked for, for the left hand,
           the action not held, the right keeping its weapon */
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.9f;
        settings.grab_reach[VR_HAND_LEFT] = 1;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.grab_requests == 1 && input.grab_request_hand == VR_HAND_LEFT && pad.analog[VR_PAD_X] == 0 &&
            !input.grabbing[VR_HAND_LEFT], "the left hand's grab asked for (%lu, %d, %d)", input.grab_requests,
            input.grab_request_hand, pad.analog[VR_PAD_X]);
        CHECK(input.holding && !input.left_handed && !input.off_holding, "the right keeps its weapon");
        settings.grab_reach[VR_HAND_LEFT] = 0;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        /* the right hand bare (its weapon thrown away): its grip at a weapon asks for it; given it, held by
           that grip */
        vr_input_bare(&input);
        CHECK(!input.holding, "bare");
        settings.grab_reach[VR_HAND_RIGHT] = 1;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.grab_requests == 2 && input.grab_request_hand == VR_HAND_RIGHT, "the right hand's grab asked for");
        settings.grab_reach[VR_HAND_RIGHT] = 0;
        vr_input_hand_taken(&input, VR_HAND_RIGHT);
        CHECK(input.holding && input.gripped && !input.left_handed, "taken into the right hand, by its grip");
        /* let go at a shoulder that keeps one: exchanged for it, the hand holding that one, not by its grip */
        settings.shoulder_full[VR_HAND_RIGHT] = 1;
        at_shoulder(&frame, VR_HAND_RIGHT, VR_HAND_RIGHT);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        grabs = input.shoulder_grabs;
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.shoulder_grabs == grabs + 1 && input.shoulder_kind == VR_SHOULDER_EXCHANGE &&
            input.shoulder_side == VR_HAND_RIGHT && input.shoulder_hand == VR_HAND_RIGHT,
            "exchanged at the right shoulder (%lu, %d, %d)", input.shoulder_grabs - grabs, input.shoulder_kind,
            input.shoulder_side);
        CHECK(input.holding && !input.gripped, "the shoulder's weapon held, not by its grip");
        /* gripped there again: held by it, nothing drawn */
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.gripped && input.shoulder_grabs == grabs + 1, "gripped, nothing drawn");
        settings.shoulder_full[VR_HAND_RIGHT] = 0;
        /* the other hand takes the weapon the game gave, by its grip held */
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(vr_input_off_taken(&input), "the other hand takes it");
        CHECK(input.off_holding && input.off_gripped && input.off_side == -1, "held by the left grip");
        /* let go at a shoulder that keeps one: exchanged, the left then holding that one, not by its grip */
        settings.shoulder_full[VR_HAND_LEFT] = 1;
        at_shoulder(&frame, VR_HAND_LEFT, VR_HAND_LEFT);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.off_exchanges == 1 && input.off_exchange_side == VR_HAND_LEFT && input.off_holding &&
            !input.off_gripped && input.off_releases == 0, "the left exchanged at its shoulder (%lu, %d, %d, %d)",
            input.off_exchanges, input.off_exchange_side, input.off_holding, input.off_gripped);
        /* gripped there again: held by it, nothing drawn; then let go at that shoulder, keeping nothing now:
           kept there */
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.off_gripped && input.off_holding && input.off_exchanges == 1, "the left gripped, nothing drawn");
        settings.shoulder_full[VR_HAND_LEFT] = 0;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.off_holding && input.off_releases == 1 && input.off_release_side == VR_HAND_LEFT,
            "let go at the left shoulder: kept there (%lu, %d)", input.off_releases, input.off_release_side);
        /* taken by the other hand not gripping: held until gripped; the right lets its own fall: the left's
           weapon in hand, not by its grip */
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_off_taken(&input);
        CHECK(input.off_holding && !input.off_gripped, "the left holds it, not by its grip");
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        grabs = input.shoulder_grabs;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.shoulder_grabs == grabs + 1 && input.shoulder_kind == VR_SHOULDER_DROP, "the right's falls");
        CHECK(input.left_handed && input.holding && !input.gripped && !input.off_holding && input.off_transfers == 1,
            "the left's in hand, not by its grip (%d, %d, %d, %lu)", input.left_handed, input.holding, input.gripped,
            input.off_transfers);
        /* with the grip as a toggle, the other hand's weapon held not by its grip: a press grips it, not lets go */
        settings.grip_toggle = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(vr_input_off_taken(&input) && !input.off_gripped, "the right holds one, not by its grip");
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.off_holding && input.off_gripped && input.off_releases == 1, "pressed: gripped, kept (%d, %d, %lu)",
            input.off_holding, input.off_gripped, input.off_releases);
        return 0;
    }
    CASE("laid") {
        int step, hand;

        /* the weapons in their places, the right hand holding one by its grip over another on the ground */
        for (hand = VR_HAND_LEFT; hand < VR_HAND_COUNT; hand++)
        {
            int other = hand == VR_HAND_LEFT;
            int const *held = other ? &input.off_holding : &input.holding;

            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.physical = 1;
            settings.drop = settings.dual = settings.places = 1;
            frame_of(&frame);
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            vr_input_weapon_taken(&input);
            input.off_holding = other;
            settings.swap_target[hand] = 1;
            /* (held by no grip yet: closing takes the other) */
            frame.hand[hand].buttons = VR_BUTTON_GRIP;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.grab_requests == 1 && input.grab_request_hand == hand && input.grab_request_pulled,
                "closed over it from afar: exchanged (%d: %lu)", hand, input.grab_requests);
            for (step = 0; step < 90; step++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.grab_requests == 1 && *held, "held on: nothing more (%lu)", input.grab_requests);
            /* a flicker of the grip: neither let go nor exchanged */
            frame.hand[hand].buttons = 0;
            for (step = 0; step < 3; step++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            frame.hand[hand].buttons = VR_BUTTON_GRIP;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.grab_requests == 1 && *held, "a flicker: held (%lu)", input.grab_requests);
            /* opened for a third of a second and closed: exchanged, the weapon in hand meanwhile */
            settings.grab_reach[hand] = 1;
            frame.hand[hand].buttons = 0;
            for (step = 0; step < 30; step++)
            {
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                CHECK(*held && input.swap_open[hand] > 0.0f, "open over it: still held (%d)", step);
            }
            frame.hand[hand].buttons = VR_BUTTON_GRIP;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.grab_requests == 2 && input.grab_request_hand == hand && !input.grab_request_pulled && *held,
                "closed again: exchanged, within reach (%lu)", input.grab_requests);
            CHECK(input.swap_open[hand] == 0.0f, "over");
            /* opened and left so: it falls after half a second */
            frame.hand[hand].buttons = 0;
            for (step = 0; step < 40; step++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(*held, "not before half a second");
            for (step = 0; step < 10; step++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(!*held && input.grab_requests == 2, "left open: let fall");
        }
        /* opened over it in a throw: let go at once */
        vr_input_weapon_taken(&input);
        input.gripped = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        for (step = 0; step < 12; step++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.02f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.02f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.holding && input.swap_open[VR_HAND_RIGHT] == 0.0f, "thrown: gone at once");
        /* a grip closed on nothing takes what comes under it a moment later, not long after */
        for (step = 0; step < 2; step++)
        {
            int late = step, wait;

            memset(&input, 0, sizeof(input));
            settings = settings_of(0, 0.5f, 1);
            settings.physical = 1;
            settings.drop = settings.dual = settings.places = 1;
            frame_of(&frame);
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            vr_input_weapon_taken(&input);
            frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
            for (wait = 0; wait < (late ? 30 : 10); wait++)
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            settings.pull_target[VR_HAND_LEFT] = 1;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.pull_armed[VR_HAND_LEFT] == !late, "closed %s: %s", late ? "long before" : "just before",
                late ? "not armed" : "armed");
        }
        return 0;
    }
    CASE("pull") {
        int step;
        float angle;

        /* the weapons in their places, the right hand holding one; the left, empty, points at a weapon further
           off than its reach (the settings' pull_target) */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.physical = 1;
        settings.drop = settings.dual = settings.places = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_weapon_taken(&input);
        settings.pull_target[VR_HAND_LEFT] = 1;
        /* its grip arms the pull: nothing asked for while the hand is held still */
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.pull_armed[VR_HAND_LEFT] && input.grab_requests == 0, "armed, nothing asked (%d, %lu)",
            input.pull_armed[VR_HAND_LEFT], input.grab_requests);
        for (step = 0; step < 30; step++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.grab_requests == 0 && input.pull_armed[VR_HAND_LEFT], "held still: nothing asked");
        /* flicked toward the head (4 cm a frame): asked for, for the left hand, pulled; disarmed */
        for (step = 0; step < 4; step++)
        {
            frame.hand[VR_HAND_LEFT].grip.position[1] += 0.02f;
            frame.hand[VR_HAND_LEFT].grip.position[2] += 0.035f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(input.grab_requests == 1 && input.grab_request_hand == VR_HAND_LEFT && input.grab_request_pulled &&
            !input.pull_armed[VR_HAND_LEFT], "the flick pulls (%lu, %d, %d)", input.grab_requests,
            input.grab_request_hand, input.grab_request_pulled);
        CHECK(input.holding && !input.left_handed && !input.off_holding, "the right keeps its weapon");
        /* armed again, the grip let go: disarmed, a flick then asks nothing */
        frame.hand[VR_HAND_LEFT].buttons = 0;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.pull_armed[VR_HAND_LEFT], "let go: disarmed");
        for (step = 0; step < 4; step++)
        {
            frame.hand[VR_HAND_LEFT].grip.position[2] += 0.04f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(input.grab_requests == 1, "a flick with the grip let go asks nothing");
        /* armed, the wrist turned up fast (0.1 radians a frame): pulled */
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        for (step = 1, angle = 0.0f; step <= 6; step++)
        {
            angle = 0.1f * step;
            frame.hand[VR_HAND_LEFT].aim.orientation[0] = sinf(angle * 0.5f);
            frame.hand[VR_HAND_LEFT].aim.orientation[3] = cosf(angle * 0.5f);
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(input.grab_requests == 2 && input.grab_request_pulled, "the wrist turned up pulls (%lu)",
            input.grab_requests);
        /* armed too long (past VR_PULL_SECONDS): disarmed, a flick asks nothing */
        frame.hand[VR_HAND_LEFT].buttons = 0;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        for (step = 0; step < 150; step++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.pull_armed[VR_HAND_LEFT], "too long: disarmed");
        for (step = 0; step < 4; step++)
        {
            frame.hand[VR_HAND_LEFT].grip.position[2] += 0.04f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(input.grab_requests == 2, "a flick after it asks nothing");
        /* a weapon within the hand's reach is taken there, not pulled */
        frame.hand[VR_HAND_LEFT].buttons = 0;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        settings.grab_reach[VR_HAND_LEFT] = 1;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.grab_requests == 3 && !input.grab_request_pulled && !input.pull_armed[VR_HAND_LEFT],
            "within reach: taken, not pulled");
        /* nothing pointed at: the grip arms nothing */
        settings.grab_reach[VR_HAND_LEFT] = settings.pull_target[VR_HAND_LEFT] = 0;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.pull_armed[VR_HAND_LEFT], "nothing pointed at: not armed");
        /* not by a VR server's rules (no places): never armed */
        settings.places = 0;
        settings.pull_target[VR_HAND_LEFT] = 1;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.pull_armed[VR_HAND_LEFT], "no places: not armed");
        /* the other hand's grip at the weapon in hand holds it with both: it arms nothing, however the wrists turn
           (the rifle swung up, the weapon pointed at stays on the ground) */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.physical = 1;
        settings.drop = settings.dual = settings.places = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_weapon_taken(&input);
        settings.pull_target[VR_HAND_LEFT] = 1;
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.1f;
        frame.hand[VR_HAND_LEFT].aim = frame.hand[VR_HAND_LEFT].grip;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.supporting && !input.pull_armed[VR_HAND_LEFT], "both hands on the weapon: not armed (%d, %d)",
            input.supporting, input.pull_armed[VR_HAND_LEFT]);
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.off_at_weapon && !input.supporting, "where its grip would hold the weapon, not holding it");
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        for (step = 1; step <= 8; step++)
        {
            angle = 0.1f * step;
            frame.hand[VR_HAND_LEFT].aim.orientation[0] = sinf(angle * 0.5f);
            frame.hand[VR_HAND_LEFT].aim.orientation[3] = cosf(angle * 0.5f);
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(input.grab_requests == 0, "both hands on the weapon, swung up: nothing asked (%lu)", input.grab_requests);
        /* armed, then the hand brought to the weapon in hand: disarmed */
        frame_of(&frame);
        for (step = 0; step < 30; step++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.pull_armed[VR_HAND_LEFT], "armed away from the weapon in hand");
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.1f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.supporting && !input.pull_armed[VR_HAND_LEFT], "brought to it: disarmed");
        for (step = 0; step < 30; step++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.supporting && !input.pull_armed[VR_HAND_LEFT], "come to rest at it: held with both");
        /* armed, one frame's jump of the wrist (a hitch, the tracking's): nothing asked */
        frame_of(&frame);
        for (step = 0; step < 30; step++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].aim.orientation[0] = sinf(0.25f);
        frame.hand[VR_HAND_LEFT].aim.orientation[3] = cosf(0.25f);
        for (step = 0; step < 20; step++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.grab_requests == 0 && input.pull_armed[VR_HAND_LEFT], "one frame's jump: nothing asked (%lu)",
            input.grab_requests);
        /* armed, the whole body stepping back (hand and head together): nothing asked */
        for (step = 0; step < 8; step++)
        {
            frame.head.position[2] += 0.03f;
            frame.hand[VR_HAND_LEFT].grip.position[2] += 0.03f;
            frame.hand[VR_HAND_LEFT].aim.position[2] += 0.03f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(input.grab_requests == 0 && input.pull_armed[VR_HAND_LEFT], "a step back: nothing asked (%lu)",
            input.grab_requests);
        /* armed, the hand lost to the tracking a frame: still armed, and it flicks */
        frame.hand[VR_HAND_LEFT].tracked = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.pull_armed[VR_HAND_LEFT], "a frame's tracking lost: still armed");
        frame.hand[VR_HAND_LEFT].tracked = 1;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.grab_requests == 0, "tracked again in place: nothing asked");
        /* armed, the weapon no longer pointed at or in sight (no target): disarmed */
        settings.pull_target[VR_HAND_LEFT] = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.pull_armed[VR_HAND_LEFT], "no target: disarmed");
        settings.pull_target[VR_HAND_LEFT] = 1;
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.pull_armed[VR_HAND_LEFT], "armed again");
        /* armed, the menus coming up: disarmed */
        vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
        CHECK(!input.pull_armed[VR_HAND_LEFT], "the menus: disarmed");
        /* the grip a toggle (vr.grip_toggle): pressed and let go it stays armed, and the flick pulls */
        settings.grip_toggle = 1;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.pull_armed[VR_HAND_LEFT], "a toggled grip let go: still armed");
        for (step = 0; step < 4; step++)
        {
            frame.hand[VR_HAND_LEFT].grip.position[1] += 0.02f;
            frame.hand[VR_HAND_LEFT].grip.position[2] += 0.035f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(input.grab_requests == 1 && input.grab_request_pulled, "a toggled grip's flick pulls (%lu)",
            input.grab_requests);
        return 0;
    }
    CASE("hook") {
        struct vr_hook_hand *left = &input.hook[VR_HAND_LEFT], *right = &input.hook[VR_HAND_RIGHT];
        unsigned long shots;
        int step, away;

#define STEP(count) \
        for (step = 0; step < (count); step++) \
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad)
#define LEFT(held) \
        (frame.hand[VR_HAND_LEFT].buttons = (held), \
            frame.hand[VR_HAND_LEFT].trigger = (held) & VR_BUTTON_TRIGGER ? 1.0f : 0.0f)
#define RIGHT(held) \
        (frame.hand[VR_HAND_RIGHT].buttons = (held), \
            frame.hand[VR_HAND_RIGHT].trigger = (held) & VR_BUTTON_TRIGGER ? 1.0f : 0.0f)
#define BOTH (VR_BUTTON_GRIP | VR_BUTTON_TRIGGER)
#define START \
        LEFT(0), RIGHT(0); \
        memset(&input, 0, sizeof(input)); \
        settings = settings_of(0, 0.5f, 1); \
        settings.physical = settings.drop = settings.dual = settings.places = settings.hook = 1; \
        settings.throw_gesture = 1; \
        frame_of(&frame); \
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.4f; \
        STEP(1); \
        vr_input_weapon_taken(&input)

        /* the left hand, empty, closed on nothing: it aims; its trigger fires the hook and takes no grenade */
        START;
        LEFT(VR_BUTTON_GRIP);
        STEP(12);
        CHECK(left->ready && !right->ready, "aims (%d %d)", left->ready, right->ready);
        LEFT(BOTH);
        STEP(3);
        CHECK(left->out && left->reel && left->shots == 1, "fired");
        CHECK(!input.grenades_taken && !pad.analog[VR_PAD_LEFT_TRIGGER], "no grenade");
        /* let go of, it hangs, whatever is under the hand: the weapon in the other, one on the ground */
        LEFT(VR_BUTTON_GRIP);
        memcpy(frame.hand[VR_HAND_LEFT].grip.position, frame.hand[VR_HAND_RIGHT].grip.position, sizeof(float[3]));
        frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.35f;
        settings.grab_reach[VR_HAND_LEFT] = settings.pull_target[VR_HAND_LEFT] = 1;
        STEP(60);
        CHECK(left->out && !left->reel && input.hold == VR_HELD_ONE && !input.supporting && !input.grab_requests,
            "it holds the rope alone (%d %d %lu)", left->out, input.hold, input.grab_requests);
        /* the arm's pull on it strikes nothing; the weapon's hand strikes on */
        settings.grab_reach[VR_HAND_LEFT] = settings.pull_target[VR_HAND_LEFT] = 0;
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.4f;
        STEP(60);
        for (step = 0; step < 12; step++)
        {
            frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.05f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(!input.strikes, "no punch");
        for (step = 0; step < 12; step++)
        {
            frame.hand[VR_HAND_RIGHT].grip.position[2] -= 0.05f;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        }
        CHECK(input.strikes == 1, "the other hand's (%lu)", input.strikes);
        LEFT(0);
        STEP(1);
        CHECK(!left->out, "open: off");
        /* the open hand's trigger, beside the face, is the grenade's; the grip closed over it then is none of the
        hook's */
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.1f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = 0.0f;
        STEP(60);
        LEFT(VR_BUTTON_TRIGGER);
        STEP(1);
        CHECK(input.grenades_taken == 1 && !left->out, "a grenade");
        STEP(15);
        LEFT(BOTH);
        STEP(30);
        CHECK(input.grenade_held[VR_HAND_LEFT] && !left->ready && !left->out, "held on to");
        /* a fist clenched at once has no grenade, and shoots no hook */
        shots = left->shots;
        LEFT(0);
        STEP(60);
        LEFT(VR_BUTTON_TRIGGER);
        STEP(2);
        LEFT(BOTH);
        STEP(30);
        CHECK(!input.grenade_held[VR_HAND_LEFT] && !left->out && left->shots == shots && !input.throws,
            "a fist (%d, %d, %lu of %lu, %lu)", input.grenade_held[VR_HAND_LEFT], left->out, left->shots, shots, input.throws);
        /* nor does a fist whose trigger closes at a foe's vehicle; away from it the trigger does */
        for (away = 0; away < 2; away++)
        {
            START;
            settings.fists = 1;
            settings.board_hold[VR_HAND_LEFT] = !away;
            LEFT(VR_BUTTON_GRIP);
            STEP(20);
            LEFT(BOTH);
            STEP(3);
            CHECK(left->out == away, "%s a foe's vehicle: %d", away ? "away from" : "at", left->out);
        }
        /* on the weapon in the other hand it supports that, and its trigger is as before */
        START;
        memcpy(frame.hand[VR_HAND_LEFT].grip.position, frame.hand[VR_HAND_RIGHT].grip.position, sizeof(float[3]));
        frame.hand[VR_HAND_LEFT].grip.position[2] -= 0.35f;
        LEFT(VR_BUTTON_GRIP);
        STEP(30);
        CHECK(input.supporting && !left->ready, "on the weapon");
        LEFT(BOTH);
        STEP(2);
        CHECK(!left->out && !input.aimed_throws && !input.grenades_taken, "its trigger does nothing (%lu)", input.aimed_throws);
        /* pointing at a weapon on the ground its grip is the pull's, till it opens */
        START;
        settings.pull_target[VR_HAND_LEFT] = 1;
        LEFT(VR_BUTTON_GRIP);
        STEP(20);
        settings.pull_target[VR_HAND_LEFT] = 0;
        STEP(200);
        CHECK(!left->ready, "the pull's");
        LEFT(BOTH);
        STEP(2);
        CHECK(!left->out && !left->shots, "nor fires");
        LEFT(0);
        STEP(1);
        LEFT(VR_BUTTON_GRIP);
        STEP(12);
        CHECK(left->ready, "closed again, the hook's");
        /* getting into a vehicle */
        START;
        settings.board_reach[VR_HAND_LEFT] = 1;
        LEFT(VR_BUTTON_GRIP);
        STEP(20);
        LEFT(BOTH);
        STEP(2);
        CHECK(!left->shots, "the vehicle's");
        /* at the helmet: the lamp, or the microphone */
        START;
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.0f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = 0.0f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = -0.1f;
        LEFT(VR_BUTTON_GRIP);
        STEP(20);
        LEFT(BOTH);
        STEP(2);
        CHECK(!left->shots, "the helmet's");
        /* a magazine in the hand */
        START;
        input.magazine = 1;
        settings.reload_gesture = settings.can_reload[VR_ROLE_MAIN] = 1;
        settings.reload = VR_RELOAD_BEGUN | VR_RELOAD_NEAR;
        LEFT(VR_BUTTON_GRIP);
        STEP(20);
        LEFT(BOTH);
        STEP(2);
        CHECK(!left->shots, "the weapon's own parts'");
        /* the weapon's hand fires that, whatever its grip does */
        START;
        RIGHT(VR_BUTTON_GRIP);
        STEP(20);
        RIGHT(BOTH);
        STEP(2);
        CHECK(!right->shots && pad.analog[VR_PAD_RIGHT_TRIGGER], "the weapon fires");
        /* empty, either hand's */
        START;
        vr_input_bare(&input);
        LEFT(VR_BUTTON_GRIP);
        RIGHT(VR_BUTTON_GRIP);
        STEP(20);
        LEFT(BOTH);
        RIGHT(BOTH);
        STEP(2);
        CHECK(left->out && right->out, "both (%d %d)", left->out, right->out);
        /* the weapon's hand not seen for a frame: what holds the player holds on, and no new one is fired */
        settings.on_foot = 0;
        STEP(1);
        CHECK(left->out && right->out && left->shots == 1, "held on to unseen (%d %d)", left->out, right->out);
        LEFT(0);
        STEP(1);
        LEFT(VR_BUTTON_GRIP);
        STEP(20);
        CHECK(!left->ready && !left->out, "none new");
        settings.on_foot = 1;
        /* in a seat there is none, and those fired are counted on */
        settings.walking = 0;
        STEP(1);
        CHECK(!left->out && !right->out && left->shots == 1 && right->shots == 1, "none in a seat (%lu %lu)", left->shots,
            right->shots);
        /* a weapon drawn in to the hand: the pull that drew it is no shot, the next is */
        START;
        vr_input_bare(&input);
        RIGHT(VR_BUTTON_GRIP);
        STEP(20);
        RIGHT(BOTH);
        STEP(5);
        CHECK(right->out, "out");
        input.hook_ended[VR_HAND_RIGHT]++;
        vr_input_weapon_taken(&input);
        STEP(20);
        CHECK(!right->out && input.holding && !pad.analog[VR_PAD_RIGHT_TRIGGER], "no shot (%d)", input.holding);
        RIGHT(VR_BUTTON_GRIP);
        STEP(2);
        RIGHT(BOTH);
        STEP(2);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER], "then its own");
        START;
        settings.hook = 0;
        LEFT(VR_BUTTON_GRIP);
        STEP(20);
        LEFT(BOTH);
        STEP(2);
        CHECK(!left->shots && !input.grenades_taken, "off: a fist, not the grenade's (%lu)", input.grenades_taken);
        LEFT(0);
        frame.hand[VR_HAND_LEFT].grip.position[1] = -0.1f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = 0.0f;
        STEP(20);
        LEFT(VR_BUTTON_TRIGGER);
        STEP(2);
        CHECK(!left->shots && input.grenades_taken == 1, "the open hand's trigger is the grenade's (%lu)", input.grenades_taken);
#undef STEP
#undef LEFT
#undef RIGHT
#undef BOTH
#undef START
        return 0;
    }
    CASE("swap") {
        /* the off grip takes the weapon at the main hand; the main hand pulls away: handed over */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.12f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.left_handed && input.swaps == 0, "the right hand holds it");
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.left_handed && input.swaps == 0, "taken at the main hand: not yet handed over");
        /* held together past the hand-over's time: a pistol in both hands, kept by the right */
        for (index = 0; index < 200; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.6f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.left_handed && input.swaps == 0, "held together a while, the right keeps it (%lu)", input.swaps);
        /* again, the main hand pulling away at once */
        frame.hand[VR_HAND_LEFT].buttons = 0;
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.2f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.32f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.swaps == 0, "not yet apart");
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.45f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.left_handed && input.swaps == 1, "the right hand pulled away: the left holds it");
        for (index = 0; index < 10; index++)
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.left_handed && input.swaps == 1, "once a hand-over, not while held");
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_RIGHT].trigger = 0.5f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255 && pad.analog[VR_PAD_LEFT_TRIGGER] == 128,
            "the left trigger fires now, the right throws");
        /* the off hand (now the right) taking it and pulling away itself lets go: no hand-over */
        frame_of(&frame);
        frame.hand[VR_HAND_RIGHT].grip.position[0] = -0.12f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.3f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.left_handed && input.swaps == 1, "the off hand pulling away lets go");
        /* and back to the right: taken at the left, the left pulling away */
        frame.hand[VR_HAND_RIGHT].buttons = 0;
        frame.hand[VR_HAND_RIGHT].grip.position[0] = -0.12f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.5f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.left_handed && input.swaps == 2, "the right hand takes it back");
        /* not with the main grip held, the hands apart, at the head, or without the gestures */
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.12f;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.6f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.swaps == 2, "the weapon's hand gripping keeps it");
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.7f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.swaps == 2, "the hands apart keep it");
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].grip.position[0] = -0.04f;
        frame.hand[VR_HAND_LEFT].grip.position[1] = 0.0f;
        frame.hand[VR_HAND_LEFT].grip.position[2] = -0.1f;
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.04f;
        frame.hand[VR_HAND_RIGHT].grip.position[1] = 0.0f;
        frame.hand[VR_HAND_RIGHT].grip.position[2] = -0.1f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.5f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.swaps == 2 && pad.analog[VR_PAD_WHITE] == 255, "together at the head is the flashlight");
        settings.gestures = 0;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.12f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.6f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.swaps == 2, "without the gestures, no swap");
        /* the setting changed: its hand again */
        settings.gestures = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.12f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.6f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.left_handed && input.swaps == 3, "swapped again");
        settings.left_handed = 1;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.left_handed, "left-handed set: the left");
        settings.left_handed = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(!input.left_handed, "right-handed set: the right, the swap forgotten");
        return 0;
    }
    CASE("refresh-rate") {
        static const float rates[4] = { 72.0f, 80.0f, 90.0f, 120.0f };

        CHECK(close_to(vr_nearest_refresh_rate(rates, 4, 90.0f), 90.0f, 0.001f), "a rate it has");
        CHECK(close_to(vr_nearest_refresh_rate(rates, 4, 100.0f), 90.0f, 0.001f), "the nearest under");
        CHECK(close_to(vr_nearest_refresh_rate(rates, 4, 144.0f), 120.0f, 0.001f), "above them all");
        CHECK(close_to(vr_nearest_refresh_rate(rates, 4, 60.0f), 72.0f, 0.001f), "below them all");
        /* no preference, and a headset that lists none: the runtime's own */
        CHECK(vr_nearest_refresh_rate(rates, 4, 0.0f) == 0.0f, "no preference");
        CHECK(vr_nearest_refresh_rate(rates, 0, 90.0f) == 0.0f, "no rates");
        return 0;
    }
    CASE("move-stick") {
        /* the right-handed moving with the right stick: the left turns, each stick's click goes with it (the turning
        one's zooms, the moving one's crouches) and A still jumps */
        char label[32];

        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 0);
        settings.move_stick = 1 + VR_HAND_RIGHT;
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].stick[1] = 1.0f;
        frame.hand[VR_HAND_LEFT].stick[0] = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_STICK;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_LOWER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.thumb[1] > 32000 && pad.thumb[0] == 0, "the right stick moves (%d %d)", pad.thumb[0], pad.thumb[1]);
        CHECK(input.turn < 0.0f, "the left turns to the right (%f)", input.turn);
        CHECK((pad.buttons & VR_PAD_RIGHT_THUMB) && !(pad.buttons & VR_PAD_LEFT_THUMB), "its click zooms (%x)", pad.buttons);
        CHECK(pad.analog[VR_PAD_A] == 255, "A jumps");
        CHECK(vr_input_label(&settings, VR_HAND_RIGHT, 1, 15, label, sizeof(label)) && !strcmp(label, "L Stick"),
            "the prompt for the zoom says so (%s)", label);
        CHECK(vr_input_label(&settings, VR_HAND_RIGHT, 1, 0, label, sizeof(label)) && !strcmp(label, "A"),
            "and the jump's is A (%s)", label);
        return 0;
    }
    CASE("trackpad") {
        CHECK(vr_trackpad_button(1, 0.8f, VR_BUTTON_STICK, 0) == VR_BUTTON_UPPER, "its top: the upper button");
        CHECK(vr_trackpad_button(1, -0.8f, VR_BUTTON_STICK, 0) == VR_BUTTON_LOWER, "its bottom: the lower");
        CHECK(vr_trackpad_button(1, 0.1f, VR_BUTTON_STICK, 0) == VR_BUTTON_STICK, "its middle: the stick's click");
        CHECK(vr_trackpad_button(1, -0.1f, VR_BUTTON_LOWER, 0) == VR_BUTTON_LOWER, "or the lower one's");
        /* pressed at the top and slid down it stays the upper button */
        CHECK(vr_trackpad_button(1, -0.8f, VR_BUTTON_STICK, VR_BUTTON_UPPER) == VR_BUTTON_UPPER, "slid: as pressed");
        CHECK(vr_trackpad_button(0, 0.8f, VR_BUTTON_STICK, VR_BUTTON_UPPER) == 0, "let go");
        CHECK(vr_trackpad_button(0, 0.8f, VR_BUTTON_STICK, 0) == 0, "only touched");
        return 0;
    }
    CASE("hatch") {
        /* a tank's driver: the weapons' switch is the hatch's, a press each, and presses nothing; not without one */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 0);
        settings.hatch = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_UPPER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.weapon_switches == 1, "a press moves the hatch (%lu)", input.weapon_switches);
        CHECK(!pad.analog[VR_PAD_Y], "and switches no weapon");
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.weapon_switches == 1, "held, once (%lu)", input.weapon_switches);
        frame.hand[VR_HAND_LEFT].buttons = 0;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        settings.hatch = 0;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_UPPER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.weapon_switches == 1 && pad.analog[VR_PAD_Y], "without a hatch, the switch as ever");
        return 0;
    }
    CASE("seat-switch") {
        for (index = 0; index < 2; index++)
        {
            int move_hand = index ? VR_HAND_RIGHT : VR_HAND_LEFT, aim_hand = !move_hand;

            /* in a seat with a view behind it the move hand's click switches the view, once a press, and does not
            crouch; the aiming hand's click still zooms (a tank's cannon, a passenger's weapon) */
            memset(&input, 0, sizeof(input));
            settings = settings_of(index, 0.5f, 0);
            settings.seat_switch = 1;
            frame_of(&frame);
            frame.hand[move_hand].buttons = VR_BUTTON_STICK;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.view_switches == 1, "a click switches the view (%lu)", input.view_switches);
            CHECK(!(pad.buttons & VR_PAD_LEFT_THUMB), "and does not crouch");
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.view_switches == 1, "held, once (%lu)", input.view_switches);
            frame.hand[move_hand].buttons = 0;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            frame.hand[move_hand].buttons = VR_BUTTON_STICK;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.view_switches == 2, "another click switches back (%lu)", input.view_switches);
            frame.hand[move_hand].buttons = 0;
            frame.hand[aim_hand].buttons = VR_BUTTON_STICK;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.view_switches == 2 && (pad.buttons & VR_PAD_RIGHT_THUMB),
                "the aiming hand's click zooms and switches nothing (%lu)", input.view_switches);
            /* in the menus a click switches nothing, nor does one held as they close */
            frame_of(&frame);
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            frame.hand[move_hand].buttons = VR_BUTTON_STICK;
            vr_input_update(&input, &frame, &settings, 1, SECONDS, &pad);
            CHECK(input.view_switches == 2, "not in the menus (%lu)", input.view_switches);
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.view_switches == 2, "nor held as they close (%lu)", input.view_switches);
            /* on foot, or in a seat seen only from it, the click crouches */
            frame_of(&frame);
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            settings.seat_switch = 0;
            frame.hand[move_hand].buttons = VR_BUTTON_STICK;
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(input.view_switches == 2 && (pad.buttons & VR_PAD_LEFT_THUMB),
                "on foot the click crouches (%lu)", input.view_switches);
        }
        return 0;
    }
    CASE("handles") {
        /* a gunner's seat aimed by its handles: the grips hold them, pressing neither the melee nor the flashlight
        (the bindings without the gestures), and the trigger still fires */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 0);
        settings.on_foot = 0;
        settings.handles = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.14f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
        frame.hand[VR_HAND_RIGHT].trigger = 1.0f;
        for (index = 0; index < 3; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_B] == 0 && pad.analog[VR_PAD_WHITE] == 0, "the grips press nothing (%d, %d)",
                pad.analog[VR_PAD_B], pad.analog[VR_PAD_WHITE]);
            CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255, "the trigger fires (%d)", pad.analog[VR_PAD_RIGHT_TRIGGER]);
        }
        /* a hand on a handle fires with its own trigger, the left's too */
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_GRIP;
        frame.hand[VR_HAND_RIGHT].trigger = 0.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 0, "not on it, it does not (%d)", pad.analog[VR_PAD_RIGHT_TRIGGER]);
        settings.turret = 1 << VR_HAND_LEFT;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255 && pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "the left fires (%d %d)",
            pad.analog[VR_PAD_RIGHT_TRIGGER], pad.analog[VR_PAD_LEFT_TRIGGER]);
        settings.turret = 0;
        /* with the gestures, one hand on them by the other: no weapon handed over */
        memset(&input, 0, sizeof(input));
        settings.gestures = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].grip.position[0] = 0.14f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_GRIP;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        frame.hand[VR_HAND_RIGHT].grip.position[0] = 0.6f;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(input.swaps == 0 && !input.left_handed, "no swap (%lu)", input.swaps);
        return 0;
    }
    CASE("seat-secondary") {
        /* in a seat the off trigger is the seat's secondary trigger, held as long as it is pulled, though the
        throw gesture is on; on foot again it takes a grenade and presses nothing */
        memset(&input, 0, sizeof(input));
        settings = settings_of(0, 0.5f, 1);
        settings.throw_gesture = 1;
        settings.on_foot = 0;
        settings.seated = 1;
        frame_of(&frame);
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        for (index = 0; index < 10; index++)
        {
            vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
            CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 255, "held: the secondary trigger (%d)",
                pad.analog[VR_PAD_LEFT_TRIGGER]);
        }
        frame.hand[VR_HAND_RIGHT].trigger = 1.0f;
        frame.hand[VR_HAND_RIGHT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_RIGHT_TRIGGER] == 255 && pad.analog[VR_PAD_LEFT_TRIGGER] == 255,
            "both triggers at once (%d, %d)", pad.analog[VR_PAD_RIGHT_TRIGGER], pad.analog[VR_PAD_LEFT_TRIGGER]);
        frame_of(&frame);
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 0 && input.throws == 0, "let go: released, nothing thrown (%d, %lu)",
            pad.analog[VR_PAD_LEFT_TRIGGER], input.throws);
        settings.seated = 0;
        settings.on_foot = 1;
        frame.hand[VR_HAND_LEFT].trigger = 1.0f;
        frame.hand[VR_HAND_LEFT].buttons = VR_BUTTON_TRIGGER;
        vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
        CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 0, "on foot: a grenade held, nothing pressed (%d)",
            pad.analog[VR_PAD_LEFT_TRIGGER]);
        return 0;
    }
    CASE("seat-closed") {
        /* a trigger closed as a seat takes the player, a fist's, fires nothing there till it opens, on the seat's
        stick or off it; one closed in the seat fires */
        int which, on_stick;

        for (which = 0; which < VR_HAND_COUNT; which++)
        {
            for (on_stick = 0; on_stick < 2; on_stick++)
            {
                memset(&input, 0, sizeof(input));
                settings = settings_of(0, 0.5f, 1);
                settings.physical = settings.throw_gesture = settings.fists = settings.walking = settings.bare_hands = 1;
                frame_of(&frame);
                for (index = 0; index < 5; index++)
                    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                frame.hand[which].trigger = 1.0f;
                frame.hand[which].buttons = VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
                for (index = 0; index < 5; index++)
                    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                settings.on_foot = settings.walking = settings.bare_hands = 0;
                settings.seated = 1;
                settings.sticks = on_stick ? 3 : 0;
                for (index = 0; index < 40; index++)
                {
                    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                    CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 0 && pad.analog[VR_PAD_RIGHT_TRIGGER] == 0,
                        "hand %d, stick %d, frame %d: the seat's gun fires (%d %d)", which, on_stick, index,
                        pad.analog[VR_PAD_LEFT_TRIGGER], pad.analog[VR_PAD_RIGHT_TRIGGER]);
                }
                frame.hand[which].trigger = 0.0f;
                frame.hand[which].buttons = VR_BUTTON_GRIP;
                vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                frame.hand[which].trigger = 1.0f;
                frame.hand[which].buttons = VR_BUTTON_GRIP | VR_BUTTON_TRIGGER;
                for (index = 0; index < 5; index++)
                    vr_input_update(&input, &frame, &settings, 0, SECONDS, &pad);
                CHECK(pad.analog[VR_PAD_LEFT_TRIGGER] == 255 || pad.analog[VR_PAD_RIGHT_TRIGGER] == 255,
                    "hand %d, stick %d: closed again, it fires", which, on_stick);
            }
        }
        return 0;
    }
    fprintf(stderr, "no case %s\n", case_name);
    return 2;
}
