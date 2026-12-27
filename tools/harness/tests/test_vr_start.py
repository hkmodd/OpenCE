"""The headset asked for (display.vr) that does not start: the player is told why and can try again
(port/linux/src/sdl_platform.c, vr_openxr.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402

CASES = ["starts", "retry", "without", "nobody"]
CONTROLS = {
    "never-tries": (("	vr_failed = 0;\n", ""), "retry"),
    "closed-is-a-try": (("labels, 2, 1) != 0", "labels, 2, 1) > 0"), "without"),
    "behind-the-game": (("	if (fullscreen)\n		platform_window_set_fullscreen(FALSE);\n", ""), "retry"),
    "left-in-a-window": (("	if (fullscreen)\n		platform_window_set_fullscreen(TRUE);\n", ""), "without"),
    "asks-nobody": (('config_boolean("debug.hidden_window")', "0"), "nobody"),
    "asks-a-timed-run": (('config_real("debug.exit_after") > 0.0', "0"), "nobody"),
}


def generated(control=None):
    vr, platform = read("port/linux/src/vr_openxr.c"), read("port/linux/src/sdl_platform.c")
    code = "\n".join((function(vr, "vr_failure"), function(vr, "vr_try_again"), function(platform, "platform_vr_failed")))
    return (("under_test.inc", mutated(code, *CONTROLS[control][0]) if control else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_start", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("vr_start", generated(control)), CONTROLS[control][1])
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"
