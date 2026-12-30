"""A blow felt in the headset's player's hand on its side of the head (port/linux/game/vr_view.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    view = read("port/linux/game/vr_view.c").replace("\r\n", "\n")
    code = "\n".join(re.findall(r"^#define VR_STRUCK_\w+ .*$", view, re.M) + [function(view, "vr_struck_hands")])
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", ["side", "ahead"])
def test_case(case):
    status, output = run(build("vr_struck", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("fault, case", [
    (("aside < 0.0f ? VR_HAND_LEFT : VR_HAND_RIGHT", "aside > 0.0f ? VR_HAND_LEFT : VR_HAND_RIGHT"), "side"),
    (("0.5f + (real)fabs(aside) * 0.6f", "0.8f"), "side"),
    (("if (fabs(aside) < VR_STRUCK_ASIDE)", "if (0)"), "ahead"),
    (("strength[VR_HAND_LEFT] = strength[VR_HAND_RIGHT] = 0.0f;", ""), "ahead"),
])
def test_negative_control(fault, case):
    status, output = run(build("vr_struck", generated(fault)), case)
    assert status == CHECK_FAILED, output
