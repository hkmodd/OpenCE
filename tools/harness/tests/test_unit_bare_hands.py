"""A headset's player's unit is posed unarmed while their hands are bare (source/units/units.c)."""

import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    units = read("source/units/units.c").replace("\r\n", "\n")
    code = function(units, "unit_get_current_weapon_label") + "\n" + function(units, "unit_hands_changed")
    if fault:
        code = mutated(code, *fault)
    return (("under_test.inc", code),)


@pytest.mark.parametrize("case", ["flat", "bared", "unlabelled"])
def test_case(case):
    status, output = run(build("unit_bare_hands", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("fault,case", [
    ((" || network_vr_body_bare(unit_index)", ""), "bared"),
    (("(!network_vr_bodies() && unit_index!=unit_hands_bared) ||", ""), "flat"),
    (("!network_vr_bodies() && unit_index!=unit_hands_bared", "!network_vr_bodies()"), "bared"),
    (("unit_hands_bared==unit_index)\n\t\tunit_hands_bared = NONE;", "unit_hands_bared==unit_index)\n\t\t;"), "bared"),
    (("unit->unit.player_index==NONE ||", ""), "bared"),
    (("weapon_label[0]=='\\0' || ", ""), "unlabelled"),
])
def test_negative_control(fault, case):
    status, output = run(build("unit_bare_hands", generated(fault)), case)
    assert status == CHECK_FAILED, output
