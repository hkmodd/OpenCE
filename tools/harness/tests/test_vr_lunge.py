"""The energy sword's lunge (port/linux/src/vr_lunge.c): the trigger and a stroke, how it goes, what stops it."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402

CASES = ["asked", "press", "again", "choice", "goes", "edge", "held", "back"]
CONTROLS = {
    "no-trigger": ("trigger >= VR_LUNGE_TRIGGER ? 0.0f", "1 ? 0.0f", "asked"),
    "no-stroke": ("cut >= VR_LUNGE_STROKE && speed >= VR_LUNGE_ARM ? 0.0f", "1 ? 0.0f", "asked"),
    "at-once-only": ("#define VR_LUNGE_TOGETHER 0.2f", "#define VR_LUNGE_TOGETHER 0.0f", "asked"),
    "any-time": ("#define VR_LUNGE_TOGETHER 0.2f", "#define VR_LUNGE_TOGETHER 0.9f", "asked"),
    "the-wrist": ("&& speed >= VR_LUNGE_ARM", "", "asked"),
    "puts-out-at-once": ("press->waits = VR_LUNGE_WAITS;", "press->waits = 0.001f;", "press"),
    "puts-out-after-a-hold": ("|| press->pressed > VR_LUNGE_TAP", "", "press"),
    "puts-out-what-it-lit": ("press->tap = out && press->still", "press->tap = press->still", "press"),
    "puts-out-in-a-fight": ("if (busy || ", "if (", "press"),
    "puts-out-after-a-stroke": ("press->still > VR_LUNGE_STILL;", "1;", "press"),
    "puts-out-as-it-strikes": ("!(press->still > 0.0f) || ", "", "press"),
    "lights-as-it-is-taken": ("press->held = press->lit = 1;", "", "press"),
    "on-and-on": ("hand->spent = 1;", "", "again"),
    "anyone": ("look < VR_LUNGE_LOOK ||", "", "choice"),
    "behind": ("|| blade < VR_LUNGE_BLADE", "", "choice"),
    "at-arm": ("away < VR_LUNGE_NEAR ||", "", "choice"),
    "no-brakes": ("speed = speed < brakes ? speed : brakes;", "speed = brakes < 0.0f ? brakes : speed;", "goes"),
    "at-once": ("lunge->speed + VR_LUNGE_QUICKENS * VR_LUNGE_TICK", "VR_LUNGE_SPEED", "goes"),
    "half-off": ("- physics->width, 0.0f)", ", 0.0f)", "edge"),
    "no-floor": ("if (!collision_test_vector(", "if (0 && !collision_test_vector(", "edge"),
    "through": ("lunge->held >= VR_LUNGE_HELD_TICKS ||", "", "held"),
    "for-ever": ("|| lunge->seconds > VR_LUNGE_LONGEST", "", "held"),
    "a-slash": ("-ahead < VR_LUNGE_BACK_STRAIGHT * speed ||", "", "back"),
    "no-start": ("if (speed < VR_LUNGE_REST)", "hand->spent = speed < VR_LUNGE_REST ? 0 : hand->spent; if (1)", "back"),
    "springs": ("|| along > -VR_LUNGE_BACK", "", "back"),
}


def generated(fault=None):
    code = read("port/linux/include/vr_lunge.h") + "\n" + \
        read("port/linux/src/vr_lunge.c").replace("\r\n", "\n").replace('#include "vr_lunge.h"', "")
    floor = function(read("port/linux/game/vr_sword.c").replace("\r\n", "\n"), "vr_sword_floor")
    files = {"under_test.inc": code, "floor.inc": floor}
    if fault:
        name = "under_test.inc" if fault[0] in code else "floor.inc"
        files[name] = mutated(files[name], *fault)
    return tuple(files.items())


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_lunge", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_lunge", generated((old, new))), case)
    assert status == CHECK_FAILED, output


def test_no_view_turned():
    """The lunge asks the game's movement for a velocity, and touches no facing, no aim and no camera."""
    source = read("port/linux/game/vr_sword.c").replace("\r\n", "\n")
    body = source[source.index("void vr_sword_biped_prepare("):]
    body = body[:body.index("\n}\n")]
    assert "physics->movement_desired.i = " in body
    for turned in ("physics->forward.i = ", "physics->aiming", "desired_facing", "vr_view", "camera"):
        assert turned not in body, turned
