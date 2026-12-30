"""The run by the arms' swing (port/linux/src/vr_run.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["arm", "sprint", "pace", "both", "stick", "stop"]
CONTROLS = {
    "one-pace": ("VR_RUN_SLOWEST + (VR_RUN_FASTEST - VR_RUN_SLOWEST) * pace", "VR_RUN_FASTEST", "pace"),
    "any-time": ("half >= VR_RUN_HALF_LEAST && half <= VR_RUN_HALF_MOST", "1", "pace"),
    "sprint-refused": ("#define VR_RUN_HALF_LEAST 0.14f", "#define VR_RUN_HALF_LEAST 0.18f", "pace"),
    "any-way": ("(run->way == VR_RUN_BOTH ? VR_RUN_WAY_BOTH : VR_RUN_WAY_ONE)", "VR_RUN_SLACK", "both"),
    "never-ends": ("run->turned_seconds > VR_RUN_STILL *", "0 > VR_RUN_STILL *", "arm"),
    "any-stick": ("&& run->ahead && run->swings", "&& run->swings", "stick"),
    "no-hold": ("push > (run->ahead ? VR_RUN_PUSH_ON : VR_RUN_PUSH)", "push > VR_RUN_PUSH", "stick"),
    "at-once": ("if (run->going < VR_RUN_WARMS)", "if (0)", "sprint"),
    "leaps": ("#define VR_RUN_SPRINT_COMES 2.5f", "#define VR_RUN_SPRINT_COMES 0.4f", "sprint"),
    "keeps": ("run->going = run->running ? run->going + seconds : 0.0f;", "run->going += seconds;", "sprint"),
    "no-ease": ("run->scale += wanted > run->scale ? step : -step;", "run->scale = wanted;", "stop"),
    "no-stop": ("run->direction = run->swings = run->running = 0;", "run->direction = 0;", "stop"),
}


def generated(fault=None):
    code = read("port/linux/include/vr_run.h") + "\n" + read("port/linux/src/vr_run.c").replace('#include "vr_run.h"', "")
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_run", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_run", generated((old, new))), case)
    assert status == CHECK_FAILED, output
