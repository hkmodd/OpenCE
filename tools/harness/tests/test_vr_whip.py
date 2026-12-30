"""The whip that reloads a weapon in its own hand (port/linux/src/vr_whip.c), by strokes of a player's own hand."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["whips", "others", "rates", "lost", "arms"]
CONTROLS = {
    "never-stops": ("down <= whip->fastest * VR_WHIP_STOP", "down <= whip->fastest * -1.5f", "whips"),
    "too-hard": ("#define VR_WHIP_SPEED 10.47f", "#define VR_WHIP_SPEED 25.0f", "whips"),
    "a-shorter-stop": ("#define VR_WHIP_SNAP 0.055f", "#define VR_WHIP_SNAP 0.012f", "whips"),
    "any-arm": ("vr_whip_arm(whip) <= VR_WHIP_ARM", "1", "others"),
    "slow-stop": ("whip->since <= (eager ? VR_WHIP_EAGER_SNAP : VR_WHIP_SNAP)", "whip->since <= VR_WHIP_EAGER_SNAP", "rates"),
    "slower-stop": ("#define VR_WHIP_EAGER_SNAP 0.095f", "#define VR_WHIP_EAGER_SNAP 0.5f", "rates"),
    "weak": ("whip->fastest >= most && whip->fastest_all >= most_all", "most > 0.0f && most_all > 0.0f", "rates"),
    "not-eager": ("most = eager ? VR_WHIP_EAGER : VR_WHIP_SPEED;", "most = VR_WHIP_SPEED * 1.6f;", "whips"),
    "remembered": ("	memset(whip, 0, sizeof(*whip));\n	whip->wait = wait;", "	whip->wait = wait;", "lost"),
    "together": ("-left_up * right_up", "fabsf(left_up * right_up)", "arms"),
}


def generated(fault=None):
    code = "\n".join(read(path) for path in (
        "port/linux/include/vr_math.h", "port/linux/include/vr_whip.h", "port/linux/game/vr_math.c"))
    whip = read("port/linux/src/vr_whip.c")
    code += "\n" + (mutated(whip, *fault) if fault else whip)
    for header in ("vr_math.h", "vr_whip.h"):
        code = code.replace(f'#include "{header}"', "")
    return (("under_test.inc", code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_whip", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_whip", generated((old, new))), case)
    assert status == CHECK_FAILED, output
