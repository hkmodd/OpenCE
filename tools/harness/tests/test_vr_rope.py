"""The grappling hook's rope and its hand (port/linux/src/vr_rope.c, vr_hook_hand.c; vr_sling.c's part in it)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["swing", "settle", "top", "catch", "reel", "wall", "free", "shorter", "loose", "carried", "limit", "two", "vault", "air", "play",
         "hand", "toggle", "mark"]
CONTROLS = {
    "no-energy": ("held[axis] *= sqrtf(wanted) / speed;", "held[axis] *= 1.0f;", "swing"),
    "sticks": ("held[axis] *= sqrtf(wanted) / speed;\n\t\t}", "held[axis] *= sqrtf(wanted) / speed;\n\t\t}\n"
               "\t\telse if (wanted <= 0.0f && ropes[0].taut)\n\t\t\theld[0] = held[1] = held[2] = 0.0f;", "top"),
    "always-damped": ("holds && !drawn && speed < VR_ROPE_SETTLES", "holds && !drawn", "swing"),
    "never-damped": ("holds && !drawn && speed < VR_ROPE_SETTLES", "0", "settle"),
    "dead-stop": ("if (over > grasp)", "if (over > 1000.0f)", "catch"),
    "no-brake": ("(wanted < step ? wanted : step) - along", "(wanted < -1.0f ? wanted : step) - along", "reel"),
    "sags": ("velocity[2] += VR_ROPE_GRAVITY * (1.0f - near);", "", "reel"),
    "rocks": ("#define VR_ROPE_RUBS 0.5f", "#define VR_ROPE_RUBS 0.0f", "wall"),
    "rubs-the-air": ("rope->gave > 0.0f && along < vr_rope_dot(rope->went, way) - 0.5f * rope->gave && ", "", "wall"),
    "gives-rope-back": ("if (shorter < rope->length)\n\t\t\t\trope->length = shorter;", "", "shorter"),
    "stays-loose": ("if (rope->length > least)", "if (0)", "loose"),
    "all-at-once": ("rope->length - VR_ROPE_LOOSE > least ? rope->length - VR_ROPE_LOOSE : least", "least", "loose"),
    "rocked-up": ("#define VR_ROPE_LOOSE_LEFT (0.25f * VR_ROPE_METRE)", "#define VR_ROPE_LOOSE_LEFT 0.0f", "two"),
    "on-the-ground": ("!rope->reel && !rope->taut && !grounded", "!rope->reel && !rope->taut", "loose"),
    "still-anchor": ("memcpy(frame, ropes[0].moved, sizeof(frame));", "", "carried"),
    "no-limit": ("axis < 3 && speed > VR_ROPE_FASTEST", "axis < 0", "limit"),
    "one-pass": ("pass < (count > 1 ? 4 : 1)", "pass < 0", "two"),
    "vault-jerks": ("speed > VR_ROPE_TURN ? change[axis] * (VR_ROPE_TURN / speed) : change[axis]", "change[axis]", "vault"),
    "vault-stays-under": ("wished[2] = wished[2] > VR_ROPE_RISE", "wished[2] = 0.0f; wished[2] = wished[2] > VR_ROPE_RISE", "vault"),
    "braked": ("speed > along ? speed - along : 0.0f", "speed - along", "air"),
    "steers-not": ("if (steer > 0.0f && ", "if (0 && ", "air"),
    "slows-as-it-turns": ("more = going / sqrtf(going * going + steer * steer);", "more = 0.98f;", "air"),
    "no-play": ("#define VR_ROPE_PLAY 0.03f", "#define VR_ROPE_PLAY 0.0f", "play"),
    "gives-back": ("if (*play < 0.0f)\n\t\t*play = 0.0f;", "if (*play < 0.0f)\n\t\ttaken = *play;", "play"),
    "at-once": ("hook->closed_seconds >= VR_HOOK_CLOSED", "1", "hand"),
    "falls-out": ("if (!closed)\n\t\thook->out = 0;", "if (!closed || !free)\n\t\thook->out = 0;", "hand"),
    "mark-at-once": ("hook->steady >= VR_HOOK_MARK_STEADY ? seconds", "hook->steady > 0.0f ? seconds", "mark"),
    "mark-of-fists": ("hook->steady = !fights && ahead", "hook->steady = ahead", "mark"),
    "mark-flickers": ("(kept ? VR_HOOK_MARK_AHEAD_KEPT : VR_HOOK_MARK_AHEAD)", "VR_HOOK_MARK_AHEAD", "mark"),
    "mark-cut-off": (": -seconds / VR_HOOK_MARK_GOES", ": -1.0f", "mark"),
    "never-ended": ("hook->ended = ended;\n\t\thook->out = 0;", "hook->ended = ended;", "hand"),
}


def generated(fault=None):
    code = "\n".join((
        read("port/linux/include/vr_rope.h"), read("port/linux/include/vr_sling.h").replace('#include "vr_rope.h"', ""),
        read("port/linux/include/vr_hook_hand.h"),
        read("port/linux/src/vr_rope.c").replace('#include "vr_rope.h"', "").replace('#include "vr_sling.h"', ""),
        read("port/linux/src/vr_sling.c").replace('#include "vr_sling.h"', ""),
        read("port/linux/src/vr_hook_hand.c").replace('#include "vr_hook_hand.h"', "")))
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_rope", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_rope", generated((old, new))), case)
    assert status == CHECK_FAILED, output
