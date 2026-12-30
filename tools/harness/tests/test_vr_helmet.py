"""The helmet a headset's player takes off with both hands (port/linux/src/vr_helmet.c) through the controllers' update
(vr_input.c): off, looked at, passed, hung at the hip and put on, and never off by what else hands do at a head. With
OPENCE_VR_FRAMES, every frame of a player's trace played over it."""
import os
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from harness import CHECK_FAILED, build, mutated, run
import test_vr_input

CASES = ["off-on", "nod", "other-uses", "armed", "pass", "return", "hung", "never-stuck", "hands-busy", "toggle",
         "lone-press", "draws", "live-grenade"]
CONTROLS = {
    "eats-the-draw": ((" && (!now->keeps[hand] || vr_helmet_at(frame, !hand)))", ")"), "draws"),
    "shoulders-first": (("(!now->keeps[hand] || vr_helmet_at(frame, !hand))", "!now->keeps[hand]"), "draws"),
    "waits-far-off": ((" ||\n				!vr_helmet_near(frame, hand, VR_HELMET_GONE))", ")"), "draws"),
    "falls-unseen": (("		live.gone = settings->catch_gone[hand] || !settings->physical ||",
                      "		live.gone = settings->catch_gone[hand] || !can || !settings->physical ||"), "live-grenade"),
    "falls-in-a-pause": (("		if (menus && input->caught.hand[hand].held)\n			continue;\n", ""), "live-grenade"),
    "slaps-as-it-throws": (("		if (vr_catch_grip(&input->caught, hand))\n			input->punch_calm = VR_PUNCH_CALM;\n", ""),
                           "live-grenade"),
    "never-dark": (("		helmet->power -= seconds / VR_HELMET_DOWN;", "		helmet->power -= 0.0f;"), "off-on"),
    "hud-at-once": (("		helmet->power += seconds / VR_HELMET_UP;", "		helmet->power = 1.0f;"), "off-on"),
    "never-on": (("vr_helmet_apart(helmet->pose.position, frame->head.position) < VR_HELMET_ON &&", "0 &&"), "off-on"),
    "on-as-it-leaves": (("	if (helmet->away && vr_helmet_apart(", "	if (1 && vr_helmet_apart("), "off-on"),
    "hands-lift-again": (("		if (helmet->held[hand] && now->closed[hand])\n			helmet->spent[hand] = 1;\n", ""),
                         "hands-busy"),
    "lifted-from-the-room": (("		vr_helmet_into(&frame->head, place, place);\n",
                              "		place[1] -= 1.7f;\n"), "nod"),
    "one-hand-lifts": ((" && lift[0] > VR_HELMET_LIFT_EACH && lift[1] > VR_HELMET_LIFT_EACH)", ")"), "nod"),
    "pull-for-ever": (("	else if (helmet->seconds > VR_HELMET_LIFT_SECONDS)", "	else if (0)"), "nod"),
    "one-hand": (("	if (helmet->claim[VR_HAND_LEFT] > 0.0f && helmet->claim[VR_HAND_RIGHT] > 0.0f)",
                  "	if (helmet->claim[VR_HAND_LEFT] > 0.0f || helmet->claim[VR_HAND_RIGHT] > 0.0f)"), "other-uses"),
    "any-time": (("#define VR_HELMET_TOGETHER 0.35f", "#define VR_HELMET_TOGETHER 5.0f"), "other-uses"),
    "shoulders-too": (("#define VR_HELMET_BEHIND 0.17f", "#define VR_HELMET_BEHIND 0.30f"), "other-uses"),
    "with-a-weapon": (("	now.unarmed = !input->holding &&", "	now.unarmed = !input->magazine &&"), "armed"),
    "turns-as-it-is-let-go": (("	vr_quaternion_multiply(inverse, pose->orientation, helmet->from_hand[index].orientation);",
                               "	memcpy(helmet->from_hand[index].orientation, pose->orientation, sizeof(inverse));"), "pass"),
    "from-afar": (("#define VR_HELMET_REACH 0.26f", "#define VR_HELMET_REACH 2.0f"), "pass"),
    "never-back": (("		if (done >= 1.0f)", "		if (0)"), "return"),
    "back-to-front": ((" > VR_HELMET_FACING)", " > -2.0f)"), "return"),
    "off-the-hip": (("		if (vr_helmet_at_hip(frame, middle, side))", "		if (0)"), "hung"),
    "hip-with-a-weapon": (("|| !now->unarmed || helmet->spent[hand] ||", "|| helmet->spent[hand] ||"), "hung"),
    "over-the-holsters": (("side < VR_HAND_COUNT && !now->hips;", "side < VR_HAND_COUNT;"), "hung"),
    "kept-in-a-seat": (("	if (!now->can)\n", "	if (0)\n"), "never-stuck"),
    "grenade-with-it": (("			!vr_helmet_grip(&input->helmet, hand) &&\n", ""), "toggle"),
    "hooks-with-it": (("vr_catch_grip(&input->caught, hand) ||\n		vr_helmet_grip(&input->helmet, hand);",
                       "vr_catch_grip(&input->caught, hand);"), "hands-busy"),
    "toggle-held": (("helmet->held[hand] = now->toggle ? !now->pressed[hand] : now->closed[hand];",
                     "helmet->held[hand] = now->closed[hand];"), "toggle"),
    "press-lost": (("			input->held[hand] &= ~VR_BUTTON_GRIP;\n		else if ((alone", "			;\n		else if ((alone"), "lone-press"),
}


def generated(control=None):
    ((name, code),) = test_vr_input.generated()
    return ((name, mutated(code, *CONTROLS[control][0]) if control else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_helmet", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("vr_helmet", generated(control)), CONTROLS[control][1])
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"


@pytest.mark.skipif("OPENCE_VR_FRAMES" not in os.environ, reason="no trace's frames given")
def test_trace():
    status, output = run(build("vr_helmet", generated()), "trace")
    print(output)
    assert status == 0 and " 0 off" in output, output
