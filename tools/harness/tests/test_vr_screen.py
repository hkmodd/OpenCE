"""A Ghost's hood as its driver's screen (port/linux/game/vr_screen.c): the glass found in the hull, in it and before all
of it, the same on both sides, and its opening."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["fit", "halves", "none", "mesh", "open"]
CONTROLS = {
    "seam-seen-through": (("#define VR_SCREEN_SEAM 0.004f", "#define VR_SCREEN_SEAM 0.0f"), "fit"),
    "no-rim": (("#define VR_SCREEN_INSET (3.0f * VR_SCREEN_DEGREES)", "#define VR_SCREEN_INSET 0.0f"), "fit"),
    "over-the-body": (("if (end > lowest)\n\t\t\tend = lowest;\n", ""), "fit"),
    "behind-the-hood": (("if (there > 0.0f && there < off)", "if (there < 0.0f && there < off)"), "fit"),
    "one-half-looked-at": (("return left < right ? left : right;", "return left < 0.0f ? left : right;"), "halves"),
    "half-a-hood-enough": (("""	if (!(right > 0.0f))
		return 0.0f;
	way[1] = -way[1];
	left = vr_screen_look(hull, way);
	return left < right ? left : right;""", """	way[1] = -way[1];
	left = vr_screen_look(hull, way);
	return left > right ? left : right;"""), "none"),
    "any-size": (("if (end < VR_SCREEN_NARROWEST)\n\t\t\treturn 0;\n", ""), "none"),
    "any-distance": (("#define VR_SCREEN_FAR 1.7f", "#define VR_SCREEN_FAR 17.0f"), "none"),
    "opens-at-once": (("seconds / VR_SCREEN_OPENS", "1.0f"), "open"),
    "time-runs-back": (("if (!(seconds > 0.0f))\n\t\treturn open;\n", ""), "open"),
}


def generated(control=None):
    code = read("port/linux/game/vr_screen.h") + "\n" + read("port/linux/game/vr_screen.c")
    if control:
        code = mutated(code, *CONTROLS[control][0])
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", code, flags=re.M)),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_screen", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("vr_screen", generated(control)), CONTROLS[control][1])
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"
