"""A mounted gun in its gunner's hands (port/linux/game/vr_turret.c): taken by its handles with the grips, turned and
tipped with them one to one, and the view going round after it."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["take", "turn", "endless", "tip", "join", "keep", "let-go", "jumped", "toggle"]
CONTROLS = {
    "taken-by-resting": (("int press = state->pressed && !turret->hand[hand].pressed;", "int press = 1;"), "take"),
    "press-kept": (("turret->hand[hand].wanted - seconds : 0.0f", "turret->hand[hand].wanted : 0.0f"), "take"),
    "press-forgotten": (("state->pressed || controls->toggle ? turret->hand[hand].wanted - seconds : 0.0f", "0.0f"), "take"),
    "taken-from-afar": (("if (near && turret->hand[hand].wanted > 0.0f)", "if (turret->hand[hand].wanted > 0.0f)"), "take"),
    "turned-mirrored": (("(float)atan2(across, along)", "-(float)atan2(across, along)"), "turn"),
    "wrists-nothing": (("#define VR_TURRET_WRIST 0.02f", "#define VR_TURRET_WRIST 0.0f"), "turn"),
    "tremble-turns-the-view": (("#define VR_TURRET_STILL 0.12f", "#define VR_TURRET_STILL 0.0f"), "turn"),
    "view-steps": (("(1.0f - (float)exp(-seconds / VR_TURRET_EASE))", "1.0f"), "endless"),
    "view-against-the-gun": (("(asked < 0.0f ? -past : past)", "(asked < 0.0f ? past : -past)"), "endless"),
    "view-stays": (("result->turn = turret->rate * seconds;", "result->turn = 0.0f;"), "endless"),
    "view-one-speed": (("past *= 0.5f + 0.5f * past;", "past = past > 0.0f ? 1.0f : 0.0f;"), "endless"),
    "tipped-as-pointed": (("vr_turret_pin(-height /", "vr_turret_pin(height /"), "tip"),
    "controllers-tip-nothing": (("state->ahead[2] * VR_TURRET_TIP", "0.0f"), "tip"),
    "joined-jumps": (("\t\tif (changed)\n", "\t\tif (changed && !before)\n"), "join"),
    "pulled-off": (("turret->hand[hand].lost > VR_TURRET_LOST)", "turret->hand[hand].lost > VR_TURRET_LOST || !near)"), "keep"),
    "lost-for-good": (("turret->hand[hand].lost > VR_TURRET_LOST)", "0)"), "keep"),
    "unseen-lets-go": (("state->tracked || state->pressed ? 0.0f", "state->tracked ? 0.0f"), "keep"),
    "unseen-moves": (("if (!turret->hand[hand].held || !state->tracked)", "if (!turret->hand[hand].held)"), "keep"),
    "view-goes-on": (("asked = result->held ? ", "asked = 1 ? "), "let-go"),
    "aside-turns": (("\t\tturret->middle = turret->yaw;\n", "\t\tturret->middle = 0.0f;\n"), "let-go"),
    "recentred-jumps": (("changed = controls->jumped,", "changed = 0,"), "jumped"),
    "toggle-ignored": (("(controls->toggle ? press : !state->pressed && state->tracked)", "(!state->pressed && state->tracked)"),
                       "toggle"),
}


def generated(control=None):
    code = read("port/linux/game/vr_turret.h") + "\n" + read("port/linux/game/vr_turret.c")
    if control:
        code = mutated(code, *CONTROLS[control][0])
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", code, flags=re.M)),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_turret", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("vr_turret", generated(control)), CONTROLS[control][1])
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"
