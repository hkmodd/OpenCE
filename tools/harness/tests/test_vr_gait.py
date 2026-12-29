"""The headsets' players' legs go by the ground they cover, and each fall of a foot is heard once
(port/linux/game/vr_gait.c, source/units/bipeds.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, mutated, read, run  # noqa: E402


def text(path):
    code = re.sub(r'^#include.*$', '', read(path).replace('\r\n', '\n'), flags=re.M)
    # (the test's own of these)
    return re.sub(r'^(struct animation \*unit_weapon|void unit_node_or|boolean unit_node_is|real render_inter)[^;]*;\n', '', code,
                  flags=re.M)


def generated(fault=None):
    units = read('source/units/units.h').replace('\r\n', '\n')
    code = text('port/linux/game/vr_gait.c') + '\n' + function(read('source/units/bipeds.c').replace('\r\n', '\n'),
                                                              'biped_try_to_make_footsteps')
    if fault:
        code = mutated(code, *fault)
    return (('units.inc', enum_with(units, '_unit_state_move_front,') + '\n' +
             enum_with(units, '_unit_weapon_class_animation_moving_front,')),
            ('vr_gait.h', text('port/linux/game/vr_gait.h')), ('under_test.inc', code))


@pytest.mark.parametrize('case', ['pace', 'planted', 'starts', 'ways', 'walks', 'others'])
def test_case(case):
    status, output = run(build('vr_gait', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    # not waited for in turn
    (('gait->right_next = !gait->right_next;', 'gait->right_next = gait->cycle < 1.0f && gait->cycle < right;'), 'starts'),
    # a fall by the frame it lands on, not by the frames gone over
    (('gait->cycle >= (gait->right_next ? right : 1.0f)', '(long)(gait->cycle * 20) == (gait->right_next ? 10 : 20)'), 'pace'),
    (('fallen!=NONE ? fallen==1 :', ''), 'pace'),
    (('fallen!=NONE ? fallen==0 :', ''), 'starts'),
    (('return !gait ? NONE :', 'return !gait ? VR_GAIT_NO_FALL :'), 'others'),
    (('gait->cycle += pace * own / (stride * (1.0f - gait->less[1]));', 'gait->cycle += 1.0f / run->frame_count;'), 'planted'),
    (('/ (stride * (1.0f - gait->less[1]))', '/ stride'), 'planted'),
    (('_unit_base_seat_crouch) * size;', '_unit_base_seat_crouch);'), 'planted'),
    (('1.0f + VR_GAIT_STANCE - cycle', '1.0f + cycle'), 'planted'),
    (('/* (nor as a moving animation begins, at its first frame) */\n\tgait->fell = VR_GAIT_NO_FALL;', 'gait->fell = NONE;'), 'starts'),
    (('< VR_GAIT_KEEPS)', '< 0.7f)'), 'ways'),
    (('* fraction;\n\tsteps->moving', ';\n\tsteps->moving'), 'ways'),
    (('(gait->walks ? VR_GAIT_RUNS : VR_GAIT_WALKS)', 'VR_GAIT_RUNS'), 'walks'),
    (('(state == _unit_state_move_back ? -1.0f : 1.0f)', '1.0f'), 'walks'),
    (('if (!unit_node_is_at_or_below(model, node, spine))', ''), 'walks'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_gait', generated(fault)), case)
    assert status == CHECK_FAILED, output
