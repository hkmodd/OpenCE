"""A magazine let fall in a headset (port/linux/game/vr_drop.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = '\n'.join(read(f'port/linux/game/{name}').replace('\r\n', '\n') for name in ('vr_drop.h', 'vr_drop.c'))
    if fault:
        code = mutated(code, *fault)
    return (('under_test.inc', re.sub(r'^#include ".*"$', '', code, flags=re.M)),)


@pytest.mark.parametrize('case', ['falls', 'lies', 'wall', 'lost', 'hand'])
def test_case(case):
    status, output = run(build('vr_drop', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('VR_DROP_GRAVITY * metre * step', 'VR_DROP_GRAVITY * step'), 'falls'),
    (('axes[2][k] * shape->middle[2];', '0.0f;'), 'falls'),
    (('normal[k] * into * VR_DROP_BOUNCE', '0.0f'), 'lies'),
    (('drop->turning = 1;', ''), 'lies'),
    (('drop->shape.half[axis] < drop->shape.half[flat]', 'drop->shape.half[axis] > drop->shape.half[flat]'), 'lies'),
    (('drop->middle[k] += normal[k] * (reach - apart);', ''), 'lies'),
    (('drop->resting = 1;', ';'), 'lies'),
    (('ray = 0; ray < 2', 'ray = 1; ray < 2'), 'wall'),
    (('seconds = VR_DROP_LONGEST;', ';'), 'lost'),
    (('drop->live = 0;', ';'), 'lost'),
    (('speed > VR_DROP_HAND_MOST * metre', 'speed < 0.0f'), 'hand'),
    (('hand->valid = hand->valid && point;', ''), 'hand'),
    (('hand->age > VR_DROP_HAND_LATE ||', ''), 'hand'),
    (('memcpy(hand->fastest, hand->velocity', 'if (0) memcpy(hand->fastest, hand->velocity'), 'hand'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_drop', generated(fault)), case)
    assert status == CHECK_FAILED, output
