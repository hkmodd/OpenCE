"""The HUD's pieces on the helmet's visor (port/linux/src/vr_visor.c): where each is, and that they stay apart."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["faces", "edges", "apart", "size"]
CONTROLS = {
    "not-facing": (("piece->right[2] = -facing * piece->ahead[2];", "piece->right[2] = 0.0f;"), "faces"),
    "upside-down": (("piece->up[1] = piece->right[2] * piece->ahead[0] - piece->right[0] * piece->ahead[2];",
                     "piece->up[1] = piece->right[0] * piece->ahead[2] - piece->right[2] * piece->ahead[0];"), "faces"),
    "sides-swapped": (("float side = (float)(column - 1)", "float side = (float)(1 - column)"), "edges"),
    "flat": (("#define VR_VISOR_TILT 7.0f", "#define VR_VISOR_TILT 0.0f"), "edges"),
    "square": (("#define VR_VISOR_ROUND 0.9f", "#define VR_VISOR_ROUND 1.0f"), "edges"),
    "columns-meet": (("\tif (visor->units < inner)\n\t\tvisor->units = inner;\n", ""), "apart"),
    "off-the-image": (("#define VR_VISOR_MARGIN 1.25f", "#define VR_VISOR_MARGIN 1.0f"), "apart"),
    "size-ignored": (("VR_VISOR_UNITS / (size * VR_VISOR_LARGER)", "VR_VISOR_UNITS / VR_VISOR_LARGER"), "size"),
}


def generated(control=None):
    code = read("port/linux/include/vr_visor.h") + "\n" + read("port/linux/src/vr_visor.c")
    if control:
        code = mutated(code, *CONTROLS[control][0])
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", code, flags=re.M)),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_visor", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("vr_visor", generated(control)), CONTROLS[control][1])
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"
