"""A tank's driver in a headset (port/linux/game/vr_tank.c): the eyes high enough to see over the hull, and the gun, not the
game's aim, along the arm."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = read("port/linux/game/vr_tank.c").replace("\r\n", "\n")
    header = read("port/linux/game/vr_tank.h").replace("\r\n", "\n")
    if fault:
        code = mutated(code, *fault)
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", header + "\n" + code, flags=re.M)),)


@pytest.mark.parametrize("case", ["raise", "gun"])
def test_case(case):
    status, output = run(build("vr_tank", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("fault,case", [
    (("#define VR_TANK_UNDER (7.0f", "#define VR_TANK_UNDER (1.0f"), "raise"),
    (("\t\tif (!shut)\n\t\t\treturn raise;\n\t}\n\treturn 0.0f;", "\t\tif (!shut)\n\t\t\treturn raise;\n\t}\n\treturn VR_TANK_MOST;"), "raise"),
    (("eye[2] = raise;", "eye[2] = 0.0f;"), "raise"),
    (("#define VR_TANK_LOOKS 12", "#define VR_TANK_LOOKS 1"), "gun"),
    (("#define VR_TANK_GAIN 0.7f", "#define VR_TANK_GAIN 1.4f"), "gun"),
    (("vr_tank_wrap(wanted[0] - points[0])", "(points[0] - wanted[0])"), "gun"),
])
def test_negative_control(fault, case):
    status, output = run(build("vr_tank", generated(fault)), case)
    assert status == CHECK_FAILED, output
