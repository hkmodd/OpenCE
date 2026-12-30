"""The first-person arms in the headset (port/linux/game/vr_arms.c): a hand turns about its controller, free of the
weapon's animation, and the arm reaches it with its own bones; and the magazine in the free hand (vr_magazine.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["turn", "free", "weapon", "stays", "mirror", "lengths", "eyes", "twist", "fingers", "lifted", "nodes", "magazine-held",
         "magazine-mirrored", "magazine-in", "magazine-steps", "magazine-none"]
CONTROLS = {
    "goes-with-the-hand": (("arm == _vr_arm_weapon && pose->weapon_stays, free_hand);", "FALSE, free_hand);"), "stays"),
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
    "index-squeezed": (("float closed = finger == _vr_finger_index ? side->index : side->squeeze;", "float closed = side->squeeze;"),
                       "fingers"),
    "never-open": (("(1.0f - (1.0f - VR_ARMS_OPEN_BENDS) * open)", "1.0f"), "fingers"),
    "thumb-in-one-place": (("held += places[place][joint][k]", "held += places[0][joint][k]"), "fingers"),
    "no-fist": (("over[index] = side->thumb_over[index] * (1.0f - fist);", "over[index] = side->thumb_over[index];"), "fingers"),
    "finger-on-the-trigger": (("if (side->index_off > 0.001f)", "if (0)"), "lifted"),
    "thumb-through-the-gun": (("aside[1] *= palm;", "aside[1] *= -palm;"), "lifted"),
    "fingers-at-once": (("vr_arms_share((float)seconds, VR_ARMS_FINGER_EASE)", "1.0f"), "lifted"),
    "root-refused": (("if (parent == index)\n\t\t\tparent = NONE;", ""), "nodes"),
    "hold-in-the-gun": (("rest.position.n) > VR_MAGAZINE_AWAY * VR_UNITS_PER_METRE", "rest.position.n) > -1.0f"),
                        "magazine-held"),
    "root-squashed": (("vr_arms_attach(parents[index] == NONE ? global_identity4x3",
                       "vr_arms_attach(parents[index] == NONE ? &(real_matrix4x3){ 1.0f, { { { 1.0f, 0.0f, 0.0f } } } }"),
                      "magazine-held"),
    "hold-far-off": (("VR_MAGAZINE_REACH * VR_UNITS_PER_METRE)", "100.0f)"), "magazine-held"),
    "magazine-twice": (("index < count && !vr_magazine.one_round; index++", "index < 0; index++"), "magazine-held"),
    "gun-in-the-hand": (("vr_magazine.drawn[index].scale = 0.0f;", ";"), "magazine-held"),
    "fingers-as-before": (("vr_arms_blend_hand(skeleton, arm, free_hand, closed, vr_arms_smooth(vr_arms.off_holds));", ";"),
                          "magazine-held"),
    "magazine-turned-inside-out": (("across->n[k] = -across->n[k];", ";"), "magazine-mirrored"),
    "magazine-jumps-in": (("vr_magazine.settle = vr_magazine.held ? 1.0f : 0.0f;", "vr_magazine.settle = 0.0f;"), "magazine-in"),
    "gun-animated": (("vr_magazine.begun = TRUE;\n\t\t\tvr_magazine_rest(matrices, &frame->camera);", "vr_magazine.begun = TRUE;"), "magazine-in"),
    "bolt-still": (("!vr_magazine.of_magazine[index] && (parent == vr_magazine.gun || part[parent])", "0"), "magazine-in"),
    "by-hand-for-ever": (("(!frame->reloading && (vr_magazine.begun || vr_magazine.waited > VR_MAGAZINE_WAIT))", "0"), "magazine-in"),
    "by-hand-never-given-up": (("(!frame->reloading && (vr_magazine.begun || vr_magazine.waited > VR_MAGAZINE_WAIT))", "(!frame->reloading && vr_magazine.begun)"), "magazine-in"),
    "pump-of-another": (("		vr_magazine.shells_active = vr_magazine.pump_active = vr_magazine.resting = FALSE;\n"
                         "		vr_magazine.pump_by_hand = FALSE;\n		vr_magazine.shells_weapon = NONE;\n"
                         "		vr_shells_reset(&vr_magazine.shells);\n		vr_magazine_tossed", "		vr_magazine_tossed"), "magazine-none"),
    "shells-by-hand": (("if (brought && !frame->one_round && ", "if (brought && "), "magazine-none"),
    "tube-gone": (("index < count && !vr_magazine.one_round; index++", "index < count; index++"), "magazine-none"),
    "shell-hand-not-kept": (("vr_magazine.near = vr_magazine.held || vr_magazine.shell_brought;", ";"), "magazine-none"),
    "shell-hand-kept-open": (("if (!frame->hand_closed || (!frame->reloading", "if ((!frame->reloading"), "magazine-none"),
    "shell-hand-for-ever": (("(!frame->reloading && vr_magazine.waited > VR_MAGAZINE_WAIT)", "0"), "magazine-none"),
    "shell-hand-too-soon": (("(!frame->reloading && vr_magazine.waited > VR_MAGAZINE_WAIT)", "!frame->reloading"), "magazine-none"),
    "shell-hand-as-it-loads": (("(!frame->reloading && vr_magazine.waited", "(vr_magazine.waited"), "magazine-none"),
    "steps-magazine-stays": (("else if (vr_magazine.reload.begun && vr_magazine.reload.out)", "else if (0)"), "magazine-steps"),
    "steps-not-drawn": (("vr_magazine.held = vr_magazine.reload.in_hand;", "vr_magazine.held = frame->held;"), "magazine-steps"),
    "steps-jump-in": (("(bits & (1UL << _vr_reload_done_bit)))\n\t\t\tvr_magazine.settle = 1.0f;",
                       "(bits & (1UL << _vr_reload_done_bit)))\n\t\t\tvr_magazine.settle = 0.0f;"), "magazine-steps"),
    "forearm-at-the-eye": (("left = along + (apart - VR_ARMS_EYE_NEAR) / VR_ARMS_EYE_CLEAR;", "left = 1.0f + 0.0f * apart;"), "eyes"),
    "forearm-gone-at-once": (("MAX(left, along)", "left < along ? along : 1.0f"), "eyes"),
    "stump-off-the-wrist": (("(bone->position.n[k] - end[k]) * drawn;", "(bone->position.n[k] - end[k]);"), "eyes"),
    "order-unchecked": (("if (parent < NONE || parent >= index)\n\t\t\treturn;", ""), "nodes"),
}


def generated(control=None):
    code = "\n".join(read(f"port/linux/game/{name}") for name in ("vr_arms.h", "vr_magazine.h", "vr_reload.h", "vr_shells.h",
                                                             "vr_arms.c", "vr_reload.c", "vr_shells.c", "vr_magazine.c"))
    if control:
        code = mutated(code, *CONTROLS[control][0])
    places = re.search(r"enum\n\{\n\tVR_THUMB_STICK,.*?\n\};\n", read("port/linux/include/halo_vr.h").replace("\r\n", "\n"),
                       re.S).group(0)
    code = read("port/linux/include/vr_math.h") + "\n" + read("port/linux/game/vr_math.c") + "\n" + places + code
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", code, flags=re.M)),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_arms", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("vr_arms", generated(control)), CONTROLS[control][1])
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"
