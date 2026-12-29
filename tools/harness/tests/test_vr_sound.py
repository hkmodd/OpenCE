"""Where a headset's player hears what is in his hands, his voice, his blows and his steps from, his ears, and what a
landing gives his hands (port/linux/game/vr_sound.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = '\n'.join(read(f'port/linux/game/{name}').replace('\r\n', '\n') for name in ('vr_sound.h', 'vr_sound.c'))
    # units.c's own lines: the night vision's effect, and on what
    lines = re.search(r'effect_new_from_object\(effect_index, unit_index,[^;]*vr_sound_weapon[^;]*;',
                      read('source/units/units.c')).group(0)
    if fault:
        lines, code = (mutated(text, *fault) if fault[0] in text else text for text in (lines, code))
    return (('night_vision.inc', lines),
            ('under_test.inc', re.sub(r'^#include [<"].*[>"]$', '', code, flags=re.M)),)


@pytest.mark.parametrize('case', ['ears', 'hands', 'muzzle', 'reload', 'body', 'unplaced', 'night-vision', 'around', 'steps', 'landing'])
def test_case(case):
    status, output = run(build('vr_sound', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('-VR_SOUND_EARS_BACK, -VR_SOUND_EARS_DOWN, &matrix', '0.0f, 0.0f, &matrix'), 'ears'),
    (('\t\tears[2] = -ears[2];\n', ''), 'ears'),
    (('\t\tahead[2] = -ahead[2];\n', '\t\tahead[0] = -ahead[0];\n'), 'ears'),
    (('frame->recentres == vr_sound.recentres', '1'), 'ears'),
    (('\t\tif (vr_sound.was_worn)\n\t\t\tdsound_sdl_headset(NULL, NULL, NULL, 0.0f);\n', ''), 'ears'),
    (('weapons[hand].weapon_index == object_index)', 'weapons[0].weapon_index == object_index)'), 'hands'),
    (('*place = weapon->grip;', '*place = weapon->muzzle;'), 'hands'),
    (('vr_sound.worn && vr_sound.view.first_person && object_index != NONE)', 'vr_sound.worn && object_index != NONE)'), 'hands'),
    (('point_from_line3d(place, &weapon->barrel, dot', 'point_from_line3d(place, &root->forward, dot'), 'muzzle'),
    (('if (!(magnitude3d(&away) < VR_SOUND_WEAPON_LENGTH * VR_UNITS_PER_METRE))\n\t\treturn;', ''), 'muzzle'),
    (('matrix4x3_inverse_transform_point(&drawn->camera,', 'matrix4x3_inverse_transform_point(&weapon->camera,'), 'reload'),
    (('node_index >= VR_SOUND_FIRST_PERSON_NODE ? NONE', 'node_index < 0 ? NONE'), 'reload'),
    (('there.x - head.matrix.position.x', 'there.x'), 'body'),
    (('VR_SOUND_MOUTH_AHEAD, -VR_SOUND_MOUTH_DOWN', 'VR_SOUND_MOUTH_AHEAD, VR_SOUND_MOUTH_DOWN'), 'body'),
    (('vr_sound.strike_seconds -= vr_sound.seconds;', ''), 'body'),
    (('\tif (early)\n', '\tif (0)\n'), 'body'),
    (('? VR_SOUND_BELT_NODE : NONE)', '? NONE : NONE)'), 'unplaced'),
    (('\t\tvr_sound_hand(weapon_index) == NONE)\n', '\t\t0)\n'), 'unplaced'),
    (('!vr_sound_of_player(object_index) || !object_try_and_get(object_index)', '!object_try_and_get(object_index)'), 'unplaced'),
    (('!vr_sound_of_player(object_index) || !object_try_and_get(object_index)', '!vr_sound_of_player(object_index)'), 'unplaced'),
    (('&vr_sound.view.body, VR_SOUND_BELT', '&vr_sound.view.head.forward, VR_SOUND_BELT'), 'unplaced'),
    (('vr_sound.view.throw_hand ? 1 : 0', '0'), 'unplaced'),
    (('vr_sound.throw_seconds -= vr_sound.seconds;', ''), 'unplaced'),
    (('vr_sound.was_worn && view.throws', 'view.throws'), 'unplaced'),
    (('vr_sound_weapon(unit_index, unit_get_current_weapon_index(unit_index))', 'unit_index'), 'night-vision'),
    (('vr_sound_weapon(unit_index, unit_get_current_weapon_index(unit_index))', 'unit_get_current_weapon_index(unit_index)'),
     'night-vision'),
    (('matrix4x3_inverse_transform_normal(&vr_sound.matrix, &away, &away);', ''), 'around'),
    (('(foot ? -VR_SOUND_FOOT_ASIDE', '(!foot ? -VR_SOUND_FOOT_ASIDE'), 'steps'),
    (('\tobject_get_origin(unit_index, place);\n', ''), 'steps'),
    (('!(velocity >= soft)', '!(velocity >= 0.0f)'), 'landing'),
    (('PIN((velocity - hard) / (most - hard), 0.0f, 1.0f)', '(velocity - hard) / (most - hard)'), 'landing'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_sound', generated(fault)), case)
    assert status == CHECK_FAILED, f'{fault[0]!r} escaped {case}: {output}'
