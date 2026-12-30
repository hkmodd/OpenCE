/* what a body thrown by a fist does (port/linux/game/vr_punch.c) */
#include "harness.h"
typedef float real;
#define VR_PUNCH_BOWLS 4.0f
#define VR_PUNCH_PASSES 0.6f
#define VR_PUNCH_BOWLED 9.0f
#define VR_PUNCH_CRASH 6.0f
#define VR_PUNCH_CRASHED 6.0f
#include "under_test.inc"
int main(void)
{
    real passed;

    CHECK(vr_punch_bowls(3.0f, &passed) == 0 && passed == 0, "a body that rolls bowls no one over");
    CHECK(vr_punch_bowls(12.0f, &passed) > 1 && passed > 0.5f && passed < 1, "one in the air does, with a part of its speed");
    CHECK(vr_punch_crashes(12.0f, 9.0f) == 0, "the ground's rub is no wall");
    CHECK(vr_punch_crashes(9.0f, 12.0f) == 0, "nor a fall that gains");
    CHECK(vr_punch_crashes(12.0f, 1.0f) > 1, "a wall is");
    return 0;
}
