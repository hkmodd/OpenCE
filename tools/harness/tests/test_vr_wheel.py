"""A vehicle's wheel in the headset's player's hands (port/linux/game/vr_wheel.c): taken with the grip, turned one to
one, fed from hand to hand, and the hands drawn on its rim."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["take", "reach", "turn", "bumps", "still", "two", "feed", "lock", "middle", "keep", "back", "drawn", "face", "carried",
         "sticks", "sticks-push", "sticks-turn", "sticks-bumps", "sticks-let-go", "stick-grip", "stick-tilt",
         "stick-piece", "toggle"]
CONTROLS = {
    "taken-by-resting": (("int press = state->pressed && !wheel->hand[hand].pressed;", "int press = 1;"), "take"),
    "press-forgotten": (("state->pressed || controls->toggle ? wheel->hand[hand].wanted - seconds : 0.0f", "0.0f"), "reach"),
    "press-kept": (("wheel->hand[hand].wanted - seconds : 0.0f", "wheel->hand[hand].wanted : 0.0f"), "reach"),
    "middle-taken": (("if (out < VR_WHEEL_MIDDLE)\n\t\treturn VR_WHEEL_KEEP;\n", ""), "reach"),
    "steer-mirrored": (("wheel->turn > 0.0f ? -turn : turn", "wheel->turn > 0.0f ? turn : -turn"), "turn"),
    "bumps-steer": (("state->carried[axis] + wheel->hand[hand].offset[axis]", "state->place[axis]"), "bumps"),
    "tremble-steers": (("(turn - controls->still)", "(turn)"), "still"),
    "hands-summed": (("asked / (float)held", "asked"), "two"),
    "joined-unmoved": (("if (changed)\n", "if (changed && !before)\n"), "feed"),
    "not-wrapped": (("vr_wheel_wrap(angle - wheel->hand[hand].angle)", "(angle - wheel->hand[hand].angle)"), "feed"),
    "no-lock": (("vr_wheel_pin(asked / (float)held, -controls->lock, controls->lock)", "asked / (float)held"), "lock"),
    "middle-spins": (("vr_wheel_pin((out - VR_WHEEL_MIDDLE) / (VR_WHEEL_ARM - VR_WHEEL_MIDDLE), 0.0f, 1.0f)", "1.0f"),
                     "middle"),
    "never-pulled-off": (("vr_wheel_dot(place, place) > VR_WHEEL_KEEP * VR_WHEEL_KEEP", "0"), "keep"),
    "lost-lets-go": (("!state->pressed && state->tracked)", "!state->pressed)"), "keep"),
    "jumps-back": (("(wheel->kept - controls->turned) * vr_wheel_smooth(wheel->mix)", "0.0f"), "back"),
    "hand-off-the-rim": (("(place[axis] - result->hand[hand].place[axis]) * hold", "0.0f"), "drawn"),
    "wrist-fixed": (("wheel->hand[hand].lean += ", "(void)"), "drawn"),
    "through-the-face": (("(VR_WHEEL_CLEAR - place[2]) * within * through", "0.0f"), "face"),
    "face-has-no-back": (("within * through;", "within;"), "face"),
    "stick-steered-turned": (("if (!(controls->lock > 0.0f))\n\t\twheel->turn = controls->turned;", ""), "carried"),
    "stick-any-hand": (("x -= controls->stick[hand].place[0];", "x = fabs(x) - fabs(controls->stick[hand].place[0]);"), "sticks"),
    "stick-not-where-taken": (("tip[axis] - wheel->hand[hand].tip[axis];",
                               "tip[axis] - controls->stick[hand].place[axis];"), "sticks"),
    "stick-grip-unjoined": (("fabsf(a[1] - b[1]) < VR_STICK_JOINED)", "0)"), "stick-grip"),
    "stick-grip-all-one": (("fabsf(a[0] - b[0]) < VR_STICK_JOINED &&", ""), "stick-grip"),
    "stick-grip-anywhere": (("float nearest = VR_STICK_NEAR;", "float nearest = 9.0f;"), "stick-grip"),
    "stick-wrists-mirrored": (("(hand ? 1.0f : -1.0f);", "(hand ? -1.0f : 1.0f);"), "sticks"),
    "stick-tremble-pushes": (("vr_stick_push(most, VR_STICK_STILL,", "vr_stick_push(most, 0.0f,"), "sticks-push"),
    "stick-tilt-nothing": (("state->carried_thumb[axis] * VR_STICK_TOP;\n\t\t\t\twheel->hand[hand].push", "0.0f;\n\t\t\t\twheel->hand[hand].push"),
                           "sticks-push"),
    "stick-turn-mirrored": (("(hand ? -0.5f : 0.5f)", "(hand ? 0.5f : -0.5f)"), "sticks-turn"),
    "stick-twist-mirrored": (("vr_stick_push(apart, VR_STICK_STILL, VR_STICK_TRAVEL) -", "vr_stick_push(apart, VR_STICK_STILL, VR_STICK_TRAVEL) +"),
                             "sticks-turn"),
    "stick-one-hand-turns": (("if (held == VR_WHEEL_HANDS)\n", "if (held)\n"), "sticks-turn"),
    "stick-bumps-push": (("state->carried[axis] + wheel->hand[hand].offset[axis]", "state->place[axis]"), "sticks-bumps"),
    "stick-never-pulled-off": (("state->carried[axis] - wheel->hand[hand].from[axis]", "0.0f"), "sticks-let-go"),
    "stick-tilts-on": (("(far > VR_STICK_TRAVEL ? far : VR_STICK_TRAVEL)", "VR_STICK_TRAVEL"), "stick-tilt"),
    "stick-tilts-back": (("axis[0] = -tilt[1] / angle;", "axis[0] = tilt[1] / angle;"), "stick-tilt"),
    "stick-tilts-across": (("axis[1] = tilt[0] / angle;", "axis[1] = -tilt[0] / angle;"), "stick-tilt"),
    "stick-untwisted": (("vr_wheel_about(thumb, tilt[2], result);", ""), "stick-tilt"),
    "stick-twisted-back": (("vr_wheel_about(thumb, tilt[2], result);", "vr_wheel_about(thumb, -tilt[2], result);"), "stick-tilt"),
    "stick-hand-left-behind": (("(thumb[axis] - up[axis]) * foot", "0.0f"), "stick-tilt"),
    "stick-springs-at-once": (("(float)exp(-seconds / VR_STICK_SPRING)", "0.0f"), "stick-tilt"),
    "stick-stays-tilted": (("(float)exp(-seconds / VR_STICK_SPRING)", "1.0f"), "stick-tilt"),
    "stick-footless-moves": (("if (foot > 0.0f)", "foot = 0.11f;\n\t\tif (1)"), "stick-tilt"),
    "stick-piece-unseamed": (("vr_wheel_apart(VR_STICK_PLACE(index), place) > VR_STICK_JOINED * 0.1f * unit", "1"), "stick-piece"),
    "stick-piece-endless": (("vr_wheel_apart(place, grip) > VR_STICK_LONG * unit", "0"), "stick-piece"),
    "stick-piece-anywhere": (("float nearest = VR_STICK_CORNER * unit,", "float nearest = 99.0f * unit,"), "stick-piece"),
    "stick-piece-unscaled": (("(place[index] - grip[index]) / unit", "(place[index] - grip[index])"), "stick-piece"),
    "toggle-ignored": (("(controls->toggle ? press : !state->pressed && state->tracked)", "(!state->pressed && state->tracked)"),
                       "toggle"),
}


def generated(control=None):
    code = read("port/linux/game/vr_wheel.h") + "\n" + read("port/linux/game/vr_wheel.c")
    if control:
        code = mutated(code, *CONTROLS[control][0])
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", code, flags=re.M)),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_wheel", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("vr_wheel", generated(control)), CONTROLS[control][1])
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"
