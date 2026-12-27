"""What a headset's player's hand, or the weapon in it, touches, and the way each weapon strikes
(port/linux/game/vr_melee.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run


def generated(fault=None):
    code = '\n'.join(read(f'port/linux/game/{name}').replace('\r\n', '\n') for name in ('vr_melee.h', 'vr_melee.c'))
    if fault:
        code = mutated(code, *fault)
    return (('under_test.inc', re.sub(r'^#include ["<].*[">]$', '', code, flags=re.M)),)


@pytest.mark.parametrize('case', ['fist', 'weapon', 'reach', 'wall', 'what', 'foe-first', 'moved', 'way'])
def test_case(case):
    status, output = run(build('vr_melee', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('distance + VR_MELEE_BEYOND * metre', 'distance + 3.0f * metre'), 'fist'),
    (('if (!(distance > 0.05f * metre))', 'if (0)'), 'fist'),
    (('steps = (short)MIN(', 'steps = 0 * (short)MIN('), 'weapon'),
    (('length > VR_MELEE_LONG ? -VR_MELEE_BUTT : 0.0f', '0.0f'), 'weapon'),
    (('length > VR_MELEE_LONG ? -VR_MELEE_BUTT : 0.0f', '-VR_MELEE_BUTT'), 'weapon'),
    (('* metre, VR_MELEE_REACH)', '* metre, 9.0f)'), 'reach'),
    (('collision_test_vector(_collision_test_for_projectiles_flags, eyes,',
      'collision_test_vector(_collision_test_for_projectiles_flags, &place,'), 'wall'),
    (('_collision_result_breakable_surface_bit) ? VR_TOUCH_ANY', '_collision_result_breakable_surface_bit) ? VR_TOUCH_NONE'),
     'wall'),
    (('!TEST_FLAG(object->object.damage_flags, _object_dead_bit) &&', '1 &&'), 'what'),
    (('game_team_is_enemy(object_get(unit_index)->object.owner_team_index,', 'game_team_is_enemy(-5,'), 'what'),
    (('object->object.parent_object_index != NONE &&', '0 &&'), 'what'),
    (('_machine_opened_by_melee_attack_bit) ?', '_machine_opened_by_melee_attack_bit) || 1 ?'), 'what'),
    (('(kind > touch->kind ||', '(touch->kind == VR_TOUCH_NONE ||'), 'foe-first'),
    (('object_get_origin(touch->object_index, &origin);', ';'), 'moved'),
    (('if (!object_try_and_get(touch->object_index))', 'if (0)'), 'moved'),
    (('melee->private_key_frame_index - VR_MELEE_STROKE', '0'), 'way'),
    (('way[0] = left ? stroke->j : -stroke->j;', 'way[0] = -stroke->j;'), 'way'),
    (('vr_melee_ways[other].graph != graph ||', '1 ||'), 'way'),
    (('wrist != NONE && melee', '(wrist = 1) && melee'), 'way'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_melee', generated(fault)), case)
    assert status == CHECK_FAILED, output
