"""How high a headset's player's eyes are on foot, with the head lowered, the unit crouching, both, and in a jump
(port/linux/game/vr_view.c's vr_eye_height and vr_head_offset together: each moved the eyes by the head's descent once),
and that they go with the head at every frame of a crouch of its own, but through no ceiling."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run


def generated(fault=None):
    view = read('port/linux/game/vr_view.c').replace('\r\n', '\n')
    code = '#define VR_STANDING_BLINK 0.05f\n' + '\n'.join(function(view, name) for name in ('vr_head_way', 'vr_head_offset', 'vr_eye_height'))
    if fault:
        code = mutated(code, *fault)
    crouch = read('port/linux/include/vr_crouch.h') + read('port/linux/src/vr_crouch.c').replace('#include "vr_crouch.h"', '')
    return ('vr_crouch.inc', crouch), ('under_test.inc', code)


@pytest.mark.parametrize('case', ['chief', 'jump', 'up', 'unknown', 'knees', 'ceiling', 'player'])
def test_case(case):
    status, output = run(build('vr_eyes', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('ducked < lowered ? ducked : lowered)', 'lowered - (ducked > lowered ? ducked : lowered))'), 'chief'),
    (('ducked < lowered ? ducked : lowered)', '0.0f)'), 'chief'),
    (('lowered = camera_lowered * vr_crouch_share(', 'lowered = camera_lowered; vr_crouch_share('), 'knees'),
    (('vr_input_crouching(&button);', '0; button = 0;'), 'knees'),
    (('anchor->z += camera_lowered - lowered + (', 'anchor->z += ('), 'knees'),
    (('floor_height * lowered / definition', 'floor_height * camera_lowered / definition'), 'player'),
    (('	if (way < 1.0f)\n		offset[1]', '	if (0)\n		offset[1]'), 'ceiling'),
    (('real_point3d from = *camera;', 'real_point3d from = *anchor;'), 'ceiling'),
    (('(ducked < 0.0f ? 0.0f : ', '('), 'jump'),
    (('> VR_STANDING_BLINK)', '> 9.0f)'), 'up'),
    (('> VR_STANDING_BLINK)', '> 0.0f)'), 'up'),
    (('if (!vr_input_standing(&standing))', 'vr_input_standing(&standing);\n\tif (0)'), 'unknown'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_eyes', generated(fault)), case)
    assert status == CHECK_FAILED, output
