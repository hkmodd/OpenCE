"""A shot's kick with the eye at the scope (port/linux/game/vr_scope_kick.c)."""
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
    code = '\n'.join(read(f'port/linux/game/vr_scope_kick.{end}').replace('\r\n', '\n') for end in 'hc')
    if fault:
        code = mutated(code, *fault)
    return (('arms.inc', arms), ('under_test.inc', re.sub(r'^#include ["<].*[">]$', '', code, flags=re.M)))


@pytest.mark.parametrize('case', ['kicks', 'away', 'another'])
def test_case(case):
    status, output = run(build('vr_scope_kick', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('#define VR_KICK_FAR 0.012f', '#define VR_KICK_FAR 0.12f'), 'kicks'),
    (('#define VR_KICK_FAR 0.012f', '#define VR_KICK_FAR 0.001f'), 'kicks'),
    (('#define VR_KICK_TURN 0.026f', '#define VR_KICK_TURN 0.26f'), 'kicks'),
    (('\tfor (index = 0; index < count; index++)', '\tfor (index = gun; index <= gun; index++)'), 'kicks'),
    (('at_rest[k] + (place[k] - at_rest[k]) * kept - local.position.n[k]', 'now.position.n[k]'), 'kicks'),
    ((' || !(share > 0.0f)', ''), 'away'),
    (('1.0f - share + share * vr_kick_kept(length', 'vr_kick_kept(length'), 'away'),
    (('vr_kick_rest.weapon_index != weapon_index || ', ''), 'another'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_scope_kick', generated(fault)), case)
    assert status == CHECK_FAILED, output
