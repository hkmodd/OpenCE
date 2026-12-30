"""A vehicle's wheel in the headset's player's hands (port/linux/game/vr_wheel.c): taken with the grip, turned one to
one, fed from hand to hand, and the hands drawn on its rim."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["take", "reach", "boarded", "turn", "bumps", "still", "two", "feed", "lock", "middle", "keep", "back", "drawn", "face", "carried",
         "sticks", "sticks-push", "sticks-aim", "sticks-felt", "sticks-jumped", "sticks-bumps", "sticks-let-go", "stick-grip", "stick-tilt",
         "stick-piece", "toggle"]
CONTROLS = {
    "taken-by-resting": (("int press = state->pressed && !wheel->hand[hand].pressed;", "int press = 1;"), "take"),
    "press-forgotten": (("state->pressed || controls->toggle ? wheel->hand[hand].wanted - seconds : 0.0f", "0.0f"), "reach"),
    "press-kept": (("wheel->hand[hand].wanted - seconds : 0.0f", "wheel->hand[hand].wanted : 0.0f"), "reach"),
    "boarded-forgotten": (("press || (state->boarded && state->pressed)", "press"), "boarded"),
    "boarded-from-near": (("(state->boarded ? VR_WHEEL_BOARD_REACH : reach)", "reach"), "boarded"),
    "boarded-from-anywhere": (("#define VR_WHEEL_BOARD_REACH 0.25f", "#define VR_WHEEL_BOARD_REACH 2.0f"), "boarded"),
    "middle-taken": (("if (out < VR_WHEEL_MIDDLE)\n\t\treturn VR_WHEEL_FAR;\n", ""), "reach"),
    "steer-mirrored": (("wheel->turn > 0.0f ? -turn : turn", "wheel->turn > 0.0f ? turn : -turn"), "turn"),
    "bumps-steer": (("state->carried[axis] + wheel->hand[hand].offset[axis]", "state->place[axis]"), "bumps"),
    "tremble-steers": (("(turn - controls->still)", "(turn)"), "still"),
    "hands-summed": (("asked / (float)held", "asked"), "two"),
    "joined-unmoved": (("if (changed)\n", "if (changed && !before)\n"), "feed"),
    "not-wrapped": (("vr_wheel_wrap(angle - wheel->hand[hand].angle)", "(angle - wheel->hand[hand].angle)"), "feed"),
    "no-lock": (("vr_wheel_pin(asked / (float)held, -controls->lock, controls->lock)", "asked / (float)held"), "lock"),
    "middle-spins": (("vr_wheel_pin((out - VR_WHEEL_MIDDLE) / (VR_WHEEL_ARM - VR_WHEEL_MIDDLE), 0.0f, 1.0f)", "1.0f"),
                     "middle"),
    "pulled-off": (("wheel->hand[hand].lost > VR_WHEEL_LOST)", "wheel->hand[hand].lost > VR_WHEEL_LOST || distance > 0.4f)"),
                   "keep"),
    "lost-for-good": (("wheel->hand[hand].lost > VR_WHEEL_LOST)", "0)"), "keep"),
    "unseen-lets-go": (("state->tracked || state->pressed ? 0.0f", "state->tracked ? 0.0f"), "keep"),
    "lost-lets-go": (("!state->pressed && state->tracked)", "!state->pressed)"), "keep"),
    "jumps-back": (("(wheel->kept - controls->turned) * vr_wheel_smooth(wheel->mix)", "0.0f"), "back"),
    "hand-off-the-rim": (("(place[axis] - result->hand[hand].place[axis]) * hold", "0.0f"), "drawn"),
    "wrist-fixed": (("wheel->hand[hand].lean += ", "(void)"), "drawn"),
    "through-the-face": (("(VR_WHEEL_CLEAR - place[2]) * within * through", "0.0f"), "face"),
    "face-has-no-back": (("within * through;", "within;"), "face"),
    "stick-steered-turned": (("if (!(controls->lock > 0.0f))\n\t\twheel->turn = controls->turned;", ""), "carried"),
    "stick-any-hand": (("x -= controls->stick[hand].place[0];", "x = fabs(x) - fabs(controls->stick[hand].place[0]);"), "sticks"),
    "stick-not-where-taken": (("push[axis] = tip - wheel->hand[hand].tip[axis];",
                               "push[axis] = tip - controls->stick[hand].place[axis];"), "sticks"),
    "stick-grip-unjoined": (("fabsf(a[1] - b[1]) < VR_STICK_JOINED)", "0)"), "stick-grip"),
    "stick-grip-all-one": (("fabsf(a[0] - b[0]) < VR_STICK_JOINED &&", ""), "stick-grip"),
    "stick-grip-anywhere": (("float nearest = VR_STICK_NEAR;", "float nearest = 9.0f;"), "stick-grip"),
    "stick-wrists-mirrored": (("(hand ? 1.0f : -1.0f);", "(hand ? -1.0f : 1.0f);"), "sticks"),
    "stick-tremble-pushes": (("(most - VR_STICK_STILL) / (VR_STICK_TRAVEL - VR_STICK_STILL)", "most / VR_STICK_TRAVEL"), "sticks-push"),
    "stick-tilt-nothing": (("at[hand][axis] + state->carried_thumb[axis] * VR_STICK_TOP;", "at[hand][axis];"),
                           "sticks-push"),
    "stick-push-aslant": (("vr_ghost_straight(result->push);", ""), "sticks-push"),
    "stick-mover-fixed": (("if (hand != controls->mover)", "if (hand != 0)"), "sticks-push"),
    "stick-aims-alone": (("if (hand != controls->mover)", "if (hand != controls->mover || !wheel->hand[1 - hand].held)"),
                         "sticks-aim"),
    "stick-aims-by-place": (("result->moved);\n", "result->moved);\n\t\t\tresult->moved[0] -= at[hand][0] * 0.01f;\n"), "sticks-aim"),
    "stick-middle-unfelt": (("(!moved && wheel->hand[hand].felt)", "0"), "sticks-felt"),
    "stick-middle-chatters": (("(wheel->hand[hand].felt ? VR_STICK_BACK : 1.0f)", "1.0f"), "sticks-felt"),
    "stick-jumps": (("if (took || controls->jumped)\n", "if (took)\n"), "sticks-jumped"),
    "stick-jump-aims": (("jumped = controls->jumped || ", "jumped = "), "sticks-jumped"),
    "stick-unseen-aims": (("controls->jumped || wheel->hand[hand].unseen", "controls->jumped"), "sticks-jumped"),
    "wheel-jumps": (("if (controls->jumped && wheel->hand[hand].held && state->tracked)\n", "if (0)\n"), "sticks-jumped"),
    "stick-bumps-push": (("state->carried[axis] + wheel->hand[hand].offset[axis]", "state->place[axis]"), "sticks-bumps"),
    "stick-pulled-off": (("wheel->hand[hand].lost > VR_WHEEL_LOST)", "wheel->hand[hand].lost > VR_WHEEL_LOST || distance > 0.4f)"),
                         "sticks-let-go"),
    "stick-tilts-on": (("(far > VR_STICK_TRAVEL ? far : VR_STICK_TRAVEL)", "VR_STICK_TRAVEL"), "stick-tilt"),
    "stick-aim-tilts-on": (("far > VR_STICK_LEAN; axis++", "0; axis++"), "stick-tilt"),
    "stick-aim-stands": (("tilt[1] = -wheel->aim.turned[0];", "tilt[1] = 0.0f;"), "stick-tilt"),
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
    code = "\n".join(read(f"port/linux/game/{name}") for name in ("vr_ghost.h", "vr_ghost.c", "vr_wheel.h", "vr_wheel.c"))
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
