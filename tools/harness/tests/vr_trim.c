/* how each weapon sits in the hand (port/linux/src/vr_trim.c): its text read and written, whatever is in it, and set by
   the hands: the weapon goes with the free hand and stays where that leaves it */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

#define EXPECT(condition) CHECK(condition, "%s", #condition)

static int left;
static float main_place[3] = {0.1f, 1.3f, -0.3f}, main_aim[4], free_place[3] = {-0.1f, 1.35f, -0.5f}, free_turn[4];
static float pitch = -0.0873f;
static struct vr_trim_hand hand;
static struct vr_trim trim;
static char const *named = "assault rifle";
static float seconds;
static int on = 1;

static void turned(float yaw, float up, float out[4])
{
    float across[4] = {0.0f, sinf(yaw * 0.5f), 0.0f, cosf(yaw * 0.5f)}, over[4] = {sinf(up * 0.5f), 0.0f, 0.0f, cosf(up * 0.5f)};

    vr_quaternion_multiply(across, over, out);
}

static int step(int grip, int trigger, int able)
{
    struct vr_trim_frame frame;

    frame.main_place = main_place;
    frame.main_aim = main_aim;
    frame.free_place = free_place;
    frame.free_turn = free_turn;
    frame.left = left;
    frame.grip = grip;
    frame.trigger = trigger;
    frame.pitch = pitch;
    frame.weapon = named;
    frame.seconds = seconds;
    frame.on = on;
    return vr_trim_hands(&hand, &frame, able, &trim);
}

/* the weapon as it is drawn: the way it points, and where its handle is */
static void weapon(float way[3], float place[3])
{
    static float const ahead[3] = {0.0f, 0.0f, -1.0f};
    float aim[4], up[4] = {sinf(pitch * 0.5f), 0.0f, 0.0f, cosf(pitch * 0.5f)}, lies[4], offset[3];
    int axis;

    memcpy(aim, main_aim, sizeof(aim));
    vr_trim_turn(&trim, left, aim);
    vr_quaternion_multiply(aim, up, lies);
    vr_rotate(lies, ahead, way);
    vr_trim_offset(&trim, left, offset);
    vr_rotate(lies, offset, place);
    for (axis = 0; axis < 3; axis++)
        place[axis] += main_place[axis];
}

/* a place as the free hand has it */
static void in_free(float const place[3], float out[3])
{
    float inverse[4] = {-free_turn[0], -free_turn[1], -free_turn[2], free_turn[3]}, away[3];
    int axis;

    for (axis = 0; axis < 3; axis++)
        away[axis] = place[axis] - free_place[axis];
    vr_rotate(inverse, away, out);
}

