"""A weapon held to the eye: the zoom, and the tap on its scope (port/linux/game/vr_scope.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = '\n'.join(read(f'port/linux/game/{name}').replace('\r\n', '\n') for name in ('vr_scope.h', 'vr_scope.c'))
    if fault:
        code = mutated(code, *fault)
    view = read('port/linux/game/vr_view.c')
    order = '\n'.join(function(view, name) for name in ('vr_render_window_at', 'vr_render_window_place'))
    return (('order.inc', order), ('under_test.inc', re.sub(r'^#include ".*"$', '', code, flags=re.M)),)


@pytest.mark.parametrize('case', ['poses', 'barred', 'sight', 'level', 'hit', 'tap', 'order'])
def test_case(case):
    status, output = run(build('vr_scope', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('>= line * away', '>= -1.0f'), 'poses'),
    (('away <= far_ &&', '1 &&'), 'poses'),
    (('eye < 2', 'eye < 1'), 'poses'),
    (('>= gaze * away', '>= -1.0f'), 'poses'),
    (('scope->in ? VR_SCOPE_FAR : VR_SCOPE_NEAR', 'VR_SCOPE_NEAR'), 'poses'),
    (('scope->waited += seconds;', 'scope->waited = 1.0f;'), 'poses'),
    (('if (barred)', 'if (0)'), 'barred'),
    (('look->turning < VR_SIGHT_STILL', '1'), 'sight'),
    (('scope->in ? VR_SIGHT_LINE_OUT : VR_SIGHT_LINE_IN', 'VR_SIGHT_LINE_OUT'), 'sight'),
    (('scope->ours = 0;\n\t\t\tscope->dark = 0.0f;\n\t\t\treturn -1;', 'scope->ours = 0;'), 'level'),
    (('if (level < 0)\n\t\t\tlevel = 0;', ''), 'level'),
    (('scope->kept = level;', ''), 'level'),
    (('scope->kept >= levels', '0'), 'level'),
    (('scope->dark = VR_SCOPE_DARK;\n\t\t\treturn -1;', 'level = scope->kept;'), 'hit'),
    (('tap->away >= VR_TAP_AWAY', '1'), 'tap'),
    (('speed <= VR_TAP_FASTEST', '1'), 'tap'),
    (('touches = able &&', 'touches ='), 'tap'),
    (('tap->wait = VR_TAP_WAIT;', 'tap->wait = 0.0f;'), 'tap'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_scope', generated(fault)), case)
    assert status == CHECK_FAILED, output
