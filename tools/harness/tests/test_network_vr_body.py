"""Whose body is drawn as its headset's player stands, what it holds and how its legs are turned
(port/linux/game/network_vr_body.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, mutated, read, run, structure  # noqa: E402


def text(path):
    return re.sub(r'^#include.*$', '', read(path).replace('\r\n', '\n'), flags=re.M)


def generated(fault=None):
    code = text('port/linux/game/network_vr_body.c')
    network = read('port/linux/game/network_vr.h').replace('\r\n', '\n')
    pose = structure(read('port/linux/game/network_vr_hands.h'), 'network_vr_fingers') + '\n' + enum_with(network, '_network_vr_pose_left_hand_bit') + '\n' + structure(network, 'network_vr_pose')
    if fault:
        code = mutated(code, *fault)
    return (('vr_body.h', text('port/linux/game/vr_body.h')), ('network_vr_body.h', text('port/linux/game/network_vr_body.h')),
            ('vr_feet.h', text('port/linux/game/vr_feet.h')), ('vr_gait.h', text('port/linux/game/vr_gait.h')), ('network_vr_pose.h', pose), ('under_test.inc', code))


@pytest.mark.parametrize('case', ['own', 'held', 'other', 'forearm', 'fingers', 'turn', 'astride', 'steps'])
def test_case(case):
    status, output = run(build('network_vr_body', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('if (own && vr_board_legs(', 'if (vr_board_legs('), 'astride'),
    (('target.legs_forward.k = 0.0f;\n\t\tnormalize3d(&target.legs_forward);', ';'), 'astride'),
    (('target.step_less = 0.0f;\n\t}\n\tif (!vr_body_pose', ';\n\t}\n\tif (!vr_body_pose'), 'astride'),
    (('else if (unit_index != network_vr_body_own.unit_index)', 'else'), 'fingers'),
    (('posed->nodes[bones->arms[side][_vr_body_end]].scale = NETWORK_VR_BODY_HIDDEN;', ';'), 'fingers'),
    (('-dot_product3d(&palm.up, &forward), (real_point3d *)&up)', '0.0f, (real_point3d *)&up)'), 'forearm'),
    (('if (!pose || !TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + side))', 'if (!pose)'), 'forearm'),
    (('network_vr_body_own.unit_index != NONE || network_vr_poses_kept()', 'network_vr_poses_kept()'), 'own'),
    (('\t\tfor (index = 0; index < NETWORK_VR_BODY_OBJECTS; index++)\n\t\t\tnetwork_vr_body_objects[index].frame = NONE;', '\t\t;'), 'own'),
    (('from.scale = to.scale = 1.0f;', ''), 'own'),
    (('\t\tvr_helmet_bare(unit_index, bones->head, posed->nodes);\n', ''), 'own'),
    (('\tif (own)\n\t{\n\t\tvr_helmet_bare(unit_index, bones->head, posed->nodes);\n', '\tvr_helmet_bare(unit_index, bones->head, posed->nodes);\n\tif (own)\n\t{\n'), 'other'),
    (('unit->object.parent_object_index == NONE &&\n', '1 &&\n'), 'own'),
    (('_vr_body_left + _vr_body_right - side : side', 'side : side'), 'held'),
    (('_vr_body_left + _vr_body_right - side : side', '_vr_body_left : side'), 'held'),
    (('if (side == _vr_body_left)', 'if (0)'), 'held'),
    (('posed->nodes[index].scale = NETWORK_VR_BODY_HIDDEN;', ''), 'held'),
    (('unit->unit.weapon_object_indices[unit->unit.current_weapon_index] == object_index', 'TRUE'), 'held'),
    (('TEST_FLAG(pose->flags, _network_vr_pose_bare_bit) != 0', 'TRUE'), 'held'),
    (('unit->unit.weapon_object_indices[unit->unit.current_weapon_index] == object_index', 'unit->unit.current_weapon_index == object_index'), 'held'),
    (('way->i = pose->head_forward.i + pose->head_up.i * top;\n\tway->j = pose->head_forward.j + pose->head_up.j * top;',
      'way->i = pose->head_forward.i;\n\tway->j = pose->head_forward.j;'), 'other'),
    (('else if (head > height->eyes * NETWORK_VR_BODY_CROUCHED)', 'else'), 'other'),
    (('vr_body_angle(own->facing[1] - own->facing[0]) * render_interpolation_fraction()',
      'vr_body_angle(own->facing[1] - own->facing[0])'), 'turn'),
    (('own->stance * (1.0f - moving)', 'own->stance'), 'steps'),
    (('&& !steps.rides,', ','), 'steps'),
    (('steps.moving > 0.5f && !steps.rides', '!steps.rides'), 'steps'),
    (('steps.moving > 0.5f && !steps.rides', 'steps.moving > 0.0f && !steps.rides'), 'steps'),
    (('[_vr_body_end]].scale == NETWORK_VR_BODY_HIDDEN;', '[_vr_body_end]].scale == 1.0f;'), 'fingers'),
    (('target.legs_turn = steps.turn;', 'target.legs_turn = 0.0f;'), 'steps'),
    (('target.step_less = steps.less;', ''), 'steps'),
    (('share = own->seconds / NETWORK_VR_BODY_STANCE_TIME;', 'share = 1.0f;'), 'turn'),
])
def test_negative_control(fault, case):
    status, output = run(build('network_vr_body', generated(fault)), case)
    assert status == CHECK_FAILED, output
