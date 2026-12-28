"""By whose rules a headset's player plays, failing closed in a network game, and the melee by the hand: what it
touched as it struck, kept until the blow, at once by a VR server's rules alone (port/linux/game/vr_view.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run


def generated(fault=None):
    view = read('port/linux/game/vr_view.c').replace('\r\n', '\n')
    code = '\n'.join(function(view, name) for name in (
        'vr_rules_active', 'vr_melee_latch', 'vr_strike_kept', 'vr_struck', 'vr_render_melee_point', 'vr_render_hand_strike',
        'vr_render_strike_at_once'))
    if fault:
        code = mutated(code, *fault)
    return (('under_test.inc', code),)


@pytest.mark.parametrize('case', ['rules', 'closed', 'melee', 'latch'])
def test_case(case):
    status, output = run(build('vr_rules', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('return game && TEST_FLAG', 'return !game || TEST_FLAG'), 'closed'),
    (('return vr_struck(unit_index) && vr_rules_active();', 'return vr_struck(unit_index);'), 'melee'),
    ((' && unit_index == vr_view.unit_index;', ';'), 'melee'),
    (('vr_input_melee_hand() >= 0 &&', '1 &&'), 'melee'),
    (('return vr_strike_kept() && vr_view.stereo &&', 'return vr_strike_kept() &&'), 'latch'),
    (('vr_input_melee_hand() != vr_view.main_hand', 'FALSE'), 'melee'),
    (('if (strikes == vr_view.strikes)', 'if (0)'), 'latch'),
    (('vr_view.strikes = strikes;', ';'), 'latch'),
    (('(short)(hand != vr_view.main_hand)', '0'), 'melee'),
    (('vr_view.strike = vr_view.touch[hand];', ';'), 'latch'),
    (('\tvr_melee_latch();\n\treturn', '\treturn'), 'latch'),
    (('game_connection() == _game_connection_film_playback ||', '0 ||'), 'rules'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_rules', generated(fault)), case)
    assert status == CHECK_FAILED, output
