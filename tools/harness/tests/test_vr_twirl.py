"""The twirl of the pistol in a headset's player's hand after a blow (port/linux/game/vr_twirl.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    arms = read('port/linux/game/vr_arms.c')
    arms = '\n'.join(function(arms, name) for name in (
        'vr_arms_dot', 'vr_arms_normalize', 'vr_arms_cross', 'vr_arms_square_to', 'vr_arms_winding', 'vr_arms_set_axes',
        'vr_arms_vector_out', 'vr_arms_attach', 'vr_arms_detach'))
    code = '\n'.join(read(f'port/linux/game/{name}').replace('\r\n', '\n') for name in ('vr_twirl.h', 'vr_twirl.c'))
    if fault:
        code = mutated(code, *fault)
    return (('arms.inc', arms), ('under_test.inc', re.sub(r'^#include ["<].*[">]$', '', code, flags=re.M)))


@pytest.mark.parametrize('case', ['round', 'two', 'busy', 'none'])
def test_case(case):
    status, output = run(build('vr_twirl', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('#define VR_TWIRL_LEAD 3', '#define VR_TWIRL_LEAD 1'), 'round'),
    (('#define VR_TWIRL_FRAMES 30.0f', '#define VR_TWIRL_FRAMES 90.0f'), 'round'),
    (('&matrices[vr_twirls[other].gun], &local, &matrices[index]', '&was, &local, &matrices[index]'), 'round'),
    (('\tpart -= (real)(VR_TWIRL_LEAD + from);', '\tpart = 0.0f;'), 'round'),
    (('\tvr_twirls[other].on = TRUE;\n\tvr_twirls[other].at = 0.0f;', '\tvr_twirls[0].on = vr_twirls[1].on = TRUE;\n\tvr_twirls[other].at = 0.0f;'), 'two'),
    (('if (busy || ', 'if ('), 'busy'),
    (('\t\tvr_twirls[other].on = FALSE;\n', ''), 'busy'),
    (('#define VR_TWIRL_FURTHEST 0.30f', '#define VR_TWIRL_FURTHEST 3.0f'), 'none'),
    (('turned < VR_TWIRL_TURNED && ', ''), 'none'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_twirl', generated(fault)), case)
    assert status == CHECK_FAILED, output
