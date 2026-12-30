"""A map's own seat seen from it (port/linux/game/vr_view.c): where the eyes stay, and what aims its driver's gun."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402

CONTROLS = {
    "at-once": ("return tick - settling->still >= VR_SEAT_EYE_STILL ||", "return 1 ||", "jumps"),
    "as-it-enters": ("entering || ", "", "jumps"),
    "moving": ("\t\tsettling->from = *place;\n\t\tsettling->still = tick;\n", "\t\tsettling->from = *place;\n", "blended"),
    "for-ever": (" || tick - settling->sat >= VR_SEAT_EYE_MOST", "", "never-still"),
    "no-breath": ("#define VR_SEAT_EYE_MOVED 0.01f", "#define VR_SEAT_EYE_MOVED 0.0f", "never-still"),
    "any-driver": ("TEST_FLAG(seat_flags, _unit_seat_gunner_bit) && ", "", "driver-aims"),
    "unarmed": ("return armed && ", "return ", "driver-aims"),
    "never-steers": (" && fabs(stick) < VR_DRIVE_STICK", "", "driver-aims"),
    "one-way": ("fabs(stick) < VR_DRIVE_STICK", "stick < VR_DRIVE_STICK", "driver-aims"),
    "no-wheel": ("!hands_steer && ", "", "driver-aims"),
}


def generated(fault=None):
    source = read("port/linux/game/vr_view.c").replace("\r\n", "\n")
    code = re.search(r"^struct vr_seat_settling\n\{.*?^\};\n", source, flags=re.M | re.S).group(0)
    code += "\n".join(re.findall(r"^#define VR_(?:SEAT_EYE|DRIVE_STICK).*$", source, flags=re.M)) + "\n"
    code += "\n".join(function(source, name) for name in ("vr_seat_settles", "vr_driver_aims"))
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", ["jumps", "blended", "never-still", "driver-aims"])
def test_case(case):
    status, output = run(build("vr_seat_settles", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_seat_settles", generated((old, new))), case)
    assert status == CHECK_FAILED, output
