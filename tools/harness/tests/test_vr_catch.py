"""A live grenade caught by a hand and thrown back (port/linux/src/vr_catch.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CONTROLS = {
    "fist": ("|| own->closed > VR_CATCH_EARLY", "", "early"),
    "exact": ("#define VR_CATCH_EARLY 0.25f", "#define VR_CATCH_EARLY 0.0f", "early"),
    "busy": ("!now->free ||", "", "early"),
    "open": ("!now->closed || own->closed", "own->closed", "catch"),
    "thrown-as-it-went-off": ("if (now->gone)", "if (0)", "gone"),
    "caught-again": ("own->spent = now->closed && !now->toggle;", "own->spent = 0;", "gone"),
    "toggle-opens": ("now->toggle ? now->pressed : !now->closed", "!now->closed", "toggle"),
}


def generated(fault=None):
    code = read("port/linux/src/vr_catch.c").replace("\r\n", "\n").replace(
        '#include "vr_catch.h"', "enum { VR_HAND_LEFT, VR_HAND_RIGHT, VR_HAND_COUNT };\n" + read("port/linux/include/vr_catch.h").replace(
            '#include "halo_vr.h"', ""))
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", ["catch", "early", "gone", "toggle"])
def test_case(case):
    status, output = run(build("vr_catch", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_catch", generated((old, new))), case)
    assert status == CHECK_FAILED, output
