"""The headsets' players' poses in a VR server's game: the wire, the poses fit to take, the host taking only the
sending machine's own player's and sending it on, a client keeping the others' (port/linux/game/network_vr.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, inline, mutated, read, run, structure  # noqa: E402


def generated(fault=None):
    header = read('port/linux/game/network_vr.h')
    distributed_header = read('port/linux/game/network_distributed.h')
    distributed = read('port/linux/game/network_distributed.c')
    enums = '\n'.join([enum_with(read('source/game/game.h'), '_game_connection_local = 0'),
                       enum_with(distributed_header, '_distributed_message_vr_pose_up'),
                       enum_with(distributed_header, '_distributed_to_host,'),
                       enum_with(read('source/networking/network_game_manager.h'),
                                 '_network_game_port_vr_rules_bit'),
                       enum_with(read('source/units/units.h'), 'MAXIMUM_WEAPONS_PER_UNIT = 4'),
                       enum_with(read('source/units/units.h'), '_unit_add_weapon_normal = 0'),
                       enum_with(read('source/physics/collisions.h'),
                                 '_collision_test_front_facing_surfaces_bit = 0')]) + '\n'
    source = read('port/linux/game/network_vr.c')
    hands = read('port/linux/game/network_vr_hands.c').replace('\r\n', '\n')
    code = '\n'.join([enum_with(header, '_network_vr_pose_left_hand_bit'),
                      structure(read('port/linux/game/network_vr_hands.h'), 'network_vr_fingers'),
                      '#define NETWORK_VR_THUMB_PLACES 4', structure(header, 'network_vr_pose'),
                      hands[hands.index('/* ---------- constants */'):hands.index('#ifndef HALO_GLES')]] +
                     re.findall(r'^#define NETWORK_VR_\w+ .*$', header, re.M) +
                     [structure(distributed_header, 'distributed_vector'),
                      structure(distributed_header, 'distributed_message_header'),
                      function(distributed, 'distributed_axes_make_valid'),
                      function(distributed, 'distributed_vector_pack'),
                      function(distributed, 'distributed_vector_unpack'),
                      function(distributed, 'distributed_unit_vector_unpack'),
                      inline(read('source/math/real_math.h'), 'subtract_vectors3d'),
                      inline(read('source/math/real_math.h'), 'dot_product3d'),
                      inline(read('source/math/real_math.h'), 'vector_from_points3d'),
                      inline(read('source/math/real_math.h'), 'magnitude_squared3d'),
                      inline(read('source/math/real_math.h'), 'distance_squared3d'),
                      source[source.index('#define NETWORK_VR_PLACE_SCALE'):]])
    if fault:
        code = mutated(code, *fault)
    return (('enums.inc', enums), ('under_test.inc', code))


@pytest.mark.parametrize('case', ['wire', 'fingers', 'valid', 'host', 'send', 'client', 'drop', 'four', 'run', 'waits', 'dark', 'throw', 'thrown',
                                  'melee', 'grab'])
def test_case(case):
    status, output = run(build('network_vr', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('return place <= NETWORK_VR_THUMB_PLACES;', 'return TRUE;'), 'fingers'),
    (('(value > 0.0f ? MIN(value, 1.0f) : 0.0f)', '(value)'), 'fingers'),
    (('fingers->thumb_place >= 0 && fingers->thumb_place < NETWORK_VR_THUMB_PLACES ?', 'TRUE ?'), 'fingers'),
    (('(fingers->free ? FLAG(_network_vr_fingers_free_bit) : 0)', '0'), 'fingers'),
    (('if (network_vr_pose_unpack(&entry, &pose) && network_vr_pose_take(player_index, game_time, &pose))',
      'if ((network_vr_pose_unpack(&entry, &pose), 1) && network_vr_pose_take(player_index, game_time, &pose))'), 'fingers'),
    (('if (network_vr_pose_unpack(&entry, &pose))\n', 'if (network_vr_pose_unpack(&entry, &pose) || 1)\n'), 'fingers'),
    (('\tif ((network_vr_poses[player_index].time != NONE &&\n\t\tnetwork_vr_poses[player_index].taken_time == '
      'game_time_get()) ||\n\t\tgame_time > game_time_get() + NETWORK_VR_AHEAD)\n\t{\n\t\treturn;\n\t}\n', ''), 'host'),
    (('\t\tgame_time > game_time_get() + NETWORK_VR_AHEAD)', '\t\tFALSE)'), 'host'),
    (('\t\t\tSET_FLAG(sent.flags, _network_vr_pose_left_hand_bit + hand, FALSE);\n', ''), 'send'),
    (('if (count != 1 || !stream || !network_vr_server())\n\t\treturn;\n\tcsmemcpy(&entry, entries, sizeof(entry));\n'
      '\tif (entry.player_index >= MAXIMUM_TRACKED_PLAYERS || entry.flags',
      'if (count != 1 || !network_vr_server())\n\t\treturn;\n\tcsmemcpy(&entry, entries, sizeof(entry));\n'
      '\tif (entry.player_index >= MAXIMUM_TRACKED_PLAYERS || entry.flags'), 'grab'),
    (('!distributed_machine_has_player(machine_index, entry.player_index))\n\t{\n\t\treturn;\n\t}\n\thand =',
      'FALSE)\n\t{\n\t\treturn;\n\t}\n\thand ='), 'grab'),
    (('entry.flags >= FLAG(NUMBER_OF_NETWORK_VR_GRAB_BITS) ||', ''), 'grab'),
    (('if (!network_vr_pull_sight(&eyes, weapon_index, player->unit_index))', 'if (FALSE)'), 'grab'),
    (('dot_product3d(&to_seen, &to_seen) > NETWORK_VR_PULL_REACH * NETWORK_VR_PULL_REACH)',
      'dot_product3d(&to_seen, &to_seen) > 1.0e9f)'), 'grab'),
    (('\t\tif (pulled)\n\t\t{\n\t\t\tpoint_from_line3d', '\t\tif (TRUE)\n\t\t{\n\t\t\tpoint_from_line3d'), 'grab'),
    (('(pulled ? FLAG(_network_vr_grab_pulled_bit) : 0)', '0'), 'grab'),
    (('if (network_vr_segment_distance_squared(&grip, &butt, &muzzle) >',
      'if (distance_squared3d(&grip, &item->object.position) >'), 'grab'),
    (('NETWORK_VR_GRAB_REACH * NETWORK_VR_GRAB_REACH)', '4.0f * NETWORK_VR_GRAB_REACH * NETWORK_VR_GRAB_REACH)'), 'grab'),
    (('if (hand != main_hand ? pose->off_slot != lay :\n\t\t\tTEST_FLAG(pose->flags, _network_vr_pose_bare_bit) ? '
      'lay != NONE :\n\t\t\tlay == NONE || (lay != unit->unit.current_weapon_index && '
      'lay != unit->unit.desired_weapon_index))',
      'if (main_hand < 0)'),
     'grab'),
    (('now - network_vr_grab_times[player_index] < NETWORK_VR_GRAB_TICKS))', 'FALSE))'), 'grab'),
    (('(lay == NONE && unit_get_weapon_count(player->unit_index) >= MAXIMUM_WEAPONS_PER_UNIT) ||', ''), 'grab'),
    (('(lay == NONE && unit_get_weapon_count(', '(unit_get_weapon_count('), 'grab'),
    (('if (!added && object_try_and_get(old_index))', 'if (FALSE)'), 'grab'),
    (('object_set_position(old_index, &position, &forward, &up);', ';'), 'grab'),
    (('message.entry.lay = (word)(lay + 1);', ';'), 'grab'),
    (('if (!item || item->object.parent_object_index != NONE ||', 'if (!item ||'), 'grab'),
    (('!TEST_FLAG(item->object.flags, _object_connected_to_map_bit) ||', ''), 'grab'),
    (('unit_add_weapon_to_inventory(player->unit_index, weapon_index, _unit_add_weapon_normal)',
      'unit_add_weapon_to_inventory(player->unit_index, weapon_index, 1)'), 'grab'),
    (('if (player->local_player_index == NONE)\n\t\tnetwork_distributed_player_picked_up', 'network_distributed_player_picked_up'),
     'grab'),
    (('_game_connection_network_client && network_vr_server())\n\t{\n\t\tcsmemset(&message, 0, sizeof(message));\n'
      '\t\tmessage.entry.player_index = (byte)player_index;\n\t\tmessage.entry.flags',
      '_game_connection_network_client)\n\t{\n\t\tcsmemset(&message, 0, sizeof(message));\n'
      '\t\tmessage.entry.player_index = (byte)player_index;\n\t\tmessage.entry.flags'), 'grab'),
    (('_distributed_message_vr_grab, 1, sizeof(message), _distributed_to_host_reliably);',
      '_distributed_message_vr_grab, 1, sizeof(message), _distributed_to_host);'), 'grab'),
    (('message.entry.flags = (byte)((hand == 0 ? FLAG(_network_vr_grab_left_hand_bit) : 0) |',
      'message.entry.flags = (byte)(0 |'), 'grab'),
    (('!distributed_machine_has_player(machine_index, player_index)', 'FALSE'), 'host'),
    (('if (count != 1 || !network_vr_server())', 'if (count != 1)'), 'host'),
    (('machines[index] != from_machine_index && ', ''), 'host'),
    (('time <= network_vr_poses[player_index].time', 'time < network_vr_poses[player_index].time'), 'host'),
    (('> NETWORK_VR_HEAD_REACH * NETWORK_VR_HEAD_REACH', '> 4.0f * NETWORK_VR_HEAD_REACH * NETWORK_VR_HEAD_REACH'),
     'valid'),
    (('NETWORK_VR_HAND_REACH * NETWORK_VR_HAND_REACH ||', '4.0f * NETWORK_VR_HAND_REACH * NETWORK_VR_HAND_REACH ||'),
     'valid'),
    (('pose->flags >= FLAG(NUMBER_OF_NETWORK_VR_POSE_BITS) ||', ''), 'valid'),
    (('pose->off_slot >= MAXIMUM_WEAPONS_PER_UNIT ||', 'pose->off_slot > MAXIMUM_WEAPONS_PER_UNIT ||'), 'valid'),
    (('pose->off_slot < NONE ||', ''), 'valid'),
    (('!(pose->off_trigger >= 0.0f && pose->off_trigger <= 1.0f)', 'pose->off_trigger > 1.0f'), 'valid'),
    (('PIN(pose->off_trigger, 0.0f, 1.0f) * 255.0f', 'pose->off_trigger * 255.0f'), 'wire'),
    (('\tpose->off_slot = entry->off_slot;\n', ''), 'wire'),
    (('if (!TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + hand))\n\t\t\tcontinue;', ''), 'wire'),
    (('time == network_vr_sent_time ||', ''), 'send'),
    (('distributed_player_is_local(distributed_player_from_byte(entry.player_index))', 'FALSE'), 'client'),
    (('age <= NETWORK_VR_POSE_TICKS ?', 'TRUE ?'), 'client'),
    (('.taken_time = game_time_get();', '.taken_time = time;'), 'client'),
    (('if (count != 1 || !stream || !network_vr_server())\n\t\treturn;\n\tcsmemcpy(&entry, entries, sizeof(entry));\n'
      '\tif (entry.player_index >= MAXIMUM_TRACKED_PLAYERS || entry.slot',
      'if (count != 1 || !network_vr_server())\n\t\treturn;\n\tcsmemcpy(&entry, entries, sizeof(entry));\n'
      '\tif (entry.player_index >= MAXIMUM_TRACKED_PLAYERS || entry.slot'), 'drop'),
    (('!distributed_machine_has_player(machine_index, entry.player_index))\n\t{\n\t\treturn;\n\t}\n'
      '\tdistributed_vector_unpack(&entry.velocity, NETWORK_VR_VELOCITY_SCALE, &velocity);\n\tif (network_vr_drop_weapon',
      'FALSE)\n\t{\n\t\treturn;\n\t}\n'
      '\tdistributed_vector_unpack(&entry.velocity, NETWORK_VR_VELOCITY_SCALE, &velocity);\n\tif (network_vr_drop_weapon'),
     'drop'),
    (('if (count != 1 || !stream || !network_vr_server())\n\t\treturn;\n\tcsmemcpy(&entry, entries, sizeof(entry));\n'
      '\tif (entry.player_index >= MAXIMUM_TRACKED_PLAYERS || entry.slot',
      'if (count != 1 || !stream)\n\t\treturn;\n\tcsmemcpy(&entry, entries, sizeof(entry));\n'
      '\tif (entry.player_index >= MAXIMUM_TRACKED_PLAYERS || entry.slot'), 'drop'),
    (('|| slot == unit->unit.current_weapon_index)\n\t\t\treturn FALSE;', ')\n\t\t\treturn FALSE;'), 'drop'),
    (('message.entry.slot = (byte)(slot + 1);', 'message.entry.slot = (byte)slot;'), 'drop'),
    (('(network_vr_server() || vr_rules_active())))\n\t{\n\t\tnetwork_vr_drop_weapon',
      'network_vr_server()))\n\t{\n\t\tnetwork_vr_drop_weapon'), 'drop'),
    (('(network_vr_server() || vr_rules_active())))\n\t{\n\t\tnetwork_vr_drop_weapon',
      'TRUE))\n\t{\n\t\tnetwork_vr_drop_weapon'), 'drop'),
    (('(network_vr_server() || vr_rules_active())))\n\t{\n\t\tif (network_vr_throw_take',
      'network_vr_server()))\n\t{\n\t\tif (network_vr_throw_take'), 'throw'),
    (('return network_vr_server() && network_vr_pose_get(unit->unit.player_index) != NULL &&\n'
      '\t\tTEST_FLAG(network_vr_pose_get(unit->unit.player_index)->flags, _network_vr_pose_places_bit);',
      'return network_vr_server();'), 'four'),
    (('TEST_FLAG(network_vr_pose_get(unit->unit.player_index)->flags, _network_vr_pose_places_bit);',
      'TRUE;'), 'four'),
    (('\tif (distributed_player_is_local(unit->unit.player_index))\n\t\treturn vr_render_carries_four(unit_index);\n', ''),
     'four'),
    (('pose = network_vr_server() ? network_vr_pose_get(unit->unit.player_index) : NULL;\n\treturn',
      'pose = network_vr_pose_get(unit->unit.player_index);\n\treturn'), 'run'),
    (('pose = network_vr_server() ? network_vr_pose_get(unit->unit.player_index) : NULL;\n\tif',
      'pose = network_vr_pose_get(unit->unit.player_index);\n\tif'), 'dark'),
    (('!= weapon_index)\n\t\tleft = !left;', '!= weapon_index)\n\t\t;'), 'dark'),
    (('left ? _network_vr_pose_left_dark_bit :', '!left ? _network_vr_pose_left_dark_bit :'), 'dark'),
    (('return vr_sword_dark(weapon_index) != 0;', 'return FALSE;'), 'dark'),
    (('\t\treturn vr_player_run(unit_index, airborne);\n', '\t\treturn 1.0f;\n'), 'run'),
    (('\tpose->run = (real)entry->run / 255.0f;\n', ''), 'run'),
    ((' || !(pose->run >= 0.0f && pose->run <= 1.0f))', ')'), 'valid'),
    (('if (!unit || unit->unit.player_index == NONE || unit->object.parent_object_index != NONE)',
      'if (!unit || unit->unit.player_index == NONE)'), 'waits'),
    (('->flags, _network_vr_pose_reload_waits_bit);', '->flags, _network_vr_pose_places_bit);'), 'waits'),
    (('return network_vr_server() && network_vr_pose_get(unit->unit.player_index) != NULL &&\n'
      '\t\tTEST_FLAG(network_vr_pose_get(unit->unit.player_index)->flags, _network_vr_pose_reload_waits_bit);',
      'return network_vr_pose_get(unit->unit.player_index) != NULL &&\n'
      '\t\tTEST_FLAG(network_vr_pose_get(unit->unit.player_index)->flags, _network_vr_pose_reload_waits_bit);'), 'waits'),
    (('\t\treturn vr_render_reload_waits(unit_index);\n', '\t\treturn FALSE;\n'), 'waits'),
    (('if (!unit || unit->object.parent_object_index != NONE ||', 'if (!unit ||'), 'drop'),
    (('now - network_vr_drop_times[player_index] < NETWORK_VR_DROP_TICKS', 'FALSE'), 'drop'),
    (('if (!(speed <= NETWORK_VR_DROP_SPEED))', 'if (0)'), 'drop'),
    (('_game_connection_network_client && network_vr_server())\n\t{\n\t\tcsmemset(&message, 0, sizeof(message));\n'
      '\t\tmessage.entry.player_index = (byte)player_index;\n\t\tmessage.entry.slot',
      '_game_connection_network_client)\n\t{\n\t\tcsmemset(&message, 0, sizeof(message));\n'
      '\t\tmessage.entry.player_index = (byte)player_index;\n\t\tmessage.entry.slot'), 'drop'),
    (('_distributed_message_vr_drop, 1, sizeof(message), _distributed_to_host_reliably);',
      '_distributed_message_vr_drop, 1, sizeof(message), _distributed_to_host);'), 'drop'),
    (('network_vr_throw_done(player_index);\n\tgame_speed', 'game_speed'), 'throw'),
    (('age > NETWORK_VR_THROW_TICKS ||', 'age > 4 * NETWORK_VR_THROW_TICKS ||'), 'throw'),
    (('if (!pose || !TEST_FLAG(pose->flags, _network_vr_pose_strike_bit))', 'if (!pose)'), 'melee'),
    (('_network_vr_pose_strike_surface_bit) != 0;', '_network_vr_pose_strike_bit) != 0;'), 'melee'),
    (('&pose->strike, 1.0f, point);', '&pose->hands[1], 1.0f, point);'), 'melee'),
    (('(TEST_FLAG(pose->flags, _network_vr_pose_strike_bit) &&\n\t\t\t!(network_vr', '(1 &&\n\t\t\t!(network_vr'), 'melee'),
    (('(TEST_FLAG(pose->flags, _network_vr_pose_strike_bit) &&\n\t\t\t!(network_vr', '(0 &&\n\t\t\t!(network_vr'), 'melee'),
    (('\t\tSET_FLAG(sent.flags, _network_vr_pose_strike_bit, FALSE);', '\t\t;'), 'melee'),
    (('distributed_vector_unpack(&entry->strike,', 'distributed_vector_unpack(&entry->head,'), 'wire'),
    (('MIN(speed / NETWORK_VR_THROW_FULL, NETWORK_VR_THROW_MOST)', '(speed / NETWORK_VR_THROW_FULL)'), 'throw'),
    (('MIN(speed / NETWORK_VR_THROW_FULL,', 'MIN(speed * 1.4f,'), 'throw'),
    (('if (reach > NETWORK_VR_HAND_REACH)', 'if (0)'), 'throw'),
    (('!(speed <= 1e3f) || !(reach <= 1e3f)', 'speed > 1e3f || reach > 1e3f'), 'throw'),
    (('&eyes, &offset, unit_index, &collision))', '&eyes, &offset, unit_index, &collision) && 0)'), 'throw'),
    (('if (!stream || count != 1 || !network_vr_server())', 'if (count != 1 || !network_vr_server())'), 'throw'),
    (('if (!stream || count != 1 || !network_vr_server())', 'if (!stream || !network_vr_server())'), 'throw'),
    (('if (!stream || count != 1 || !network_vr_server())', 'if (!stream || count != 1)'), 'throw'),
    (('!distributed_machine_has_player(machine_index, entry.player_index))\n\t{\n\t\treturn;\n\t}\n'
      '\tdistributed_vector_unpack(&entry.velocity, NETWORK_VR_VELOCITY_SCALE, &velocity);\n'
      '\tdistributed_vector_unpack(&entry.offset',
      'FALSE)\n\t{\n\t\treturn;\n\t}\n'
      '\tdistributed_vector_unpack(&entry.velocity, NETWORK_VR_VELOCITY_SCALE, &velocity);\n'
      '\tdistributed_vector_unpack(&entry.offset'), 'throw'),
    (('\t\t/* (thrown here too, at once: the host\'s word comes later) */\n\t\tnetwork_vr_throw_take(player_index, velocity, offset, type);\n',
      ''), 'throw'),
    (('_distributed_message_vr_throw, 1, sizeof(message), _distributed_to_host_reliably);',
      '_distributed_message_vr_throw, 1, sizeof(message), _distributed_to_host);'), 'throw'),
    (('\t\t\tnetwork_vr_throw_relay(player_index);\n\t}\n\telse if (game_connection() == '
      '_game_connection_network_client && network_vr_server())',
      '\t\t\tnetwork_vr_throw_relay(player_index);\n\t}\n\telse if (game_connection() == '
      '_game_connection_network_client)'), 'throw'),
    (('now - thrown->time > NETWORK_VR_THROW_WAIT)', 'now - thrown->time > 99)'), 'thrown'),
    (('(now < thrown->time || ', '('), 'thrown'),
    (('now - last >= NETWORK_VR_THROW_APART)', 'now - last >= 0)'), 'thrown'),
    (('last = network_vr_throws[player_index].thrown_times[0];', 'last = network_vr_throws[player_index].thrown_times[1];'), 'thrown'),
    (('\tif (thrown[0].time != NONE)\n\t\tthrown++;\n', ''), 'thrown'),
    (('.waiting[network_vr_throws[player_index].waiting[1].time != NONE];', '.waiting[0];'), 'thrown'),
    (('\twhile (network_vr_throw_late(', '\twhile (0 && network_vr_throw_late('), 'thrown'),
    (('speed < NETWORK_VR_THROW_FALLS ? 1.0f :', '0 ? 1.0f :'), 'throw'),
    (('type < 0 || type >= NUMBER_OF_UNIT_GRENADE_TYPES)', 'type < 0)'), 'thrown'),
    (('if (!network_vr_server() || !stream || count != 1)', 'if (!network_vr_server() || count != 1)'), 'thrown'),
    (('if (!network_vr_server() || !stream || count != 1)', 'if (!stream || count != 1)'), 'thrown'),
    (('if (player == NONE || distributed_player_is_local(player))', 'if (player == NONE)'), 'thrown'),
    (('if (network_vr_throw_take(entry.player_index, &velocity, &offset, entry.type))\n\t\t',
      'if (network_vr_throw_take(entry.player_index, &velocity, &offset, entry.type), 1)\n\t\t'), 'thrown'),
    (('grenade_counts[*type] <= 0 && (game_connection()', 'grenade_counts[*type] <= 0 && (1 || game_connection()'), 'thrown'),
    (('grenade_counts[*type] <= 0 && (game_connection()', 'grenade_counts[*type] < 0 && (game_connection()'), 'thrown'),
])
def test_negative_control(fault, case):
    status, output = run(build('network_vr', generated(fault)), case)
    assert status == CHECK_FAILED, output


def test_run_is_the_headsets():
    """what a pose can say is as fast as the arms can go"""
    most = float(re.search(r'#define NETWORK_VR_RUN ([\d.]+)f', read('port/linux/game/network_vr.h')).group(1))
    fastest = float(re.search(r'#define VR_RUN_SPRINT ([\d.]+)f', read('port/linux/include/vr_run.h')).group(1))
    assert abs(fastest - 1.0 - most) < 1e-6
