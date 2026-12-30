"""Where a weapon's barrel, grip and fore-end are, a map's own that lacks them too (port/linux/src/vr_weapon_places.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["marker", "no-marker", "astray", "no-hands", "nothing-drawn", "other-hand", "not-finite"]
CONTROLS = {
    "not-of-length-one": ("found->along[axis] / length", "found->along[axis] / (length * 0.5f)", "marker"),
    "any-way": ("!(found->along[2] < -VR_PLACES_MARKER_AHEAD * length) ||", "", "no-marker"),
    "far-from-it": ("if (found->drawn && !(found->marker_away < VR_PLACES_MARKER_NEAR))\n\t\treturn 0;", "", "astray"),
    "behind-the-hand": ("> -VR_PLACES_MARKER_BEHIND", "> -10.0f", "astray"),
    "any-distance": ("!(vr_places_length(found->marker) < VR_PLACES_MARKER_MOST)", "0", "astray"),
    "a-far-palm": ("vr_places_length(found->palm) < VR_PLACES_PALM_MOST &&", "", "nothing-drawn"),
    "a-palm-off-it": ("(!found->drawn || found->palm_away < VR_PLACES_PALM_NEAR)", "1", "no-hands"),
    "the-usual-grip": ("found->drawn && vr_finite(found->end, 3) ? found->end[axis] : usual[axis]", "usual[axis]", "no-hands"),
    "a-marker-at-the-hip": ("return found->drawn || found->marker[2] < -VR_PLACES_MARKER_ALONE;", "return 1;", "nothing-drawn"),
    "a-hand-in-the-air": ("found->off_away < VR_PLACES_OFF_NEAR", "1", "other-hand"),
    "an-arm-too-long": ("vr_places_length(places->off) < VR_PLACES_OFF_MOST &&", "", "other-hand"),
    "any-palm-number": ("vr_places_length(found->palm) < VR_PLACES_PALM_MOST", "!(vr_places_length(found->palm) >= VR_PLACES_PALM_MOST)", "not-finite"),
    "any-end-number": ("found->drawn && vr_finite(found->end, 3) ?", "found->drawn ?", "not-finite"),
    "any-front-number": ("found->drawn && vr_finite(found->front, 3) ?", "found->drawn ?", "not-finite"),
}


def generated(fault=None):
    header = read("port/linux/include/vr_math.h") + "\n" + read("port/linux/include/vr_weapon_places.h")
    code = read("port/linux/game/vr_math.c") + "\n" + read("port/linux/src/vr_weapon_places.c")
    for name in ("vr_math", "vr_weapon_places"):
        code = code.replace(f'#include "{name}.h"', "")
    return (("under_test.inc", header + "\n" + (mutated(code, *fault) if fault else code)),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_weapon_places", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_weapon_places", generated((old, new))), case)
    assert status == CHECK_FAILED, output
