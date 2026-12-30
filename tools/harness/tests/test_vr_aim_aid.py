"""A headset's hand shoots where its barrel points (source/game/aim_assist.c, vr.aim_aid)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = function(read("source/game/aim_assist.c").replace("\r\n", "\n"), "player_aim_projectile_preview")
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


def test_aid():
    status, output = run(build("vr_aim_aid", generated()), "all")
    assert status == 0, output


@pytest.mark.parametrize("fault", [
    ("if (!vr_render_shot_unaided(player->unit_index))", "if (1)"),
    ("if (!vr_render_shot_unaided(player->unit_index))", "if (0)"),
    ("target_object_index= target.object_index;", ""),
])
def test_negative_control(fault):
    status, output = run(build("vr_aim_aid", generated(fault)), "all")
    assert status == CHECK_FAILED, output


def test_the_setting_is_asked():
    view = read("port/linux/game/vr_view.c").replace("\r\n", "\n")
    assert "return !vr_view.aim_aid && vr_render_shot_from_hand(unit_index);" in function(view, "vr_render_shot_unaided")
    assert 'vr_view.aim_aid = config_boolean("vr.aim_aid");' in view
