/* a hand's fingers from what its controller feels (port/linux/src/vr_fingers.c) */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

static struct vr_hand hand;
static struct vr_fingers_felt felt;

/* a Touch controller that feels no finger on it (no proximity) */
static void touch(void)
{
    int place;

    memset(&hand, 0, sizeof(hand));
    vr_fingers_unfelt(&felt);
    felt.index_touch = 0;
    for (place = 0; place < VR_THUMB_PLACES; place++)
        felt.thumb_touch[place] = 0;
}

static float over(void)
{
    return hand.thumb_over[0] + hand.thumb_over[1] + hand.thumb_over[2] + hand.thumb_over[3];
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    float along, flat;
    int place;

    CASE("touch") {
        touch();
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.index == 0.0f && hand.index_off == 1.0f && hand.thumb == 0.0f && over() == 0.0f, "all off it");
        for (place = 0; place < VR_THUMB_PLACES; place++)
        {
            touch();
            felt.thumb_touch[place] = 1;
            vr_fingers_pose(&hand, &felt);
            CHECK(hand.thumb == 0.75f && hand.thumb_over[place] == 1.0f && over() == 1.0f, "the thumb at place %d", place);
        }
        felt.thumb_touch[VR_THUMB_LOWER] = 1;
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.thumb_over[VR_THUMB_LOWER] == 0.5f && hand.thumb_over[VR_THUMB_REST] == 0.5f, "between two");
        /* the index rests, and goes on with the pull */
        felt.index_touch = 1;
        vr_fingers_pose(&hand, &felt);
        flat = hand.index;
        CHECK(flat > 0.2f && flat < 0.4f && hand.index_off == 0.0f, "on the trigger (%f)", flat);
        hand.trigger = 0.5f;
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.index > flat + 0.2f, "pulling (%f)", hand.index);
        hand.trigger = 1.0f;
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.index == 1.0f, "pulled");
    } else CASE("open") {
        /* felt on the trigger with the hand let go: nearly straight; not with the thumb down, nor the grip held */
        touch();
        felt.index_touch = 1;
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.index < 0.15f && hand.index_off == 0.0f, "an open hand (%f, %f)", hand.index, hand.index_off);
        hand.squeeze = 1.0f;
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.index > 0.25f, "the grip held (%f)", hand.index);
        hand.squeeze = 0.0f;
        felt.thumb_touch[VR_THUMB_STICK] = 1;
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.index > 0.25f, "the thumb on the stick (%f)", hand.index);
    } else CASE("near") {
        touch();
        felt.index_near = felt.thumb_near = 1;
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.index > 0.0f && hand.index < 0.2f && hand.index_off > 0.0f && hand.index_off < 1.0f && hand.thumb > 0.0f &&
            hand.thumb < 0.6f && over() == 0.0f, "hovering (%f, %f, %f)", hand.index, hand.index_off, hand.thumb);
        felt.index_near = felt.thumb_near = 0;
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.index == 0.0f && hand.index_off == 1.0f && hand.thumb == 0.0f, "away");
    } else CASE("curl") {
        /* a trigger that feels how the finger lies */
        touch();
        felt.index_touch = felt.index_near = 1;
        felt.index_curl = felt.index_slide = 0.0f;
        vr_fingers_pose(&hand, &felt);
        along = hand.index;
        felt.index_curl = 1.0f;
        vr_fingers_pose(&hand, &felt);
        flat = hand.index;
        felt.index_slide = 1.0f;
        vr_fingers_pose(&hand, &felt);
        CHECK(along < flat - 0.1f && flat < hand.index - 0.05f, "along, flat, drawn back (%f, %f, %f)", along, flat, hand.index);
    } else CASE("unfelt") {
        /* a controller that feels nothing: at rest, the thumb with the grip, but where a press says it is */
        memset(&hand, 0, sizeof(hand));
        vr_fingers_unfelt(&felt);
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.index == 0.3f && hand.index_off == 0.0f && hand.thumb == 0.4f && over() == 0.0f, "at rest (%f, %f)",
            hand.index, hand.thumb);
        hand.squeeze = 1.0f;
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.thumb == 1.0f, "a fist");
        hand.buttons = VR_BUTTON_UPPER;
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.thumb_over[VR_THUMB_UPPER] == 1.0f, "on the button it presses");
        hand.buttons = 0;
        hand.stick[1] = -1.0f;
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.thumb_over[VR_THUMB_STICK] == 1.0f, "on the stick it pushes");
        hand.stick[1] = 0.0f;
        /* pulled, though a sensor says it is off it */
        felt.index_touch = 0;
        hand.trigger = 0.4f;
        vr_fingers_pose(&hand, &felt);
        CHECK(hand.index > 0.5f && hand.index_off == 0.0f, "it pulls (%f)", hand.index);
    } else return 2;
    return 0;
}
