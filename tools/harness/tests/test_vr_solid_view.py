"""Where a hand held off a wall is drawn, sent and shot from, and what still reads the player's own
(port/linux/game/vr_solid_world.c, vr_view.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402

CONTROLS = {
    # the solver's axes turned the wrong way about
    "round": ("round[1] = (float)sin(view->heading * 0.5f);", "round[1] = -(float)sin(view->heading * 0.5f);", "seen"),
    # the turn not brought back to LOCAL space
    "local": ("vr_quaternion_multiply(back, turn, local);", "memcpy(local, turn, sizeof(local));", "seen"),
    # the player's own way not counted
    "moved": ("frame.moved[axis] = -frame.moved[axis];", "", "seen"),
    # the blow of the drawn weapon
    "blow": ("back[0] = -vr_view.solid[hand].turn[0];", "back[0] = vr_view.solid[hand].turn[0];", "seen"),
    # a snap turn carries the hand along
    "cut": ("fabs(turned) > VR_SOLID_CUT_TURN ||", "", "turned"),
}


def text(name):
    return read(name).replace("\r\n", "\n")


def generated(fault=None):
    header = "\n".join(text(f"port/linux/include/{name}.h") for name in ("vr_math", "vr_solid"))
    solver = text("port/linux/game/vr_math.c") + "\n" + text("port/linux/src/vr_solid.c")
    for name in ("vr_math", "vr_solid"):
        solver = solver.replace(f'#include "{name}.h"', "")
    types = text("port/linux/game/vr_solid_world.h")
    types = types[types.index("/* a hand where the player has it"):types.index("/* once a frame; NULL")]
    world, view = text("port/linux/game/vr_solid_world.c"), text("port/linux/game/vr_view.c")
    code = "\n".join(re.findall(r"^#define VR_SOLID_(?:NEAR|CUT|CUT_TURN) .*$", world, re.M)) + "\n" + "\n".join(
        [function(world, name) for name in ("vr_solid_from_world", "vr_solid_near", "vr_solid_world_update")] +
        [function(view, name) for name in ("vr_solid_turned_to", "vr_solid_moved_to", "vr_solid_camera",
                                           "vr_solid_undone")])
    return (("header.inc", header + "\n" + solver), ("types.inc", types),
            ("under_test.inc", mutated(code, *fault) if fault else code))


@pytest.mark.parametrize("case", ["same", "seen", "turned"])
def test_case(case):
    status, output = run(build("vr_solid_view", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_solid_view", generated((old, new))), case)
    assert status == CHECK_FAILED, output


def test_who_reads_which():
    """What is drawn, shot and sent goes through the drawn hand; a blow, a reload and the gestures have the player's."""
    view = text("port/linux/game/vr_view.c")
    assert "vr_solid_turned_to(vr_view.main_hand, orientation);" in function(view, "vr_hand_aim")
    assert "vr_solid_moved_to(vr_view.main_hand," in function(view, "vr_weapon_hand")
    assert "vr_solid_turned_to(hand, orientation);" in function(view, "vr_weapon_pointing")
    sent = function(view, "vr_pose_send")
    assert "vr_solid_camera(hand, &vr_view.grips[hand], &grips[hand]);" in sent and sent.count("vr_view.grips[") == 1
    assert "vr_solid_camera(hand, &vr_view.grips[hand], &drawn);" in function(view, "vr_arms_hand_get")
    assert "vr_solid_undone(hand, &held.muzzle, &held.barrel);" in function(view, "vr_melee_update")
    assert "vr_view.grips[!vr_view.main_hand].position" in function(view, "vr_reload_palm")
    for name in ("vr_shoulders", "vr_grab_reach", "vr_board_reach", "vr_off_place", "vr_render_weapon_handle"):
        assert "vr_solid" not in function(view, name)
    frame = function(view, "vr_render_windows")
    assert frame.index("vr_solid_hands(frame,") < frame.index("vr_hook_frame(&hook)") < frame.index(
        "vr_pose_send(frame,") < frame.index("vr_weapon_hand(frame)")
