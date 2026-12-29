/* a long weapon's stock at the shoulder (port/linux/src/vr_stock.c): the hands' tremor is left out of its aim there, a
   turn is not late, it stays by the hands, and away from the shoulder it is the hands' alone. "follow" is a
   filter: a recorded player's frames on its standard input (tools/vr_trace.py reads them), the weapon's way out */
#include "harness.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "under_test.inc"

#define EXPECT(condition) CHECK(condition, "%s", #condition)
#define PERIOD (1.0f / 90.0f)
#define DEGREES 57.29578f

static struct vr_stock stock;
static struct vr_frame frame;
static int left_handed;
static float way[3], hands[3];

static float angle(float const a[3], float const b[3])
{
    float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0];

    return atan2f(sqrtf(x * x + y * y + z * z), a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) * DEGREES;
}

/* aims `yaw` to the left and `pitch` up (radians) about the head, the body turning with it: the hand on the handle
   `low` under the head, both hands off their places by `tremble` (metres) */
static int aim(float yaw, float pitch, float low, float tremble_main, float tremble_off)
{
    int main_hand = left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT, off_hand = !main_hand, axis, told;
    float side = left_handed ? -0.07f : 0.07f;
    float forward[3], right[3], off[3];

    forward[0] = -sinf(yaw) * cosf(pitch);
    forward[1] = sinf(pitch);
    forward[2] = -cosf(yaw) * cosf(pitch);
    right[0] = cosf(yaw);
    right[1] = 0.0f;
    right[2] = -sinf(yaw);
    frame.index++;
    frame.display_period = PERIOD;
    frame.controllers = 1;
    memset(frame.head.orientation, 0, sizeof(frame.head.orientation));
    frame.head.orientation[1] = sinf(yaw * 0.5f);
    frame.head.orientation[3] = cosf(yaw * 0.5f);
    for (axis = 0; axis < 3; axis++)
    {
        float up = axis == 1 ? 1.0f : 0.0f;

        frame.head.position[axis] = up * 1.7f;
        frame.hand[main_hand].grip.position[axis] =
            frame.head.position[axis] + forward[axis] * 0.10f + right[axis] * (side + tremble_main) - up * low;
        frame.hand[off_hand].grip.position[axis] = frame.head.position[axis] + forward[axis] * 0.36f +
            right[axis] * (side + tremble_off) - up * low;
    }
    frame.hand[0].tracked = frame.hand[1].tracked = 1;
    told = vr_stock_update(&stock, &frame, left_handed, 1, off);
    for (axis = 0; axis < 3; axis++)
    {
        way[axis] = off[axis] - frame.hand[main_hand].grip.position[axis];
        hands[axis] = frame.hand[off_hand].grip.position[axis] - frame.hand[main_hand].grip.position[axis];
    }
    return told;
}

/* two seconds still at the shoulder (`low` under the eyes) with a tremor of 9 Hz: how far it turns the weapon and the
   hands (degrees, the most) */
