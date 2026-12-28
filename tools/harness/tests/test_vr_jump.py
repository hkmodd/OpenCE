"""A real jump told from its push, and what is none (port/linux/src/vr_jump.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["jumps", "crouched", "dip", "slouch", "again", "crouch", "cover", "toes", "jog", "run", "tracking", "first", "nod"]
CONTROLS = {
    "no-top": ("over + speed * speed / VR_JUMP_GRAVITY2", "over", "crouched"),
    "no-dip": ("dip = !running && top >", "dip = 0 && top >", "dip"),
    "no-rest": ("over < 0.0f && over > -VR_JUMP_SLOUCH ? over : 0.0f", "0.0f", "slouch"),
    "landing-jumps": ("dip = !running && top > jump->rest + VR_JUMP_DIP && !jump->jumped &&", "dip = top > jump->rest + VR_JUMP_DIP &&", "jumps"),
    "once": ("		jump->jumped = 0;\n", "", "again"),
    "dip-over-too-soon": (" && speed < VR_JUMP_CALM", "", "jumps"),
    "any-dip": ("jump->lowest > jump->rest - VR_JUMP_DIP_MOST", "1", "cover"),
    "low-flight": ("#define VR_JUMP_FLIGHT 0.12f", "#define VR_JUMP_FLIGHT 0.02f", "crouch"),
    "believes-tracking": ("#define VR_JUMP_TRACKING 4.0f", "#define VR_JUMP_TRACKING 1000.0f", "tracking"),
    "run-dips": ("dip = !running && top", "dip = top", "run"),
    "at-once": ("jump->followed_seconds < VR_JUMP_FOLLOWED || ", "", "first"),
    "no-neck": ("position[1] + turned[1] + VR_JUMP_NECK_UNDER", "position[1]", "nod"),
}


def generated(fault=None):
    code = read("port/linux/include/vr_math.h") + "\n" + read("port/linux/include/vr_jump.h")
    code += "\n" + read("port/linux/src/vr_jump.c").replace('#include "vr_jump.h"', "").replace('#include "vr_math.h"', "")
    code += "\n" + read("port/linux/game/vr_math.c").replace('#include "vr_math.h"', "")
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_jump", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_jump", generated((old, new))), case)
    assert status == CHECK_FAILED, output
