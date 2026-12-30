"""The sight of a weapon with no scope's screen, held to the eye (port/linux/game/vr_sight.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = '\n'.join(read(f'port/linux/{name}').replace('\r\n', '\n') for name in (
        'include/vr_math.h', 'game/vr_math.c', 'game/vr_sight.h', 'game/vr_scope.h'))
    sight = read('port/linux/game/vr_sight.c').replace('\r\n', '\n')
    code += '\n' + (mutated(sight, *fault) if fault else sight)
    return (('under_test.inc', re.sub(r'^#include ".*"$', '', code, flags=re.M)),)


@pytest.mark.parametrize('case', ['played', 'faces', 'trembles', 'light', 'lens', 'steady'])
def test_case(case):
    status, output = run(build('vr_sight', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    # (as it was: 5 degrees off the line, whatever the distance)
    (('off <= most && faces', 'off <= 0.0875f * ahead && faces'), 'played'),
    (('#define VR_SIGHT_FACES_OUT 0.7880f', '#define VR_SIGHT_FACES_OUT 0.9000f'), 'faces'),
    (('#define VR_SIGHT_OFF_IN 0.04f', '#define VR_SIGHT_OFF_IN 0.12f'), 'played'),
    ((' || faces < VR_SIGHT_FACES_OUT', ''), 'faces'),
    (('#define VR_SIGHT_FAR 0.80f', '#define VR_SIGHT_FAR 2.0f'), 'played'),
    (('sight->turning < VR_SIGHT_STILL', 'look->turning < VR_SIGHT_STILL'), 'trembles'),
    (('* VR_SIGHT_HINT_MOST;', '* 0.0f;'), 'light'),
    (('sight->glow += glow > sight->glow + step ? step :', 'sight->glow += glow == 0.0f ? -sight->glow :'), 'light'),
    (('*slide = away > sight->away ? away - sight->away : 0.0f;', '*slide = 0.0f;'), 'lens'),
    (('#define VR_SIGHT_FOLLOWS 0.25f', '#define VR_SIGHT_FOLLOWS 0.0f'), 'lens'),
    (('steady->share += at_it ? step : -step;', 'steady->share = 1.0f;'), 'steady'),
    (('#define VR_STEADY_TURNS 30.0f', '#define VR_STEADY_TURNS 0.0f'), 'steady'),
    (('#define VR_STEADY_REST 1.0f', '#define VR_STEADY_REST 20.0f'), 'steady'),
    (('#define VR_STEADY_EASE 0.10f', '#define VR_STEADY_EASE 0.001f'), 'steady'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_sight', generated(fault)), case)
    assert status == CHECK_FAILED, output
