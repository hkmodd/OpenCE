"""A switch pressed by a headset's player's finger, and a vehicle turned over by their hand (port/linux/game/vr_press.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402


def generated(fault=None):
    header = read("port/linux/game/vr_press.h").replace("\r\n", "\n")
    source = read("port/linux/game/vr_press.c").replace("\r\n", "\n")
    code = header + "\n" + re.sub(r'^#(?:include .*|ifndef HALO_GLES|endif)$', "", source, flags=re.M)
    return (("vr_press.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", ["press", "bodiless", "refused", "unoffered", "back", "turn", "guest"])
def test_press(case):
    status, output = run(build("vr_press", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("case, fault", [
    ("press", ("if (on == vr_press.hand[index].on_index)", "if (FALSE)")),
    ("press", ("now - vr_press.hand[index].on_time > VR_PRESS_AWAY", "TRUE")),
    ("press", ("FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) |\n\t\t\tFLAG",
               "FLAG(_collision_test_front_facing_surfaces_bit) |\n\t\t\tFLAG")),
    ("bodiless", ("MIN(VR_PRESS_MIDDLE * metre, device->object.bounding_sphere_radius)", "0.0f")),
    ("refused", ("device_can_change_position(controls[index]) &&", "")),
    ("refused", ("device_frontfacing(controls[index], &hand->palm, &hand->ahead) &&", "")),
    ("refused", ("hands->hand[index].empty ?", "TRUE ?")),
    ("refused", ("unit->object.parent_object_index != NONE ||", "")),
    ("unoffered", ("player->action_result == _player_action_result_touch_device &&", "")),
    ("back", ("if (vr_press.hand[index].on_time > now)", "if (FALSE)")),
    ("guest", ("TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + hand) &&", "")),
    ("guest", ("< VR_PRESS_POSED * VR_UNITS_PER_METRE", "< 9.0f")),
    ("guest", ("device_frontfacing(device_index, &palm, &pose->hand_forwards[hand])", "TRUE")),
    ("turn", ("vr_press_meets(hands, &hand->palm, &hand->ahead, vehicle_index) ||", "")),
    ("turn", ("vr_press_meets(hands, &hands->eyes, &over, vehicle_index)", "FALSE")),
    ("turn", ("!hand->empty || !hand->closed ||", "!hand->empty ||")),
    ("turn", ("MIN(vr_press.hand[index].height, hand->height)", "vr_press.hand[index].height")),
    ("turn", ("else if (!vr_press.hand[index].closed)", "else if (vr_press.hand[index].vehicle_index == NONE)")),
])
def test_negative_control(case, fault):
    status, output = run(build("vr_press", generated(fault)), case)
    assert status == CHECK_FAILED, output


def test_hands_given_every_frame():
    """The hands are given before the frame is known to be stereo: asking for that gave none, ever."""
    given = re.search(r"press\.unit_index = [^;]*;", read("port/linux/game/vr_view.c")).group(0)
    assert "stereo" not in given and "vr_view.unit_index" in given


def test_the_game_offers_it():
    """players.c offers a control touched, whatever the player looks at, and only one that can move."""
    body = re.search(r"^static void player_examine_nearby_device\(\n\tlong player_index,\n\tlong device_index\)\n\{.*?^\}",
                     read("source/game/players.c").replace("\r\n", "\n"), re.M | re.S).group(0)
    assert re.search(r"if \(\(vr_presses_device\(player->unit_index, device_index\) \|\|.*?\)\)\) &&\s+"
                     r"device_can_change_position\(device_index\)\)", body, re.S)