static void tremble(float low, float *weapon, float *raw)
{
    float still[3];
    int index;

    *weapon = *raw = 0.0f;
    for (index = 0; index < 270; index++)
    {
        float time = index * PERIOD;

        aim(0.3f, 0.0f, low, 0.0006f * sinf(time * 56.5f), 0.0006f * sinf(time * 47.0f + 1.0f));
        if (index < 90)
            continue;
        still[0] = -sinf(0.3f);
        still[1] = 0.0f;
        still[2] = -cosf(0.3f);
        *weapon = fmaxf(*weapon, angle(way, still));
        *raw = fmaxf(*raw, angle(hands, still));
    }
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    float weapon, raw, most = 0.0f, off[3];
    int index, told = 0;

    if (!strncmp(case_name, "left-", 5))
    {
        left_handed = 1;
        case_name += 5;
    }
    if (!strcmp(case_name, "steadies"))
    {
        tremble(0.20f, &weapon, &raw);
        printf("the hands %.3f degrees, the weapon %.3f\n", raw, weapon);
        EXPECT(raw > 0.2f);
        EXPECT(weapon < raw * 0.45f);
        EXPECT(stock.settled);
    }
    else if (!strcmp(case_name, "away"))
    {
        /* held at the hip: the hands' own, to the bit */
        for (index = 0; index < 90; index++)
        {
            EXPECT(!aim(0.3f, 0.0f, 0.62f, 0.001f * (index % 3), 0.0f));
            EXPECT(!memcmp(way, hands, sizeof(way)));
        }
        EXPECT(!stock.settled);
    }
    else if (!strcmp(case_name, "turns"))
    {
        /* 120 degrees a second, from rest: 5 ms late at most once it goes, and there when it stops */
        for (index = 0; index < 90; index++)
            aim(0.0f, 0.0f, 0.20f, 0.0f, 0.0f);
        for (index = 1; index <= 67; index++)
        {
            aim(index * PERIOD * 120.0f / DEGREES, 0.0f, 0.20f, 0.0f, 0.0f);
            if (index > 15)
                most = fmaxf(most, angle(way, hands));
        }
        printf("%.3f degrees behind at 120 a second\n", most);
        EXPECT(most < 120.0f * 0.005f);
        for (index = 0; index < 30; index++)
            aim(67 * PERIOD * 120.0f / DEGREES, 0.0f, 0.20f, 0.0f, 0.0f);
        EXPECT(angle(way, hands) < 0.1f);
    }
    else if (!strcmp(case_name, "bounded"))
    {
        /* whatever the hands do, and the head: no more than 2 degrees off them */
        for (index = 0; index < 900; index++)
        {
            float moves = index < 720 ? 1.0f : 0.0f;

            aim(moves * 0.8f * sinf(index * 0.11f), moves * 0.5f * sinf(index * 0.07f), 0.20f,
                moves * 0.03f * sinf(index * 0.9f), 0.0f);
            /* (and a head that the tracking throws 40 cm aside for a frame) */
            if (index % 90 == 89)
            {
                frame.index++;
                frame.head.position[0] += 0.4f;
                vr_stock_update(&stock, &frame, left_handed, 1, off);
                for (told = 0; told < 3; told++)
                    way[told] = off[told] - frame.hand[left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT].grip.position[told];
            }
            most = fmaxf(most, angle(way, hands));
        }
        printf("%.3f degrees off the hands at the most\n", most);
        EXPECT(most > 0.1f && most < 2.01f);
    }
    else if (!strcmp(case_name, "blends"))
    {
        /* raised from the hip to the shoulder and lowered, trembling: no frame turns it by more than its hands do and
           a little, and it says so once each way */
        float before[3], hands_before[3];

        for (index = 0; index < 540; index++)
        {
            float up = index < 180 ? index / 180.0f : index < 360 ? 1.0f : 1.0f - (index - 360) / 180.0f;

            memcpy(before, way, sizeof(before));
            memcpy(hands_before, hands, sizeof(hands_before));
            told += aim(0.3f, 0.0f, 0.62f - 0.42f * up, 0.0006f * sinf(index * 0.63f), 0.0f);
            if (index)
                most = fmaxf(most, angle(before, way) - angle(hands_before, hands));
        }
        printf("%.3f degrees a frame more than the hands\n", most);
        EXPECT(most < 0.15f);
        EXPECT(told == 2 && !stock.settled);
        EXPECT(!memcmp(way, hands, sizeof(way)));
    }
    else if (!strcmp(case_name, "glance"))
    {
        /* the head turned aside by 40 degrees in a quarter of a second, the weapon held still: it stays */
        float still[3];

        for (index = 0; index < 60; index++)
            aim(0.0f, 0.0f, 0.20f, 0.0f, 0.0f);
        memcpy(still, hands, sizeof(still));
        for (index = 0; index < 45; index++)
        {
            float turned = 0.7f * (index < 22 ? index / 22.0f : 1.0f);

            frame.index++;
            frame.head.orientation[1] = sinf(turned * 0.5f);
            frame.head.orientation[3] = cosf(turned * 0.5f);
            /* (the eyes go round the neck) */
            frame.head.position[0] = -0.08f * sinf(turned);
            frame.head.position[2] = 0.08f - 0.08f * cosf(turned);
            vr_stock_update(&stock, &frame, left_handed, 1, off);
            for (told = 0; told < 3; told++)
                way[told] = off[told] - frame.hand[left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT].grip.position[told];
            most = fmaxf(most, angle(way, still));
        }
        printf("%.3f degrees by the glance\n", most);
        EXPECT(most < 0.05f);
    }
    else if (!strcmp(case_name, "lost"))
    {
        /* a hand unseen, or off the weapon: its own place, and the next settling begins anew */
        for (index = 0; index < 60; index++)
            aim(0.0f, 0.0f, 0.20f, 0.001f * (index & 1), 0.0f);
        EXPECT(stock.settled);
        frame.index++;
        frame.hand[0].tracked = 0;
        EXPECT(vr_stock_update(&stock, &frame, left_handed, 1, off) && !stock.settled);
        EXPECT(!memcmp(off, frame.hand[left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT].grip.position, sizeof(off)));
        aim(1.0f, 0.0f, 0.20f, 0.0f, 0.0f);
        EXPECT(angle(way, hands) < 0.01f);
        EXPECT(stock.share <= PERIOD / 0.15f + 1e-6f);
        EXPECT(!vr_stock_update(&stock, &frame, left_handed, 0, off) && !stock.valid);
    }
    else
    {
        /* a recorded player: each line a frame (the time since the last, the head's pose, the two hands' places), and
           the way the weapon lies then */
        float period;

        while (scanf("%f %f %f %f %f %f %f %f %f %f %f %f %f %f", &period, &frame.head.position[0], &frame.head.position[1],
            &frame.head.position[2], &frame.head.orientation[0], &frame.head.orientation[1], &frame.head.orientation[2],
            &frame.head.orientation[3], &frame.hand[0].grip.position[0], &frame.hand[0].grip.position[1],
            &frame.hand[0].grip.position[2], &frame.hand[1].grip.position[0], &frame.hand[1].grip.position[1],
            &frame.hand[1].grip.position[2]) == 14)
        {
            frame.index += period > 0.0f ? 1 : 2;
            frame.display_period = period;
            frame.hand[0].tracked = frame.hand[1].tracked = 1;
            vr_stock_update(&stock, &frame, 0, 1, off);
            printf("%.6f %.6f %.6f %.3f\n", off[0], off[1], off[2], stock.share);
        }
    }
    return 0;
}
