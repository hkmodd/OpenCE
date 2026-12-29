"""A headset's player's feet stay where they bear (port/linux/game/vr_feet.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402


def text(path):
    return re.sub(r'^#include.*$', '', read(path).replace('\r\n', '\n'), flags=re.M)


def generated(fault=None):
    code = text('port/linux/game/vr_feet.c')
    return (('vr_feet.h', text('port/linux/game/vr_feet.h')), ('under_test.inc', mutated(code, *fault) if fault else code))


@pytest.mark.parametrize('case', ['walk', 'back', 'not'])
def test_case(case):
    status, output = run(build('vr_feet', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('- went.i * bears;', ';'), 'walk'),
    # the ankle's place, or one end of the sole all through
    (('PIN(0.5f + (now[_vr_sole_heel].z - now[_vr_sole_ball].z) / (2.0f * VR_FEET_LEVEL), 0.0f, 1.0f)', '0.0f'), 'walk'),
    # a foot in the air held too, or never given back
    (('bears = PIN((VR_FEET_RISES - far) / (VR_FEET_RISES - VR_FEET_BEARS), 0.0f, 1.0f);', 'bears = far > 0.0f;'), 'back'),
    (('(1.0f - (real)exp(-ticks / VR_FEET_BACK))', '0.0f'), 'back'),
    (('goes ? vr_feet_went(&feet->origin, origin, &way) : 0.0f', 'vr_feet_went(&feet->origin, origin, &way)'), 'not'),
    (('|| ticks > VR_FEET_FRAME', ''), 'not'),
    (('feet->unit_index != unit_index || ticks < 0.0f', 'ticks < 0.0f'), 'not'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_feet', generated(fault)), case)
    assert status == CHECK_FAILED, output
