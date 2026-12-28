"""A headset's hand reaching for a weapon on the ground (port/linux/game/vr_reach.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, inline, mutated, read, run  # noqa: E402


def generated(fault=None):
    maths = read('source/math/real_math.h')
    maths = '\n'.join(inline(maths, name) for name in (
        'vector_from_points3d', 'dot_product3d', 'point_from_line3d', 'magnitude_squared3d', 'magnitude3d',
        'distance_squared3d', 'distance3d'))
    code = '\n'.join(read(f'port/linux/game/{name}').replace('\r\n', '\n') for name in ('vr_reach.h', 'vr_reach.c'))
    if fault:
        code = mutated(code, *fault)
    return (('math.inc', maths), ('under_test.inc', re.sub(r'^#include ["<].*[">]$', '', code, flags=re.M)))


@pytest.mark.parametrize('case', ['ends', 'pointing', 'choice'])
def test_case(case):
    status, output = run(build('vr_reach', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('butt->n[axis] = middle + low[0]', 'butt->n[axis] = middle + 0.0f * low[0]'), 'ends'),
    (('if (!any)', 'if (0)'), 'ends'),
    (('better = MIN(line, pointed);', 'better = pointed;'), 'pointing'),
    (('if (vr_reach_angle(hand, aim, &on_line) <= VR_REACH_AWAY)', ''), 'pointing'),
    (('>= VR_REACH_ARM * metre', '>= 1000.0f * metre'), 'pointing'),
    (('\tt = PIN(t, 0.0f, 1.0f);\n\t/* (behind', '\tt = 0.0f;\n\t/* (behind'), 'pointing'),
    (('0.02f * distance3d(hand, nearest) / metre', '0.0f * distance3d(hand, nearest) / metre'), 'choice'),
    (('0.15f * MIN(look, 1.0f)', '0.0f * MIN(look, 1.0f)'), 'choice'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_reach', generated(fault)), case)
    assert status == CHECK_FAILED, output
