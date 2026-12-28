"""A walk goes where the player looks, whatever the weapon does (port/linux/game/vr_view.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = function(read("port/linux/game/vr_view.c").replace("\r\n", "\n"), "vr_player_control_throttle")
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


def test_straight():
    status, output = run(build("vr_straight", generated()), "all")
    assert status == 0, output


@pytest.mark.parametrize("fault", [
    ("since = vr_wrap_angle(vr_input_moved_since());", "since = 0.0f;"),
    ("ahead *= across / onward;", ";"),
    ("ahead * length / straight", "ahead"),
    ("((struct biped_datum *)unit)->biped.crouch", "0.0f"),
    ("!vr_view.hand_aiming ||", ""),
])
def test_negative_control(fault):
    status, output = run(build("vr_straight", generated(fault)), "all")
    assert status == CHECK_FAILED, output
