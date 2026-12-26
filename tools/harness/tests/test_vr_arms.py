"""The first-person arms in the headset (port/linux/game/vr_arms.c): a hand turns about its controller, free of the
weapon's animation, and the arm reaches it with its own bones."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["turn", "free", "weapon", "mirror", "lengths", "twist", "fingers", "nodes"]
CONTROLS = {
    "wrist-at-the-controller": (("wrist->position.n[k] = hand->grip.n[k] - offset[k] * wrist->scale;",
                                 "wrist->position.n[k] = hand->grip.n[k];"), "turn"),
    "palm-off-the-back": (("palm[1] = (arm == _vr_arm_weapon ? 1.0f : -1.0f)", "palm[1] = (arm == _vr_arm_weapon ? -1.0f : 1.0f)"),
                          "turn"),
    "hand-unturned": (("thumb[k] = grip.forward.n[k] * square + grip.up.n[k] * lean;", "thumb[k] = k == 2 ? 1.0f : 0.0f;"),
                      "turn"),
    "fingers-animated": (("else if (finger == NONE)\n", "else if (1)\n"), "free"),
    "other-hand-stays": (("vr_arms_smooth(vr_arms.off_on_weapon) : 0.0f", "1.0f : 0.0f"), "free"),
    "other-hand-never-on": (("vr_arms_smooth(vr_arms.off_on_weapon) : 0.0f", "0.0f : 0.0f"), "weapon"),
    "bare-hand-held": (("graph ? 1.0f - vr_arms_smooth(vr_arms.main_free) : 0.0f", "graph ? 1.0f : 0.0f"), "weapon"),
    "sides-unmirrored": (("(arm == _vr_arm_weapon) != (pose->main_left != FALSE)", "(arm == _vr_arm_weapon)"), "mirror"),
    "winding-lost": (("matrix->left.n[k] = y[k] * winding;", "matrix->left.n[k] = y[k];"), "mirror"),
    "forearm-short": (("skeleton->bind[chain[_vr_arm_wrist]].position.x) * hand->scale",
                       "skeleton->bind[chain[_vr_arm_wrist]].position.x) * 0.8f"), "lengths"),
    "twist-flips": (("angle = (float)side->twist + vr_wrap_angle(angle - (float)side->twist);", ";"), "twist"),
    "twist-jumps": (("step = PIN(step, -most, most);", "(void)most;"), "twist"),
    "twist-none": (("angle * VR_ARMS_TWIST_SHARE - (float)side->taken", "0.0f - (float)side->taken"), "twist"),
    "fingers-backward": (("sine = (float)sin(angle) * palm;", "sine = -(float)sin(angle) * palm;"), "fingers"),
    "index-squeezed": (("float closed = finger == _vr_finger_index ? index_curl : squeeze;", "float closed = squeeze;"),
                       "fingers"),
    "root-refused": (("if (parent == index)\n\t\t\tparent = NONE;", ""), "nodes"),
    "order-unchecked": (("if (parent < NONE || parent >= index)\n\t\t\treturn;", ""), "nodes"),
}


def generated(control=None):
    code = read("port/linux/game/vr_arms.h") + "\n" + read("port/linux/game/vr_arms.c")
    if control:
        code = mutated(code, *CONTROLS[control][0])
    code = read("port/linux/include/vr_math.h") + "\n" + read("port/linux/game/vr_math.c") + "\n" + code
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", code, flags=re.M)),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_arms", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("vr_arms", generated(control)), CONTROLS[control][1])
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"
