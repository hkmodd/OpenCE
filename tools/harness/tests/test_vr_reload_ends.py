"""A reload done by hand ends with the hand, in a campaign alone (port/linux/game/vr_view.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    view = read("port/linux/game/vr_view.c").replace("\r\n", "\n")
    code = re.search(r"^#define VR_RELOAD_SOONEST .*\n", view, re.M).group(0) + function(view, "vr_player_reload_ends")
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


def test_ends():
    status, output = run(build("vr_reload_ends", generated()), "all")
    assert status == 0, output


@pytest.mark.parametrize("fault", [
    ("game_connection() != _game_connection_local", "0"),
    ("game_engine_running()", "0"),
    ("elapsed < VR_RELOAD_SOONEST * whole", "0"),
    ("weapon_index != vr_held_weapon()", "0"),
    ("return reload.done;", "return TRUE;"),
    ("if (vr_magazine_shell_ends(elapsed", "if (0 && vr_magazine_shell_ends(elapsed"),
])
def test_negative_control(fault):
    status, output = run(build("vr_reload_ends", generated(fault)), "all")
    assert status == CHECK_FAILED, output
