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


@pytest.mark.parametrize('case', ['fist', 'thrust', 'weapon', 'boarded', 'reach', 'short', 'asleep', 'wall', 'blow', 'what', 'foe-first', 'moved', 'way'])
def test_case(case):
    status, output = run(build('vr_melee', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('distance + MAX(reach, under) * metre', 'distance + 3.0f * metre'), 'fist'),
    (('#define VR_MELEE_THRUST 1.15f', '#define VR_MELEE_THRUST 0.0f'), 'thrust'),
    (('#define VR_MELEE_THRUST 1.15f', '#define VR_MELEE_THRUST 3.0f'), 'thrust'),
    (('#define VR_MELEE_THRUST_SPEED 1.5f', '#define VR_MELEE_THRUST_SPEED 0.1f'), 'thrust'),
    (('if (!hand->armed && normalize3d(&thrust)', 'if (normalize3d(&thrust)'), 'thrust'),
    (('touched = 0.0f;\n', 'touched = 9.0f;\n'), 'thrust'),
    (('#define VR_MELEE_SHORT 0.5f', '#define VR_MELEE_SHORT 0.0f'), 'short'),
    (('#define VR_MELEE_SHORT 0.5f', '#define VR_MELEE_SHORT 1.5f'), 'short'),
    (('MAX(VR_MELEE_RIFLE - length, 0.0f)', 'VR_MELEE_RIFLE'), 'short'),
    (('(kind != VR_TOUCH_FOE && distance3d(eyes, &point) > touched)', '(touched < 0.0f)'), 'short'),
    (('(kind != VR_TOUCH_FOE && distance3d(eyes, &point) > touched)', '(touched < 0.0f)'), 'asleep'),
    (('#define VR_MELEE_UNDER 0.75f', '#define VR_MELEE_UNDER 0.30f'), 'asleep'),
    (('PIN(under, 0.0f, 1.0f)', '1.0f'), 'asleep'),
    (('if (!(distance > 0.05f * metre))', 'if (0)'), 'fist'),
    (('!vr_board_target(unit_index, *object_index)', '1'), 'boarded'),
    (('if (vr_board_meets(unit_index, from, ray, &collision))', 'if (0)'), 'boarded'),
    (('steps = (short)MIN(', 'steps = 0 * (short)MIN('), 'weapon'),
    (('length > VR_MELEE_LONG ? -VR_MELEE_BUTT : 0.0f', '0.0f'), 'weapon'),
    (('length > VR_MELEE_LONG ? -VR_MELEE_BUTT : 0.0f', '-VR_MELEE_BUTT'), 'weapon'),
    (('MAX(reach, under) * metre, VR_MELEE_REACH)', 'MAX(reach, under) * metre, 9.0f)'), 'reach'),
    (('vr_melee_met(unit_index, eyes, &ray,', 'vr_melee_met(unit_index, &place, &ray,'), 'wall'),
    ((' &&\n\t\t\t\tvr_melee_lands(unit_index, head, &point, object_index))', ')'), 'blow'),
    (('!= VR_TOUCH_NONE && met_index == object_index;', '!= VR_TOUCH_NONE;'), 'blow'),
    (('ray.i *= VR_MELEE_BLOW;', 'ray.i *= 4.0f;'), 'blow'),
    (('if (!(normalize3d(&ray) > VR_MELEE_NO_WAY))', 'if (!(normalize3d(&ray) > 0.0f))'), 'blow'),
    ((') &\n\t\t~FLAG(_collision_test_objects_weapons_bit), from', '), from'), 'what'),
    (('_collision_result_breakable_surface_bit) ? VR_TOUCH_ANY', '_collision_result_breakable_surface_bit) ? VR_TOUCH_NONE'),
     'wall'),
    (('!TEST_FLAG(object->object.damage_flags, _object_dead_bit) &&', '1 &&'), 'what'),
    (('game_team_is_enemy(object_get(unit_index)->object.owner_team_index,', 'game_team_is_enemy(-5,'), 'what'),
    (('object->object.parent_object_index != NONE &&', '0 &&'), 'what'),
    (('!TEST_FLAG(object->object.damage_flags, _object_dead_bit) &&', '0 &&'), 'what'),
    (('_machine_opened_by_melee_attack_bit) ?', '_machine_opened_by_melee_attack_bit) || 1 ?'), 'what'),
    (('if ((kind > touch->kind ||', 'if ((touch->kind == VR_TOUCH_NONE ||'), 'foe-first'),
    (('object_get_origin(touch->object_index, &origin);', 'origin.x = origin.y = origin.z = 0.0f;'), 'moved'),
    (('touch->object_index != NONE && object_try_and_get(touch->object_index)', 'touch->object_index != NONE'), 'moved'),
    (('\t*point = touch->point;\n', ''), 'moved'),
    (('melee->private_key_frame_index - VR_MELEE_STROKE', '0'), 'way'),
    (('way[0] = left ? stroke->j : -stroke->j;', 'way[0] = -stroke->j;'), 'way'),
    (('vr_melee_ways[other].graph != graph ||', '1 ||'), 'way'),
    (('wrist != NONE && melee', '(wrist = 1) && melee'), 'way'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_melee', generated(fault)), case)
    assert status == CHECK_FAILED, output
