"""The energy sword's blade in a headset's hand (port/linux/src/vr_blade.c): a stroke, a touch, one wound a pass."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["strokes", "touches", "wrist", "lost", "pass", "whole", "many", "heard", "across"]
CONTROLS = {
    "no-thrust": ("return slash > thrust ? slash : thrust;", "return thrust > 1 ? thrust : slash;", "strokes"),
    "both-ways": ("thrust = vr_blade_share(ahead,", "thrust = vr_blade_share(fabsf(ahead),", "strokes"),
    "any-touch": ("#define VR_BLADE_TOUCH 2.0f", "#define VR_BLADE_TOUCH 0.2f", "touches"),
    "walks-in": ("#define VR_BLADE_PUSH 1.2f", "#define VR_BLADE_PUSH 0.6f", "touches"),
    "the-wrist": ("#define VR_BLADE_WRIST 0.35f", "#define VR_BLADE_WRIST 1.0f", "wrist"),
    "any-leap": ("#define VR_BLADE_MOST 15.0f", "#define VR_BLADE_MOST 1000.0f", "lost"),
    "each-frame": ("wound->dealt = cut;", "", "pass"),
    "never-over": ("#define VR_BLADE_APART 0.15f", "#define VR_BLADE_APART 5.0f", "pass"),
    "in-parts": ("(whole || more < VR_BLADE_STEP)", "(more < VR_BLADE_STEP)", "whole"),
    "one-body": ("place = index;", "place = 0;", "many"),
    "one-frame": ("blade->heard += (speed - blade->heard) *", "blade->heard += 0.01f * (speed - blade->heard) *", "heard"),
    "any-way": ("#define VR_BLADE_ALONG 0.587f", "#define VR_BLADE_ALONG 1.1f", "across"),
    "anywhere": ("#define VR_BLADE_MEETS 0.4f", "#define VR_BLADE_MEETS 4.0f", "across"),
    "endless": ("on = on < 0.0f ? 0.0f : on > 1.0f ? 1.0f : on;", "", "across"),
    "behind-too": ("if (along < 0.0f || along > 1.0f)", "if (0)", "across"),
}


def generated(fault=None):
    code = read("port/linux/include/vr_blade.h") + "\n" + \
        read("port/linux/src/vr_blade.c").replace("\r\n", "\n").replace('#include "vr_blade.h"', "")
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_blade", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_blade", generated((old, new))), case)
    assert status == CHECK_FAILED, output
