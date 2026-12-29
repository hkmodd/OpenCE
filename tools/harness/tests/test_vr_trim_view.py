"""Each hand's weapon points as its trim has it lie, for the drawing, the shots and what is sent, and its fore-end is
looked for there (port/linux/game/vr_view.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402

CONTROLS = {
    "raw-hand": ("vr_hand_pointing(&holds,", "vr_hand_pointing(&frame->hand[hand],", "pointing"),
    "one-weapon": ("hand != vr_view.main_hand ? dual_wield_weapon(vr_view.unit_index) : ", "", "pointing"),
    "bare-too": ("vr_view.bare ? NONE : vr_held_weapon(),", "vr_held_weapon(),", "pointing"),
    "one-side": ("hand == VR_HAND_LEFT, holds", "FALSE, holds", "pointing"),
    "along-the-hand": ("\tif (fit)\n\t\tvr_trim_place(", "\tif (0 && fit)\n\t\tvr_trim_place(", "place"),
    "no-pitch": ("vr_view.main_hand == VR_HAND_LEFT, vr_view.aim_pitch, place", "vr_view.main_hand == VR_HAND_LEFT, 0.0f, place",
                 "place"),
}


def generated(fault=None):
    header = read("port/linux/include/vr_math.h") + "\n" + read("port/linux/include/vr_trim.h")
    trim = read("port/linux/game/vr_math.c") + "\n" + read("port/linux/src/vr_trim.c")
    for name in ("vr_math", "vr_trim"):
        trim = trim.replace(f'#include "{name}.h"', "")
    view = read("port/linux/game/vr_view.c").replace("\r\n", "\n")
    code = function(read("port/linux/src/vr_input.c").replace("\r\n", "\n"), "vr_hand_pointing") + "\n" + "\n".join(
        function(view, name) for name in ("vr_trim_aim", "vr_weapon_pointing", "vr_off_place", "vr_render_off_place"))
    return (("header.inc", header + "\n" + trim), ("under_test.inc", mutated(code, *fault) if fault else code))


@pytest.mark.parametrize("case", ["pointing", "place"])
def test_case(case):
    status, output = run(build("vr_trim_view", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_trim_view", generated((old, new))), case)
    assert status == CHECK_FAILED, output


def test_what_is_sent_is_the_weapons_way():
    """The pose sent, by which a server shoots, and the other hand's grip are of the weapon, never of the hand alone."""
    view = read("port/linux/game/vr_view.c").replace("\r\n", "\n")
    sent = function(view, "vr_pose_send")
    assert "vr_weapon_pointing(frame, hand, lies.orientation);" in sent and "vr_view.pointings" not in sent
    grip = view[view.index("vr_view.off_grip_valid = frame"):view.index("vr_camera_from_pose(&vr_view.off_grip,")]
    assert "vr_weapon_pointing(frame, off, pointing.orientation);" in grip
