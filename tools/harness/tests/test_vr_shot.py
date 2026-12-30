"""Where a shot of a weapon in a headset's hand starts (port/linux/game/vr_shot.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = '\n'.join(read(f'port/linux/game/vr_shot.{kind}').replace('\r\n', '\n') for kind in 'hc')
    placed = read('source/items/weapons.c').replace('\r\n', '\n')
    start = placed.index('real_point3d camera_position;', placed.index('muzzle_lighting_projectile_created('))
    placed = placed[placed.rindex('if (inside_bsp)', 0, start):placed.index('if (target_object_index!=NONE)', start)]
    if fault and fault[0] in code:
        code = mutated(code, *fault)
    elif fault:
        placed = mutated(placed, *fault)
    return (('under_test.inc', re.sub(r'^#include ".*"$', '', code, flags=re.M)), ('placed.inc', placed))


@pytest.mark.parametrize('case', ['free', 'wall', 'pillar', 'hidden', 'game'])
def test_case(case):
    status, output = run(build('vr_shot', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    # (as it was: where the eyes' line to the muzzle meets the wall)
    (('clear = vr_shot_clear(meets, world, eyes, breech, way);', 'clear = vr_shot_clear(meets, world, eyes, muzzle, way);'),
     'wall'),
    (('if (clear >= 0.0f)\n\t\tlength = clear;', ''), 'wall'),
    (('* part - VR_SHOT_SHORT', '* part'), 'wall'),
    (('if (vr_shot_clear(meets, world, eyes, origin, way) < 0.0f)\n\t\treturn;', 'return;'), 'pillar'),
    (('seen = middle;', 'length = middle;'), 'pillar'),
    (('vr_shot_along(eyes, way, clear, origin);\n\t\treturn;', ''), 'hidden'),
    (('length = length > 0.0f ? length : 0.0f;', 'length = 0.0f;'), 'wall'),
    (('(!vr_render_shot_from_hand(owner_object_index) ||', '(1 ||'), 'game'),
    (('TEST_FLAG(trigger_definition->flags, _weapon_trigger_projectiles_cannot_be_aimed_bit)', '!trigger_definition'), 'game'),
    # (the holder's body in the way of the shot from their other hand)
    (('other_hand ? owner_object_index : NONE', 'NONE'), 'game'),
    (('other_hand ? owner_object_index : NONE', 'owner_object_index'), 'game'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_shot', generated(fault)), case)
    assert status == CHECK_FAILED, output
