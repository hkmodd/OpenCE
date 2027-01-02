"""The grenades on a headset's player's chest (port/linux/src/vr_pouch.c) through the controllers' update (vr_input.c):
one a hand, thrown together with each hand's own swing, their kinds and their count, given back, made live, passed, and
nothing taken by a hand that is at something else. With OPENCE_VR_PRESSES, the grips closed in a player's trace played
over the chest."""
import os
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from harness import CHECK_FAILED, build, mutated, run
import test_vr_input

CASES = ["both", "count", "fist", "kinds", "back", "live", "pass", "busy", "elsewhere", "feel", "toggle", "caught", "pointing", "raised"]
CONTROLS = {
    "one-a-frame": (("				input->hand_throws[hand]++;\n", "				input->hand_throws[hand]++;\n				break;\n"), "both"),
    "one-swing-for-both": (("memcpy(input->throw_velocity[index], peak, sizeof(input->throw_velocity[index]));",
                            "memcpy(input->throw_velocity[index], input->throw_peak[0], sizeof(input->throw_velocity[index]));"),
                           "both"),
    "more-than-there-are": (("	if (now->left[chosen] > vr_pouch_held(pouch, held, chosen))", "	if (now->left[chosen] > 0)"), "count"),
    "held-by-the-dead": (("if (held[hand] && (now->left[own->type] <", "if (0 && (now->left[own->type] <"), "count"),
    "closed-hand-takes-again": (("own->spent = held[hand] == VR_GRENADE_GRIP && now->closed[hand] && !now->toggle;",
                                 "own->spent = 0;"), "count"),
    "kind-of-the-choice": (("	input->throw_type[index] = own->type;", "	input->throw_type[index] = settings->grenade_type;"), "kinds"),
    "fist-takes": (("(control != VR_CONTROL_TRIGGER || !(hand->buttons & VR_BUTTON_GRIP))", "1"), "fist"),
    "fist-of-any-button": (("(control != VR_CONTROL_TRIGGER || !(hand->buttons & VR_BUTTON_GRIP))", "!(hand->buttons & VR_BUTTON_GRIP)"), "fist"),
    "clench-keeps": (("own->seconds < VR_CLENCH_SECONDS &&", "0 &&"), "fist"),
    "clench-whenever": (("own->seconds < VR_CLENCH_SECONDS &&", "1 &&"), "fist"),
    "clench-no-punch": (("		input->punch_calm = input->clench_calm[index] - own->seconds;\n", ""), "fist"),
    "no-other-kind": (("	return !now->game && now->left[!chosen] >", "	return 0 && now->left[!chosen] >"), "kinds"),
    "thrown-at-the-chest": (("		if (vr_pouch_at(frame, index))\n			thrown = 0;\n		else if", "		if"), "back"),
    "never-back": (("	if (!thrown)\n	{\n		input->grenades_back[index]++;\n", "	if (!thrown)\n	{\n"), "back"),
    "never-live": (("				own->live = !own->live;\n", ""), "live"),
    "live-for-good": (("		own->live = touching ? 0 : other->live;\n", ""), "live"),
    "duplicated": (("			held[!hand] = VR_GRENADE_NONE;\n			pouch->passes++;", "			pouch->passes++;"), "pass"),
    "giver-hooks": (("!input->grenade_held[hand] &&\n\t\t!vr_grip_taken(input, hand) &&", "!input->grenade_held[hand] &&"), "pass"),
    "giver-draws": (("		if (input->hook[hand].out || vr_grip_taken(input, hand))", "		if (input->hook[hand].out)"), "busy"),
    "passed-from-afar": (("#define VR_POUCH_PASS 0.16f", "#define VR_POUCH_PASS 0.4f"), "pass"),
    "weapon-hand": (("(hand == main_index ? !input->holding : !input->off_holding && input->hold", "(hand == main_index ? 1 : !input->off_holding && input->hold"), "busy"),
    "reloading-hand": (("(VR_RELOAD_NEAR | VR_RELOAD_BEGUN)", "(VR_RELOAD_NEAR)"), "busy"),
    "takes-the-weapon": (("	if (input->hook[off_index].out || vr_grip_taken(input, off_index))", "	if (input->hook[off_index].out)"), "busy"),
    "takes-a-magazine": (("		!vr_grip_taken(input, off_index) &&\n		!(settings->reload", "		!(settings->reload"), "toggle"),
    "two-by-anothers-rules": (("	if (now->game && (held[VR_HAND_LEFT] || held[VR_HAND_RIGHT]))\n		return -1;\n", ""), "busy"),
    "belt-too": (("#define VR_POUCH_BELOW_FAR 0.42f", "#define VR_POUCH_BELOW_FAR 0.62f"), "elsewhere"),
    "caught-and-taken": ((" && !vr_catch_grip(&input->caught, hand);", ";"), "caught"),
    "caught-grip-free": (("		vr_catch_grip(&input->caught, hand) ||\n", ""), "caught"),
    "fist-at-the-chest": ((" && vr_pouch_turned(frame, hand);", ";"), "pointing"),
    "fist-of-the-room": (("vr_input_from_head(frame, points, points) && -points[2]", "-points[2]"), "pointing"),
    "trigger-from-anywhere": ((" || vr_pouch_raised(frame, index));", " || 1);"), "raised"),
    "ahead-too-near": (("#define VR_POUCH_AHEAD 0.21f", "#define VR_POUCH_AHEAD 0.17f"), "elsewhere"),
    "ahead-too": (("#define VR_POUCH_AHEAD 0.21f", "#define VR_POUCH_AHEAD 0.45f"), "elsewhere"),
    "other-side-too": (("place[0] > VR_POUCH_OUT_NEAR &&", "place[0] > -VR_POUCH_OUT_FAR &&"), "elsewhere"),
    "from-the-eyes": (("		neck[axis] += frame->head.position[axis];", "		neck[axis] = frame->head.position[axis] - (axis == 1 ? 0.1f : 0.0f);"), "elsewhere"),
    "felt-swinging-past": (("now->speed[hand] < VR_POUCH_SLOW", "1"), "feel"),
    "felt-all-the-time": (("			own->touching = 1;\n", ""), "feel"),
    "toggle-held": (("own->opened = now->toggle ? now->pressed[hand] : !now->closed[hand];", "own->opened = !now->closed[hand];"), "toggle"),
}


def generated(control=None):
    ((name, code),) = test_vr_input.generated()
    return ((name, mutated(code, *CONTROLS[control][0]) if control else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_pouch", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("vr_pouch", generated(control)), CONTROLS[control][1])
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"


@pytest.mark.skipif("OPENCE_VR_PRESSES" not in os.environ, reason="no trace's presses given")
def test_trace():
    status, output = run(build("vr_pouch", generated()), "trace")
    print(output)
    assert status == 0 and " 0 at the chest" in output, output
