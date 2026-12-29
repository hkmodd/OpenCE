"""A hand's fingers from what its controller feels (port/linux/src/vr_fingers.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["touch", "open", "near", "curl", "unfelt"]
CONTROLS = {
    "one-place": ("on[place] = felt->thumb_touch[place] > 0;", "on[place] = felt->thumb_touch[0] > 0;", "touch"),
    "unshared": ("on[place] ? 1.0f / (float)places : 0.0f", "on[place] ? 1.0f : 0.0f", "touch"),
    "lifted-unseen": ("felt->index_touch == 0 || felt->index_near == 0", "0", "touch"),
    "open-hand-curled": ("		rests = VR_INDEX_ALONG;\n", "", "open"),
    "gripped-hand-open": ("hand->squeeze < VR_GRIP_OPEN", "1", "open"),
    "thumb-down-open": ("thumb_felt && !places &&", "thumb_felt &&", "open"),
    "near-unfelt": ("felt->thumb_near > 0 ? VR_THUMB_NEAR : 0.0f", "0.0f", "near"),
    "curl-ignored": ("(VR_INDEX_RESTS - VR_INDEX_ALONG) * felt->index_curl", "0.0f", "curl"),
    "slide-ignored": ("rests += VR_INDEX_DRAWN * felt->index_slide;", ";", "curl"),
    "press-ignored": ("(hand->buttons & VR_BUTTON_UPPER) != 0", "0", "unfelt"),
    "pull-ignored": (" || hand->trigger > 0.0f;", ";", "unfelt"),
}


def generated(fault=None):
    code = "\n".join(read(name).replace("\r\n", "\n") for name in (
        "port/linux/include/vr_math.h", "port/linux/include/halo_vr.h", "port/linux/include/vr_fingers.h",
        "port/linux/src/vr_fingers.c"))
    code = re.sub(r'^#include ".*"$', "", code, flags=re.M)
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_fingers", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_fingers", generated((old, new))), case)
    assert status == CHECK_FAILED, output
