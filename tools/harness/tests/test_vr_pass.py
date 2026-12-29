"""The weapon in hand as it passes from one hand to the other (port/linux/src/vr_pass.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["fore", "handle", "moves", "other"]
CONTROLS = {
    "jumps": ("		pass->ease = VR_PASS_EASE;", "		pass->ease = 0.0f;", "fore"),
    "jumps-to-the-handle": ("		pass->ease = VR_PASS_EASE;", "		pass->ease = 0.0f;", "handle"),
    "points-as-the-hand": ("vr_quaternion_multiply(inverse, pass->aim, pass->turn);", "pass->turn[0] = pass->turn[1] = pass->turn[2] = 0.0f; pass->turn[3] = 1.0f;", "fore"),
    "this-frames-hand": ("float const *was = pass->places[frame->hand];", "float const *was = hand;", "moves"),
    "forgets-the-palm": ("pass->grip[axis] + frame->moved[axis] - was[axis]", "pass->grip[axis] - was[axis]", "handle"),
    "never-settles": ("pass->ease = pass->ease > frame->seconds ?", "pass->ease = 1 ? pass->ease : pass->ease > frame->seconds ?", "handle"),
    "any-weapon": ("pass->weapon == frame->weapon && frame->weapon &&", "frame->weapon &&", "other"),
}


def generated(fault=None):
    header = read("port/linux/include/vr_math.h") + "\n" + read("port/linux/include/vr_pass.h")
    code = read("port/linux/game/vr_math.c") + "\n" + read("port/linux/src/vr_pass.c")
    for name in ("vr_math", "vr_pass"):
        code = code.replace(f'#include "{name}.h"', "")
    return (("under_test.inc", header + "\n" + (mutated(code, *fault) if fault else code)),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_pass", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_pass", generated((old, new))), case)
    assert status == CHECK_FAILED, output
