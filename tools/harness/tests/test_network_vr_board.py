"""The words of a ride on a foe's vehicle between a client's machine, the host and the others: the wire, whose words the
host takes, and what it answers (port/linux/game/network_vr_board.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, mutated, read, run, structure  # noqa: E402


def generated(fault=None):
    header = read('port/linux/game/network_vr_board.h')
    distributed_header = read('port/linux/game/network_distributed.h')
    distributed = read('port/linux/game/network_distributed.c')
    enums = '\n'.join([enum_with(read('source/game/game.h'), '_game_connection_local = 0'),
                       enum_with(distributed_header, '_distributed_message_vr_board_up'),
                       enum_with(distributed_header, '_distributed_to_host,'), enum_with(header, '_network_vr_board_on')]) + '\n'
    source = read('port/linux/game/network_vr_board.c').replace('\r\n', '\n')
    code = '\n'.join(re.findall(r'^#define NETWORK_VR_BOARD_\w+ .*$', header, re.M) +
                     [structure(header, 'network_vr_board'),
                      structure(distributed_header, 'distributed_vector'),
                      structure(distributed_header, 'distributed_message_header'),
                      function(distributed, 'distributed_vector_pack'),
                      function(distributed, 'distributed_vector_unpack'),
                      source[source.index('/* ---------- constants */'):]])
    if fault:
        code = mutated(code, *fault)
    return (('enums.inc', enums), ('under_test.inc', code))


@pytest.mark.parametrize('case', ['wire', 'host', 'client', 'untrusted'])
def test_case(case):
    status, output = run(build('network_vr_board', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('game_connection() == _game_connection_network_client &&', ''), 'wire'),
    (('game_connection() == _game_connection_network_server &&', ''), 'wire'),
    (('if (!network_vr_server() || !unit ||', 'if (!unit ||'), 'wire'),
    (('\t\t!distributed_machine_has_player(machine_index, player_index))', '\t\tFALSE)'), 'host'),
    (('_network_vr_board_off, word.vehicle_index, 0, word.count,', '_network_vr_board_off, word.vehicle_index, 0, 0,'), 'host'),
    (('else if (word.what == _network_vr_board_on)', 'else'), 'host'),
    (('network_vr_pose_get(unit->unit.player_index) &&', ''), 'host'),
    (('unit->object.parent_object_index == NONE &&', ''), 'host'),
    (('!TEST_FLAG(unit->object.damage_flags, _object_dead_bit) &&', ''), 'host'),
    (('word->what != _network_vr_board_seat && unit', 'unit'), 'host'),
    (('.tries >= NETWORK_VR_BOARD_TRIES &&', '.tries >= 9999 &&'), 'host'),
    (('NETWORK_VR_BOARD_TRIES && word.what != _network_vr_board_off)', 'NETWORK_VR_BOARD_TRIES)'), 'host'),
    (('\tif (word->what == _network_vr_board_off)\n', '\tif (0)\n'), 'host'),
    (('player->local_player_index != NONE, &word', 'FALSE, &word'), 'client'),
    (('\t\t!unit_try_and_get(player->unit_index))\n', '\t\tFALSE)\n'), 'client'),
    (('entry.player_index >= MAXIMUM_TRACKED_PLAYERS || entry.what >= NUMBER_OF_NETWORK_VR_BOARD_WORDS ||', ''), 'untrusted'),
    (('!distributed_object_index_valid(entry.vehicle_index) ||', ''), 'untrusted'),
])
def test_negative_control(fault, case):
    status, output = run(build('network_vr_board', generated(fault)), case)
    assert status == CHECK_FAILED, output


def test_a_build_with_no_headset_has_stand_ins():
    """network_vr_board.c is in every build; the ride is not"""
    stand_ins = read('port/linux/include/halo_vr.h')
    for name in ('vr_board_guest', 'vr_board_told'):
        assert '#define %s(' % name in stand_ins


def test_the_netcode_routes_them():
    """up from a client's machine, down from the host, both with their size, over the stream"""
    distributed = read('port/linux/game/network_distributed.c')
    up = distributed.index('network_vr_board_handle_up(machine_index, entries, header.count, distributed_handling_stream_message);')
    assert 'case _distributed_message_vr_board_up:' in distributed[up - 120:up]
    down = distributed.index('network_vr_board_handle_down(entries, header.count, !network_connection_last_read_was_unreliable());')
    assert 'case _distributed_message_vr_board_down:' in distributed[down - 120:down]
    assert distributed.count('case _distributed_message_vr_board_up:') == 4
    assert distributed.count('case _distributed_message_vr_board_down:') == 3
    assert '!vr_board_rides(unit_index, NONE) &&' in distributed and 'if (vr_board_settles(unit_index))' in distributed
