"""A client's fist and energy sword in a VR server's game: the wire, what the host deals of them, how hard, and what it
refuses (port/linux/game/network_vr_blow.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, inline, mutated, read, run, structure  # noqa: E402


def generated(fault=None):
    header = read('port/linux/game/network_vr_blow.h')
    distributed_header = read('port/linux/game/network_distributed.h')
    distributed = read('port/linux/game/network_distributed.c')
    math = read('source/math/real_math.h')
    pose = read('port/linux/game/network_vr.h')
    enums = '\n'.join([enum_with(read('source/game/game.h'), '_game_connection_local = 0'),
                       enum_with(distributed_header, '_distributed_message_vr_blow'),
                       enum_with(distributed_header, '_distributed_to_host,'),
                       enum_with(read('source/physics/collisions.h'), '_collision_test_front_facing_surfaces_bit = 0'),
                       enum_with(pose, '_network_vr_pose_left_hand_bit'),
                       structure(read('port/linux/game/network_vr_hands.h'), 'network_vr_fingers'), structure(pose, 'network_vr_pose')]) + '\n'
    source = read('port/linux/game/network_vr_blow.c').replace('\r\n', '\n')
    fist = read('port/linux/include/vr_fist.h') + '\n' + \
        read('port/linux/src/vr_fist.c').replace('\r\n', '\n').replace('#include "vr_fist.h"', '')
    code = '\n'.join(re.findall(r'^#define NETWORK_VR_BLOW_\w+ .*$', header, re.M) +
                     [structure(header, 'network_vr_blow'),
                      structure(distributed_header, 'distributed_vector'),
                      structure(distributed_header, 'distributed_message_header'),
                      function(distributed, 'distributed_vector_pack'),
                      function(distributed, 'distributed_vector_unpack'),
                      inline(math, 'vector_from_points3d'), inline(math, 'magnitude_squared3d'),
                      inline(math, 'distance_squared3d'), inline(math, 'dot_product3d'), fist,
                      source[source.index('/* ---------- constants */'):]])
    if fault:
        code = mutated(code, *fault)
    return (('enums.inc', enums), ('under_test.inc', code))


@pytest.mark.parametrize('case', ['wire', 'fist', 'blade', 'refused', 'glass', 'flood', 'purse', 'untrusted'])
def test_case(case):
    status, output = run(build('network_vr_blow', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('if (speed > NETWORK_VR_BLOW_FASTEST && !blow->blade)', 'if (0)'), 'wire'),
    (('return network_vr_server();', 'return TRUE;'), 'wire'),
    (('network_vr_blow_at_player(blow.object_index))', '0)'), 'fist'),
    (('	if (!refused && !blow.blade && network_vr_blow_at_player(blow.object_index))\n		blows = vr_fist_on_player(blows);\n	if (!refused && !network_vr_blow_paid(entry.player_index, blows))\n		refused = "too many";\n', '	if (!refused && !network_vr_blow_paid(entry.player_index, blows))\n		refused = "too many";\n	if (!blow.blade)\n		blows = vr_fist_on_player(blows);\n'), 'purse'),
    (('return unit && unit->unit.player_index != NONE;', 'return unit != NULL;'), 'fist'),
    (('blade || infection_melee_multiplier(unit_index) != 1.0f ? NONE :', 'TRUE ? NONE :'), 'fist'),
    (('blade || infection_melee_multiplier(unit_index) != 1.0f ? NONE :', 'blade ? NONE :'), 'fist'),
    (('if (!pane && infection_unit_is_zombie(unit_index) &&', 'if (0 && '), 'fist'),
    (('		blows *= infection_melee_multiplier(unit_index);\n', ''), 'fist'),
    (('game_connection() == _game_connection_network_client &&', ''), 'wire'),
    (('\tif (!object_try_and_get(blow->object_index))\n\t\treturn;\n', ''), 'fist'),
    (('\n\t{\n\t\tdamage.material_type = collision.material_type;\n', '\n\t{\n'), 'fist'),
    (('left > 0.0f && object_try_and_get(blow->object_index)', 'left > 0.0f'), 'blade'),
    (('else if (blows >= 1.0f)', 'else'), 'blade'),
    (('\tvr_board_struck(unit_index, blow->object_index, blows);\n', ''), 'fist'),
    (('left -= blow->blade ? 1.0f : left', 'left -= left'), 'blade'),
    (('weapon_index = dual_wield_weapon(unit_index);', 'weapon_index = NONE;'), 'blade'),
    (('return "no sword";', ';'), 'blade'),
    (('return "no pose";', 'pose = &poses[0];'), 'refused'),
    (('return "not on foot";', ';'), 'refused'),
    (('blow->object_index == unit_index ||', ''), 'refused'),
    (('object->object.parent_object_index != NONE && object->object.type != _object_type_biped', 'FALSE'), 'refused'),
    (('object->object.parent_object_index != NONE && object->object.type != _object_type_biped',
      'object->object.parent_object_index != NONE'), 'refused'),
    (('return "not on it";', ';'), 'refused'),
    (('return "no hand";', ';'), 'refused'),
    (('return "a friend";', ';'), 'blade'),
    (('if (blow->blade && object && object', 'if (object && object'), 'blade'),
    (('* NETWORK_VR_BLOW_AGE, NETWORK_VR_BLOW_AHEAD)', '* 0.0f, NETWORK_VR_BLOW_AHEAD)'), 'refused'),
    (('* NETWORK_VR_BLOW_AGE, NETWORK_VR_BLOW_AHEAD)', '* NETWORK_VR_BLOW_AGE, 99.0f)'), 'refused'),
    (('object_try_and_get(object->object.parent_object_index) : object;', 'object : object;'), 'refused'),
    ((' | FLAG(_collision_test_ignore_invisible_surfaces_bit) |', ' | FLAG(_collision_test_ignore_invisible_surfaces_bit) | FLAG(_collision_test_ignore_two_sided_surfaces_bit) |'), 'glass'),
    (('!(blow->blade && blow->share > 1.0f) &&', ''), 'blade'),
    (('		damage.scale = network_vr_blow_scale(unit_index);\n', ''), 'fist'),
    (('biped.airborne_ticks > 15', 'biped.airborne_ticks > 99'), 'fist'),
    (('PIN(scale, 0.0f, 1.0f)', 'scale'), 'fist'),
    (('return "no glass";', ';'), 'glass'),
    (('object_get_origin(pane ? unit_index : blow->object_index, &origin);', 'if (!pane) object_get_origin(blow->object_index, &origin);'), 'glass'),
    ((' | \\\n\tFLAG(_collision_test_ignore_breakable_surfaces_bit))', ')'), 'glass'),
    ((' | FLAG(_collision_test_ignore_invisible_surfaces_bit)', ''), 'glass'),
    (('<= NETWORK_VR_BLOW_NEAR * NETWORK_VR_BLOW_NEAR;', '<= 9.0f;'), 'glass'),
    (('if (refused && network_vr_blow_purses[entry.player_index].refusals++)', 'if (0)'), 'flood'),
    (('tries >= NETWORK_VR_BLOW_TRIES', 'tries >= 9999'), 'flood'),
    (('network_vr_blow_purses[player_index].tries = 0;', ''), 'flood'),
    (('!pane && distributed_object_index_valid(blow->object_index)', '!pane'), 'untrusted'),
    (('return "out of reach";', ';'), 'refused'),
    (('blow->blade ? NETWORK_VR_BLOW_BLADE : NETWORK_VR_BLOW_FIST', 'NETWORK_VR_BLOW_FIST'), 'refused'),
    (('blow->blade ? NETWORK_VR_BLOW_BLADE : NETWORK_VR_BLOW_FIST', 'NETWORK_VR_BLOW_BLADE'), 'refused'),
    (('return "through a wall";', ';'), 'refused'),
    (('if (!(blows <= left))\n\t\treturn FALSE;', ''), 'purse'),
    (('left = MIN(left, NETWORK_VR_BLOW_PURSE);', ''), 'purse'),
    (('then != NONE && now >= then', 'then != NONE'), 'purse'),
    (('!distributed_machine_has_player(machine_index, entry.player_index))', '0)'), 'untrusted'),
    (('count != 1 || !stream || !network_vr_blow_rules()', '!stream || !network_vr_blow_rules()'), 'untrusted'),
    (('count != 1 || !stream || !network_vr_blow_rules()', 'count != 1 || !network_vr_blow_rules()'), 'untrusted'),
    (('count != 1 || !stream || !network_vr_blow_rules()', 'count != 1 || !stream'), 'untrusted'),
    (('entry.flags >= FLAG(NUMBER_OF_NETWORK_VR_BLOW_BITS) ||', ''), 'untrusted'),
    (('if (!blow.blade && speed > NETWORK_VR_BLOW_FASTEST)', 'if (0)'), 'untrusted'),
    (('blow.share = MIN((real)entry.share / NETWORK_VR_BLOW_SHARE_SCALE, NETWORK_VR_BLOW_LUNGE);',
      'blow.share = (real)entry.share / NETWORK_VR_BLOW_SHARE_SCALE;'), 'untrusted'),
])
def test_negative_control(fault, case):
    status, output = run(build('network_vr_blow', generated(fault)), case)
    assert status == CHECK_FAILED, output


def test_a_host_with_no_headset_deals_them():
    """An Android or web host of a VR server: its rules are the game's own bit, and the bodies fly there too."""
    source = read('port/linux/game/network_vr_blow.c')
    assert 'return network_vr_server();' in source and 'vr_rules_active' not in source
    headset = read('port/linux/include/halo_vr.h')
    for name in ('network_vr_server', 'vr_flung_by_fist', 'vr_flung_by_blade', 'vr_flung_tick'):
        assert name not in headset, name
    assert 'HALO_GLES' not in read('port/linux/game/vr_flung.c')


def test_a_client_deals_nothing_beside_what_it_tells():
    """units.c's punch leaves the foe to the host once told, and the netcode reports none of the host's own dealing"""
    unit = read('source/units/units.c').replace('\r\n', '\n')
    assert 'vr_player_punch_told(' in unit
    damage = read('port/linux/game/network_damage.c')
    assert 'network_damage_vr_dealing(' in damage
