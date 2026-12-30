"""A vehicle got in by a headset's player's hand: its reach of a seat, near it or stretched out toward it, and the seat
chosen by it (port/linux/game/vr_view.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run


def generated(fault=None):
    view = read('port/linux/game/vr_view.c').replace('\r\n', '\n')
    code = '\n'.join(re.findall(r'^#define VR_BOARD_\w+ .*$', view, re.M) +
                     [function(view, name) for name in ('vr_board_miss', 'vr_board_hand_empty', 'vr_board_distance')])
    if fault:
        code = mutated(code, *fault)
    return (('under_test.inc', code),)


@pytest.mark.parametrize('case', ['near', 'stretched', 'seat', 'whose'])
def test_case(case):
    status, output = run(build('vr_board', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('if (!vr_view.grip_valid[hand])', 'if (0)'), 'near'),
    (('along < VR_BOARD_STRETCH * vr_player_metre', 'along < 0.0f'), 'stretched'),
    (('apart > VR_BOARD_FAR * vr_player_metre', '0'), 'stretched'),
    (('return off < VR_BOARD_OFF * vr_player_metre ?', 'return 1 ?'), 'stretched'),
    (('off + apart * VR_BOARD_NEARER', 'off'), 'seat'),
    (('miss * VR_BOARD_FIRST', 'distance'), 'seat'),
    (('unit_index != vr_view.unit_index', '0'), 'whose'),
    (('network_game_distributed_client()', '0'), 'whose'),
    (('vr_board_hand_empty(hand) ?', '1 ?'), 'whose'),
    (('vr_input_grenade_held(hand) ||', ''), 'whose'),
    (('vr_input_catch_held(hand) ||', ''), 'whose'),
    (('|| vr_input_helmet()->held[hand])', ')'), 'whose'),
    (('&& !vr_input_magazine_held(NULL)', ''), 'whose'),
    (('&& !vr_weapon_hands();', ';'), 'whose'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_board', generated(fault)), case)
    assert status == CHECK_FAILED, output
