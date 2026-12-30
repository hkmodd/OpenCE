"""A Ghost's two sticks in the headset's player's hands (port/linux/game/vr_ghost.c): the aiming hand's turn moves the
sight, which stays in the world, and the moving hand's push is straight where it nearly is."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["take", "points", "goes", "rests", "jumped", "straight", "sight", "bounds", "stops"]
CONTROLS = {
    "taken-upright-only": (("memcpy(state->thumb, thumb, sizeof(state->thumb));\n\t\tmemcpy(state->wrist, square, "
                            "sizeof(state->wrist));\n\t}\n\t/* twisted",
                            "state->thumb[2] = 1.0f;\n\t\tstate->wrist[1] = -1.0f;\n\t}\n\t/* twisted"), "take"),
    "twist-mirrored": (("now[0] = turned[2] - turned[1];", "now[0] = -turned[2] - turned[1];"), "points"),
    "tilt-mirrored": (("now[0] = turned[2] - turned[1];", "now[0] = turned[2] + turned[1];"), "points"),
    "lift-mirrored": (("now[1] = turned[0];", "now[1] = -turned[0];"), "points"),
    "no-pointing": (("(now[axis] - before[axis]) * VR_GHOST_GAIN + ", ""), "points"),
    "goes-from-the-middle": (("((float)fabs(away) - VR_GHOST_RING) / (VR_GHOST_FULL - VR_GHOST_RING)",
                              "(float)fabs(away) / VR_GHOST_FULL"), "points"),
    "never-goes": ((" + vr_ghost_going(away) * speeds[axis] * seconds", ""), "goes"),
    "goes-one-way": (("away < 0.0f ? -part : part", "part"), "goes"),
    "never-rests": (("#define VR_GHOST_REST 3.0f", "#define VR_GHOST_REST 3000.0f"), "rests"),
    "rests-as-it-goes": (("if (fabs(away) > VR_GHOST_RING)\n\t\t\tstate->going = 1;\n\t\telse\n",
                          "state->going = fabs(away) > VR_GHOST_RING;\n"), "rests"),
    "jump-moves": (("if (jumped)", "if (0)"), "jumped"),
    "jump-stops": (("state->middle[axis] -= before[axis];", "state->middle[axis] = 0.0f;"), "jumped"),
    "not-straight": (("(float)fabs(off) - VR_GHOST_STRAIGHT) / (quarter * 0.5f - VR_GHOST_STRAIGHT)",
                      "(float)fabs(off)) / (quarter * 0.5f)"), "straight"),
    "only-straight": (("push[0] = length * (float)sin(nearest + off);\n\tpush[1] = length * (float)cos(nearest + off);",
                       "push[0] = length * (float)sin(nearest);\n\tpush[1] = length * (float)cos(nearest);"), "straight"),
    "sight-carried": (("vr_ghost_wrap(aim->yaw + moved[0] - yaw)", "moved[0]"), "sight"),
    "sight-shaken": (("aim->pitch = vr_ghost_pin(aim->pitch + moved[1]", "aim->pitch = vr_ghost_pin(pitch + moved[1]"), "sight"),
    "sight-unwrapped": (("return (float)atan2(sin(angle), cos(angle));", "return angle;"), "sight"),
    "sight-ahead": (("-VR_GHOST_AHEAD, VR_GHOST_AHEAD", "-3.0f, 3.0f"), "bounds"),
    "guns-anywhere": (("aim->level - VR_GHOST_LOWEST, aim->level + VR_GHOST_HIGHEST", "-1.5f, 1.5f"), "bounds"),
    "slope-forgotten": (("(1.0f - (float)exp(-seconds / VR_GHOST_EASE))", "0.0f"), "bounds"),
    "let-go-comes-back": (("vr_ghost_wrap(aim->yaw + moved[0] - yaw)",
                           "(moved[0] != 0.0f ? vr_ghost_wrap(aim->yaw + moved[0] - yaw) : 0.0f)"), "stops"),
}


def generated(control=None):
    code = read("port/linux/game/vr_ghost.h") + "\n" + read("port/linux/game/vr_ghost.c")
    if control:
        code = mutated(code, *CONTROLS[control][0])
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", code, flags=re.M)),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_ghost", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("vr_ghost", generated(control)), CONTROLS[control][1])
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"
