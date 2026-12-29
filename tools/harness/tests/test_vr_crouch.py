"""The crouch of a player's knees, and whose crouch lowers the eyes (port/linux/src/vr_crouch.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["up", "stays", "half", "fair", "nod", "tracking", "share"]
CONTROLS = {
    "late": ("#define VR_CROUCH_LEAD 0.25f", "#define VR_CROUCH_LEAD 0.0f", "up"),
    "any-shift": ("#define VR_CROUCH_LEAD 0.25f", "#define VR_CROUCH_LEAD 0.6f", "stays"),
    "no-hysteresis": ("#define VR_CROUCH_BACK 0.05f", "#define VR_CROUCH_BACK 0.0f", "stays"),
    "peeks": ("under > depth &&", "under > VR_CROUCH_DEPTH &&", "fair"),
    "flickers": (" && crouch->rising < VR_CROUCH_STILL", "", "up"),
    "stays-up": ("crouch->rising < VR_CROUCH_STILL", "crouch->rising < -9.0f", "half"),
    "shallow": ("#define VR_CROUCH_DEPTH 0.30f", "#define VR_CROUCH_DEPTH 0.2f", "nod"),
    "believes-tracking": ("#define VR_CROUCH_TRACKING 4.0f", "#define VR_CROUCH_TRACKING 1000.0f", "tracking"),
    "all-the-units": ("wanted = eyes->by_head ? 0.0f : 1.0f;", "wanted = 1.0f;", "share"),
    "none-of-it": ("wanted = eyes->by_head ? 0.0f : 1.0f;", "wanted = 0.0f;", "share"),
    "not-expected": ("head ? VR_CROUCH_EXPECTED :", "head ? 0.0f :", "share"),
    "ceiling-forgets": ("(!head && crouch <= 0.0f &&", "(!head &&", "share"),
    "jumps": ("crouch <= 0.0f || fabsf(wanted - eyes->share) <= step", "1", "share"),
}


def generated(fault=None):
    code = read("port/linux/include/vr_crouch.h") + "\n" + read("port/linux/src/vr_crouch.c").replace(
        '#include "vr_crouch.h"', "")
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_crouch", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_crouch", generated((old, new))), case)
    assert status == CHECK_FAILED, output
