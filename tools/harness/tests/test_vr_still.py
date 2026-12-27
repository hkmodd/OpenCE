"""The headset's edges held still while the game moves the view (port/linux/src/vr_still.c): the two pictures' turns, and
the clear field."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["late", "starts", "stops", "hitch", "field"]
CONTROLS = {
    "one-picture": (("still->newest = still->held ? !still->newest : 0;", "still->newest = 0;"), "late"),
    "drifts": (("still->age - VR_STILL_PERIOD : 0.0f", "0.02f : 0.0f"), "late"),
    "fades-out": (("still->age / VR_STILL_PERIOD :", "1.0f - still->age / VR_STILL_PERIOD :"), "late"),
    "starts-empty": (("still->held = still->held ? 2 : 1;", "still->held = 2;"), "starts"),
    "keeps-the-other-place": (("if (cut || ", "if ("), "stops"),
    "never-rests": ((" || !(amount > 0.0f)", ""), "stops"),
    "hitch-counted": (("still->age < 2.0f * VR_STILL_PERIOD", "1"), "hitch"),
    "away-from-the-turn": (("middle[0] = -(float)sin(side);", "middle[0] = (float)sin(side);"), "field"),
    "any-turn": (("turn = turn > -1.0f ? turn < 1.0f ? turn : 1.0f : -1.0f;", ""), "field"),
}


def generated(control=None):
    code = read("port/linux/include/vr_still.h") + "\n" + read("port/linux/src/vr_still.c")
    if control:
        code = mutated(code, *CONTROLS[control][0])
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", code, flags=re.M)),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_still", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("vr_still", generated(control)), CONTROLS[control][1])
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"
