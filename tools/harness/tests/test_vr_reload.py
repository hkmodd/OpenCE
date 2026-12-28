"""The reload done by hand, step by step, in a headset (port/linux/game/vr_reload.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    arms = read('port/linux/game/vr_arms.c').replace('\r\n', '\n')
    code = '\n'.join(read(f'port/linux/game/{name}').replace('\r\n', '\n') for name in ('vr_reload.h', 'vr_reload.c'))
    if fault:
        code = mutated(code, *fault)
    return (('under_test.inc', '\n'.join((function(arms, 'vr_arms_dot'), function(arms, 'vr_arms_detach'),
                                          re.sub(r'^#include [<"].*[>"]$', '', code, flags=re.M)))),)


@pytest.mark.parametrize('case', ['learn', 'learn-none', 'learn-falls', 'chief', 'press-once', 'joined', 'dropped',
                                  'from-hip', 'trigger', 'left-alone', 'lid'])
def test_case(case):
    status, output = run(build('vr_reload', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('VR_RELOAD_BY_MAGAZINE * metre)\n\t\treturn FALSE;', '1000.0f)\n\t\treturn FALSE;'), 'learn-none'),
    (('step->palm = script->steps[1].palm_to;', ';'), 'learn-falls'),
    (('step->kind = _vr_reload_own;', ';'), 'learn'),
    (('stroke && ++still > 1', 'stroke && ++still > 9'), 'learn'),
    (('#define VR_RELOAD_CATCHES 0.8f', '#define VR_RELOAD_CATCHES 0.3f'), 'chief'),
    (('reload->in_hand && reload->fresh && apart', 'reload->in_hand && apart'), 'chief'),
    (('/ length > VR_RELOAD_BLOW *', '/ length > 0.0f *'), 'chief'),
    (('reload->pressed = TRUE;', ';'), 'press-once'),
    (('!hand->reloading && !reload->reloaded && vr', 'vr'), 'joined'),
    (('!reload->fresh && hand->free && (reload->in_hand || pressed)', '!reload->fresh && hand->free'), 'dropped'),
    (('if (hand->trigger && reload->out)', 'if (FALSE)'), 'trigger'),
    (('&& (reload->reloaded ||', '|| (reload->reloaded ||'), 'chief'),
    (('(step->around && step->kind == _vr_reload_pull)', 'FALSE'), 'lid'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_reload', generated(fault)), case)
    assert status == CHECK_FAILED, output
