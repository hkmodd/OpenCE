/* the way each hand's weapon points, as it is drawn, shot and sent, and where its fore-end is for the hands
(vr_weapon_pointing, vr_off_place and vr_render_off_place, port/linux/game/vr_view.c) */
#include "harness.h"
#include <math.h>
#include <string.h>

#define EXPECT(condition) CHECK(condition, "%s", #condition)
#define VR_WEAPON_OFF_AHEAD 0.35f
enum { VR_HAND_LEFT, VR_HAND_RIGHT, VR_HAND_COUNT };
#include "header.inc"
struct vr_hand { struct vr_pose grip, aim; };
struct vr_frame { struct vr_hand hand[VR_HAND_COUNT]; };

struct vr_weapon_fit { boolean off_valid; float forward[3], off[3]; struct vr_trim trim; };
static struct { int main_hand; boolean bare, weapon_in_hand, weapon_left; long unit_index; float aim_pitch; } vr_view;
static struct vr_weapon_fit fits[3];
static long main_weapon = 1, other_weapon = NONE;

static struct vr_weapon_fit *vr_weapon_fit(long weapon) { return weapon == NONE ? NULL : &fits[weapon]; }
static long vr_held_weapon(void) { return main_weapon; }
static long dual_wield_weapon(long unit_index) { return unit_index == 7 ? other_weapon : NONE; }
static boolean energy_sword_stays(long weapon) { return weapon == NONE; }
static void vr_weapon_scaled(float offset[3]) { (void)offset; }
/* (test_vr_solid_view.py's) */
static void vr_solid_turned_to(int hand, float orientation[4]) { (void)hand, (void)orientation; }

#include "under_test.inc"

static struct vr_frame frame;

/* how far a hand's weapon points from that hand: to the right and up, degrees */
static void from_hand(int hand, float *right, float *up)
{
    static float const ahead[3] = {0.0f, 0.0f, -1.0f};
    float pointing[4], way[3];

    vr_weapon_pointing(&frame, hand, pointing);
    vr_rotate(pointing, ahead, way);
    *right = atan2f(way[0], -way[2]) * 57.29578f;
    *up = asinf(way[1]) * 57.29578f;
}

int main(int argc, char **argv)
{
    char const *name = argc > 1 ? argv[1] : "";
    float right, up;
    int main_hand;

    fits[1].trim.yaw = 10.0f;
    fits[1].trim.pitch = 5.0f;
    fits[2].trim.yaw = 3.0f;
    vr_view.unit_index = 7;
    vr_view.weapon_in_hand = TRUE;
    frame.hand[0].aim.orientation[3] = frame.hand[1].aim.orientation[3] = 1.0f;
    for (main_hand = 0; main_hand < VR_HAND_COUNT; main_hand++)
    {
        float side = main_hand == VR_HAND_LEFT ? -1.0f : 1.0f;

        vr_view.main_hand = main_hand;
        vr_view.weapon_left = main_hand == VR_HAND_LEFT;
        other_weapon = NONE;
        vr_view.bare = FALSE;
        if (!strcmp(name, "pointing"))
        {
            vr_view.aim_pitch = 0.0f;
            from_hand(main_hand, &right, &up);
            EXPECT(fabsf(right - side * 10.0f) < 0.01f && fabsf(up - 5.0f) < 0.01f);
            /* an empty hand's is its own, the other's weapon has its own trim, the other way about */
            from_hand(!main_hand, &right, &up);
            EXPECT(right == 0.0f && up == 0.0f);
            other_weapon = 2;
            from_hand(!main_hand, &right, &up);
            EXPECT(fabsf(right + side * 3.0f) < 0.01f && fabsf(up) < 0.01f);
            vr_view.bare = TRUE;
            from_hand(main_hand, &right, &up);
            EXPECT(right == 0.0f && up == 0.0f);
            EXPECT(frame.hand[main_hand].aim.orientation[3] == 1.0f);
        }
        else
        {
            float along[3], place[3], weapon[4], hand[4], to[3], seen[3];

            vr_view.aim_pitch = -0.1f;
            EXPECT(vr_off_place(along) == 1 && vr_render_off_place(place) == 1);
            EXPECT(along[0] == 0.0f && along[2] == -0.35f);
            vr_weapon_pointing(&frame, main_hand, weapon);
            vr_hand_pointing(&frame.hand[main_hand], vr_view.aim_pitch, hand);
            vr_rotate(weapon, along, to);
            vr_rotate(hand, place, seen);
            EXPECT(fabsf(to[0] - seen[0]) < 1e-5f && fabsf(to[1] - seen[1]) < 1e-5f && fabsf(to[2] - seen[2]) < 1e-5f);
            EXPECT(fabsf(place[0]) > 0.05f);
            other_weapon = 2;
            EXPECT(!vr_render_off_place(place) && place[2] == -0.35f);
        }
    }
    return 0;
}
