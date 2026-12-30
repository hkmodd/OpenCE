/* a hand out of sight for a moment (port/linux/src/vr_keep.c) */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

#define FRAME (1.0f / 90.0f)

static struct vr_keep keep;
static struct vr_frame frame;
static struct vr_hand *right = &frame.hand[VR_HAND_RIGHT], *left = &frame.hand[VR_HAND_LEFT];

static void place(float out[3], float x, float y, float z) { out[0] = x, out[1] = y, out[2] = z; }

static int at(float const p[3], float x, float y, float z)
{
    return fabsf(p[0] - x) < 0.001f && fabsf(p[1] - y) < 0.001f && fabsf(p[2] - z) < 0.001f;
}

/* a turn about the upright, radians to the left */
static void yawed(float turn, float out[4])
{
    out[0] = out[2] = 0;
    out[1] = sinf(turn / 2);
    out[3] = cosf(turn / 2);
}

/* both hands seen, the right one's aim 10 cm ahead of its grip and turned 0.3 from it */
static void seen(void)
{
    int hand;

    memset(&frame, 0, sizeof(frame));
    frame.focused = 1;
    place(frame.head.position, 1, 0, 2);
    frame.head.orientation[3] = 1;
    for (hand = 0; hand < VR_HAND_COUNT; hand++)
    {
        struct vr_hand *state = &frame.hand[hand];

        state->tracked = 1;
        place(state->grip.position, hand ? 1.2f : 0.8f, -0.4f, 1.8f);
        place(state->aim.position, hand ? 1.2f : 0.8f, -0.4f, 1.7f);
        yawed(0, state->grip.orientation);
        yawed(0.3f, state->aim.orientation);
    }
    vr_hands_keep(&keep, &frame, FRAME);
}

/* a frame the runtime has no place for it: what it last gave stands but for what the controller feels */
static void unseen(struct vr_hand *hand)
{
    hand->tracked = hand->guessed = 0;
    vr_hands_keep(&keep, &frame, FRAME);
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    float ahead[3];
    static float const forward[3] = { 0, 0, -1 };
    int n;

    seen();
    CHECK(right->tracked && !right->kept && !right->guessed && at(right->grip.position, 1.2f, -0.4f, 1.8f), "seen, as it is");
    CASE("beside")
    {
        place(frame.head.position, 1.5f, -0.1f, 1);
        yawed(1.0f, frame.head.orientation);
        unseen(right);
        CHECK(right->tracked && right->guessed && right->kept, "kept, and said to be");
        CHECK(at(right->grip.position, 1.7f, -0.5f, 0.8f), "it goes with the head, not round with it (%f %f %f)",
            right->grip.position[0], right->grip.position[1], right->grip.position[2]);
        CHECK(at(right->aim.position, 1.7f, -0.5f, 0.7f), "and its aim");
        CHECK(left->tracked && !left->kept && at(left->grip.position, 0.8f, -0.4f, 1.8f), "the other as it is seen");
        right->tracked = 1, right->guessed = 0;
        place(right->grip.position, 1.3f, 0, 0.9f);
        vr_hands_keep(&keep, &frame, FRAME);
        CHECK(!right->kept && at(right->grip.position, 1.3f, 0, 0.9f), "seen again, where it is");
    }
    CASE("turned")
    {
        /* the controller still feels its turn: a quarter to the left */
        yawed(1.5707963f, right->grip.orientation);
        unseen(right);
        CHECK(at(right->grip.position, 1.2f, -0.4f, 1.8f), "in its place");
        CHECK(at(right->aim.position, 1.1f, -0.4f, 1.8f), "the aim goes round the grip (%f %f %f)", right->aim.position[0],
            right->aim.position[1], right->aim.position[2]);
        vr_rotate(right->aim.orientation, forward, ahead);
        CHECK(at(ahead, -sinf(1.8707963f), 0, -cosf(1.8707963f)), "and turns with it (%f %f %f)", ahead[0], ahead[1], ahead[2]);
    }
    CASE("ends")
    {
        for (n = 0; n < 170; n++)
            unseen(right);
        CHECK(right->kept, "for a moment");
        right->tracked = 1;
        vr_hands_keep(&keep, &frame, FRAME);
        for (n = 0; n < 170; n++)
            unseen(right);
        CHECK(right->kept, "and as long again, once it was seen");
        for (n = 0; n < 20; n++)
            unseen(right);
        CHECK(!right->tracked && !right->kept, "then it is laid down");
        unseen(right);
        CHECK(!right->tracked, "and stays so");
    }
    CASE("other")
    {
        memset(&keep, 0, sizeof(keep));
        unseen(right);
        CHECK(!right->tracked && !right->kept, "a controller never seen is nowhere");
        CHECK(left->tracked, "the other is seen");
    }
    CASE("moved")
    {
        frame.recentres++;
        unseen(right);
        CHECK(!right->tracked, "the room's middle moved: its place is not known");
        seen();
        frame.focused = 0;
        unseen(right);
        CHECK(!right->tracked, "the headset off");
        frame.focused = 1;
        unseen(right);
        CHECK(!right->tracked, "and on again: it may be anywhere");
    }
    return 0;
}
