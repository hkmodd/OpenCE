"""A headset's player's grenade thrown with the arm (source/units/units.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = function(read('source/units/units.c'), 'unit_throw_grenade_by_hand')
    if fault:
        code = mutated(code, *fault)
    return (('states.inc', enum_with(read('source/units/units.h'), '_unit_state_throw_grenade')),
            ('under_test.inc', code))


@pytest.mark.parametrize('case', ['throws', 'cannot'])
def test_case(case):
    status, output = run(build('unit_throw_by_hand', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('unit->unit.current_grenade_index = (char)thrown_type;', ''), 'throws'),
    (('unit->unit.current_grenade_index = (char)grenade_type;', ''), 'throws'),
    (('release(unit_index, FALSE)', 'release(unit_index, TRUE)'), 'throws'),
    (('throwing_effect.index != NONE', 'throwing_effect.index != 0'), 'throws'),
    (('\tcase _unit_state_dying:\n', ''), 'cannot'),
    (('unit->unit.parent_seat_index != NONE ||', ''), 'cannot'),
    (('weapon_prevents_grenade_throwing(weapon_index)', 'FALSE'), 'cannot'),
])
def test_negative_control(fault, case):
    status, output = run(build('unit_throw_by_hand', generated(fault)), case)
    assert status == CHECK_FAILED, output
