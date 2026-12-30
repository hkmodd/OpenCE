"""The energy sword as a headset's player's weapon (port/linux/game/energy_sword.c): who holds it, and its blade."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402

CASES = ["label", "refused", "blade"]
CONTROLS = {
    "anyone": ("unit->unit.player_index != NONE &&", "", "label"),
    "always": ("energy_sword_rules() ? ENERGY_SWORD_HELD_AS", "1 ? ENERGY_SWORD_HELD_AS", "label"),
    "no-headset": ("? !vr_active() :", "? FALSE :", "refused"),
    "unseen": ("!network_vr_pose_get(unit->unit.player_index)", "FALSE", "refused"),
    "clock": ("if (time < sword->since)", "if (0)", "blade"),
    "one-way": ("(sword->out ? ENERGY_SWORD_OUT : -ENERGY_SWORD_IN)", "ENERGY_SWORD_OUT", "blade"),
}


def generated(fault=None):
    source = read("port/linux/game/energy_sword.c").replace("\r\n", "\n")
    code = "\n".join(function(source, name) for name in
                     ("energy_sword_label", "energy_sword_refused", "energy_sword_out_at"))
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("energy_sword", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("energy_sword", generated((old, new))), case)
    assert status == CHECK_FAILED, output


def test_the_hooks():
    """What the game's own sources ask: a sword let go stays, a player's unit holds it, one with no headset takes none."""
    weapons, units, players, bipeds = (read(name) for name in ("source/items/weapons.c", "source/units/units.c",
                                                               "source/game/players.c", "source/units/bipeds.c"))
    assert "if (weapon_index == NONE || energy_sword_stays(weapon_index))" in bipeds
    assert "!energy_sword_stays(weapon_index))" in weapons
    assert "energy_sword_label(object_index, weapon_label)" in units
    assert "energy_sword_refused(player->unit_index, weapon_item_index)" in players
