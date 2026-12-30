"""The armour's display on the wrist: when it is looked at (port/linux/src/vr_wrist.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CONTROLS = {
    "at-once": ("#define VR_WRIST_WAITS 0.12f", "#define VR_WRIST_WAITS 0.0f", "read"),
    "goes-at-the-edge": ("#define VR_WRIST_TURNED_STAYS 0.45f", "#define VR_WRIST_TURNED_STAYS 0.72f", "read"),
    "comes-at-the-edge": ("#define VR_WRIST_GAZE 0.86f", "#define VR_WRIST_GAZE 0.72f", "not"),
    "any-turn": ("#define VR_WRIST_TURNED 0.72f", "#define VR_WRIST_TURNED 0.45f", "not"),
    "any-distance": ("now->distance < VR_WRIST_FAR", "1", "not"),
    "swings-add-up": (": 0.0f;\n	wrist->looked", ": wrist->held;\n	wrist->looked", "not"),
    "lingers": ("!now->on || ", "", "off"),
}


def generated(fault=None):
    code = read("port/linux/src/vr_wrist.c").replace("\r\n", "\n").replace(
        '#include "vr_wrist.h"', read("port/linux/include/vr_wrist.h"))
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", ["read", "not", "off", "clock"])
def test_case(case):
    status, output = run(build("vr_wrist", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_wrist", generated((old, new))), case)
    assert status == CHECK_FAILED, output