static float apart(float const a[3], float const b[3])
{
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    char text[VR_TRIM_TEXT], small[24];
    float way[3], place[3], was_way[3], was_place[3];
    int index;

    if (!strncmp(case_name, "left-", 5))
    {
        left = 1;
        case_name += 5;
    }
    turned(0.4f, 0.2f, main_aim);
    turned(-0.3f, 0.5f, free_turn);
    if (!strcmp(case_name, "reads"))
    {
        EXPECT(!vr_trim_read("pistol:-3,0,1.5,0,0;Assault Rifle: 0, 1.25 ,0,-1,2;", "assault rifle", &trim));
        EXPECT(trim.yaw == 1.25f && trim.up == -1.0f && trim.right == 2.0f && trim.pitch == 0.0f && trim.ahead == 0.0f);
        EXPECT(!vr_trim_read("pistol:-3,0,1.5,0,0", "PISTOL", &trim) && trim.pitch == -3.0f && trim.ahead == 1.5f);
        EXPECT(!vr_trim_read("pistol:-3,0,1.5,0,0", "plasma pistol", &trim) && trim.pitch == 0.0f && trim.ahead == 0.0f);
        EXPECT(!vr_trim_read("", "pistol", &trim) && !vr_trim_read(" ;; ", "pistol", &trim));
        /* (as far as it may go) */
        EXPECT(!vr_trim_read("pistol:90,-90,500,-500,1e9", "pistol", &trim));
        EXPECT(trim.pitch == 15.0f && trim.yaw == -15.0f && trim.ahead == 10.0f && trim.up == -10.0f && trim.right == 10.0f);
    }
    else if (!strcmp(case_name, "bad"))
    {
        /* each alone is left out and counted, the good one after it is read */
        static char const *const items[] = {"pistol", "pistol:", ":1,2,3,4,5", "pistol:1,2,3,4", "pistol:1,2,3,4,5,6", "pistol:1,2,x,4,5",
            "pistol:nan,0,0,0,0", "pistol:0,inf,0,0,0", "pistol:1 2,3,4,5", "pistol:1,2,3,4,5x", "pistol:,,,,",
            "a_name_far_longer_than_any_weapon_of_this_game_has_ever_had_in_its_tag:1,2,3,4,5"};

        for (index = 0; index < (int)(sizeof(items) / sizeof(items[0])); index++)
        {
            strcpy(text, items[index]);
            CHECK(vr_trim_read(text, "pistol", &trim) == 1 && trim.pitch == 0.0f && trim.right == 0.0f, "%s", text);
            strcat(text, ";pistol:1,2,3,4,5");
            CHECK(vr_trim_read(text, "pistol", &trim) == 1 && trim.right == 5.0f, "%s", text);
        }
    }
    else if (!strcmp(case_name, "writes"))
    {
        struct vr_trim read;

        memset(&trim, 0, sizeof(trim));
        trim.pitch = -2.26f;
        trim.right = 0.5f;
        EXPECT(vr_trim_write("", "assault rifle", &trim, text, sizeof(text)) && !strcmp(text, "assault_rifle:-2.3,0.0,0.0,0.0,0.5"));
        EXPECT(vr_trim_write("junk;pistol:1,2,3,4,5;assault_rifle:9,9,9,9,9", "assault rifle", &trim, text, sizeof(text)));
        EXPECT(!strcmp(text, "pistol:1.0,2.0,3.0,4.0,5.0;assault_rifle:-2.3,0.0,0.0,0.0,0.5"));
        EXPECT(!vr_trim_read(text, "assault rifle", &read) && fabsf(read.pitch + 2.3f) < 1e-5f && read.right == 0.5f);
        /* (none is not written) */
        memset(&trim, 0, sizeof(trim));
        EXPECT(vr_trim_write(text, "pistol", &trim, text + 1000, 1000) && !strncmp(text + 1000, "assault", 7) && !strchr(text + 1000, ';'));
        EXPECT(!vr_trim_write("pistol:1,2,3,4,5", "needler", &(struct vr_trim){1, 1, 1, 1, 1}, small, sizeof(small)) && !small[0]);
    }
    else if (!strcmp(case_name, "none"))
    {
        /* a weapon with none is as the hand has it, to the bit */
        float aim[4], offset[3];

        memcpy(aim, main_aim, sizeof(aim));
        vr_trim_turn(&trim, left, aim);
        vr_trim_offset(&trim, left, offset);
        EXPECT(!memcmp(aim, main_aim, sizeof(aim)) && offset[0] == 0.0f && offset[1] == 0.0f && offset[2] == 0.0f);
        /* the right hand's right is the left's left */
        trim.yaw = 5.0f;
        trim.right = 2.0f;
        turned(0.0f, 0.0f, main_aim);
        pitch = 0.0f;
        weapon(way, place);
        EXPECT((left ? -way[0] : way[0]) > 0.08f && way[1] == 0.0f);
        EXPECT((left ? -1.0f : 1.0f) * (place[0] - main_place[0]) > 0.019f);
    }
    else if (!strcmp(case_name, "hands"))
    {
        float before[4], moved[3] = {0.01f, 0.015f, -0.02f};

        EXPECT(!step(0, 0, 1));
        weapon(was_way, was_place);
        EXPECT(step(1, 0, 1) == VR_TRIM_TAKEN);
        EXPECT(!step(1, 0, 1));
        weapon(way, place);
        EXPECT(apart(way, was_way) < 1e-4f && apart(place, was_place) < 1e-4f);
        /* moved: the weapon as far, and no way else */
        for (index = 0; index < 3; index++)
            free_place[index] += moved[index];
        EXPECT(!step(1, 0, 1));
        weapon(way, place);
        for (index = 0; index < 3; index++)
            EXPECT(fabsf(place[index] - was_place[index] - moved[index]) < 1e-4f);
        EXPECT(apart(way, was_way) < 1e-4f);
        /* turned 4 degrees to the left about itself: the weapon too, about the free hand */
        in_free(place, was_place);
        memcpy(before, free_turn, sizeof(before));
        turned(0.07f, 0.0f, main_aim);
        vr_quaternion_multiply(main_aim, before, free_turn);
        turned(0.4f, 0.2f, main_aim);
        EXPECT(!step(1, 0, 1));
        weapon(way, place);
        EXPECT(fabsf(atan2f(-way[0], -way[2]) - atan2f(-was_way[0], -was_way[2]) - 0.07f) < 0.002f);
        EXPECT(fabsf(asinf(way[1]) - asinf(was_way[1])) < 0.002f);
        in_free(place, way);
        EXPECT(apart(way, was_place) < 0.0005f);
        /* let go: it stays, wherever that hand goes, and the main one takes it along */
        EXPECT(step(0, 0, 1) == VR_TRIM_KEPT);
        free_place[0] += 0.3f;
        weapon(was_way, was_place);
        EXPECT(!step(0, 0, 1));
        weapon(way, place);
        EXPECT(!memcmp(way, was_way, sizeof(way)) && !memcmp(place, was_place, sizeof(place)));
        /* taken again elsewhere: from where it is */
        EXPECT(step(1, 0, 1) == VR_TRIM_TAKEN && !step(1, 0, 1));
        weapon(way, place);
        EXPECT(apart(way, was_way) < 1e-4f && apart(place, was_place) < 1e-4f);
        /* and no further than it may */
        free_place[2] -= 2.0f;
        EXPECT(!step(1, 0, 1));
        EXPECT(fabsf(trim.ahead) <= 10.0f && fabsf(trim.up) <= 10.0f && fabsf(trim.right) <= 10.0f);
        EXPECT(trim.ahead > 5.0f);
    }
    else if (!strcmp(case_name, "buttons"))
    {
        /* what is held as it begins is not for it */
        EXPECT(!step(1, 1, 1) && !step(1, 1, 1) && !hand.holds);
        EXPECT(!step(0, 0, 1));
        EXPECT(step(1, 0, 1) == VR_TRIM_TAKEN);
        free_place[1] += 0.03f;
        EXPECT(!step(1, 0, 1) && trim.up > 1.0f);
        /* the trigger with the grip: as it was made, and the hand has let go of it */
        EXPECT(step(1, 1, 1) == VR_TRIM_RESET && trim.up == 0.0f && trim.pitch == 0.0f);
        free_place[1] += 0.03f;
        EXPECT(!step(1, 0, 1) && trim.up == 0.0f && !step(0, 0, 1));
        /* the weapon gone from the hand: kept as it was, once */
        EXPECT(step(1, 0, 1) == VR_TRIM_TAKEN);
        EXPECT(step(1, 0, 0) == VR_TRIM_KEPT && !step(1, 0, 0) && !step(1, 0, 1));
        EXPECT(!step(0, 0, 1) && step(0, 1, 1) == VR_TRIM_DONE && !step(0, 1, 1));
    }
    else if (!strcmp(case_name, "changed"))
    {
        /* another weapon in the hand while the grip holds the rifle's: the rifle's is kept, the pistol's is its own */
        struct vr_trim rifle, pistol = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f};

        EXPECT(!step(0, 0, 1) && step(1, 0, 1) == VR_TRIM_TAKEN);
        free_place[1] += 0.03f;
        EXPECT(!step(1, 0, 1) && trim.up > 1.0f);
        rifle = trim;
        trim = pistol;
        named = "pistol";
        free_place[1] += 0.02f;
        EXPECT(step(1, 0, 1) == VR_TRIM_KEPT && !strcmp(hand.name, "assault rifle"));
        EXPECT(!memcmp(&hand.has, &rifle, sizeof(rifle)) && !memcmp(&trim, &pistol, sizeof(pistol)));
        /* (and the grip still held takes nothing: a new one does) */
        free_place[1] += 0.02f;
        EXPECT(!step(1, 0, 1) && !hand.holds && !memcmp(&trim, &pistol, sizeof(pistol)));
        EXPECT(!step(0, 0, 1) && step(1, 0, 1) == VR_TRIM_TAKEN && !strcmp(hand.name, "pistol"));
        EXPECT(step(1, 1, 1) == VR_TRIM_RESET && !strcmp(hand.name, "pistol") && hand.has.up == 0.0f);
        /* (let go of as it is changed: the next grip is new) */
        EXPECT(!step(0, 0, 1) && step(1, 0, 1) == VR_TRIM_TAKEN);
        named = "assault rifle";
        EXPECT(step(0, 0, 1) == VR_TRIM_KEPT && !strcmp(hand.name, "pistol") && step(1, 0, 1) == VR_TRIM_TAKEN);
    }
    else if (!strcmp(case_name, "gone"))
    {
        /* the weapon lost while it is held, with no trim to look at: what it had is still there to be written */
        struct vr_trim rifle;

        EXPECT(!step(0, 0, 1) && step(1, 0, 1) == VR_TRIM_TAKEN);
        free_place[1] += 0.03f;
        EXPECT(!step(1, 0, 1));
        rifle = trim;
        memset(&trim, 0x7f, sizeof(trim));
        named = "";
        EXPECT(step(1, 0, 0) == VR_TRIM_KEPT && !strcmp(hand.name, "assault rifle"));
        EXPECT(!memcmp(&hand.has, &rifle, sizeof(rifle)) && !step(1, 0, 0));
        /* (taken, not moved yet, and lost: as it was) */
        named = "needler";
        memset(&trim, 0, sizeof(trim));
        trim.yaw = 4.0f;
        EXPECT(!step(0, 0, 1) && step(1, 0, 1) == VR_TRIM_TAKEN && step(1, 0, 0) == VR_TRIM_KEPT && hand.has.yaw == 4.0f);
    }
    else if (!strcmp(case_name, "idle"))
    {
        /* half a minute unused ends it, with a weapon it can take or none */
        int able;

        for (able = 0; able < 2; able++)
        {
            seconds = 1.0f;
            for (index = 0; index < 30; index++)
                EXPECT(!step(0, 0, able));
            /* (paused, it waits) */
            seconds = 0.0f;
            for (index = 0; index < 100; index++)
                EXPECT(!step(0, 0, able));
            seconds = 1.0f;
            EXPECT(step(0, 0, able) == VR_TRIM_DONE && !step(0, 0, able));
            on = 0;
            EXPECT(!step(0, 0, 0) && hand.idle == 0.0f);
            on = 1;
        }
        /* what it cannot take is not a use of it, what it takes is */
        for (index = 0; index < 30; index++)
            EXPECT(!step(1, 0, 0));
        EXPECT(step(1, 0, 0) == VR_TRIM_DONE);
        EXPECT(!step(0, 0, 1) && step(1, 0, 1) == VR_TRIM_TAKEN);
        for (index = 0; index < 100; index++)
            EXPECT(!step(1, 0, 1));
        EXPECT(step(0, 0, 1) == VR_TRIM_KEPT);
    }
    else if (!strcmp(case_name, "place"))
    {
        /* the fore-end from the hand's pointing is where the weapon as it lies has it */
        static float const fore[3] = {0.02f, -0.03f, -0.35f};
        float up[4] = {sinf(pitch * 0.5f), 0.0f, 0.0f, cosf(pitch * 0.5f)}, aim[4], pointing[4];

        memcpy(place, fore, sizeof(place));
        vr_trim_place(&trim, left, pitch, place);
        EXPECT(!memcmp(place, fore, sizeof(place)));
        trim.pitch = 15.0f;
        trim.yaw = -12.0f;
        vr_trim_place(&trim, left, pitch, place);
        vr_quaternion_multiply(main_aim, up, pointing);
        vr_rotate(pointing, place, way);
        memcpy(aim, main_aim, sizeof(aim));
        vr_trim_turn(&trim, left, aim);
        vr_quaternion_multiply(aim, up, pointing);
        vr_rotate(pointing, fore, was_place);
        EXPECT(apart(way, was_place) < 1e-5f && apart(place, fore) > 0.09f);
    }
    return 0;
}
