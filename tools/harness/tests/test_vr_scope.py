"""A weapon held to the eye: the zoom, and the tap on its scope (port/linux/game/vr_scope.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = '\n'.join(read(f'port/linux/game/{name}').replace('\r\n', '\n') for name in ('vr_sight.h', 'vr_scope.h', 'vr_sight.c', 'vr_scope.c'))
    code = read('port/linux/include/vr_math.h') + read('port/linux/game/vr_math.c') + code
    if fault:
        code = mutated(code, *fault)
    view = read('port/linux/game/vr_view.c')
    order = '\n'.join(function(view, name) for name in ('vr_render_window_at', 'vr_render_window_place'))
    return (('order.inc', order), ('under_test.inc', re.sub(r'^#include ".*"$', '', code, flags=re.M)),)


@pytest.mark.parametrize('case', ['poses', 'close', 'barred', 'sight', 'level', 'hit', 'tap', 'trigger', 'night', 'picture', 'order'])
def test_case(case):
    status, output = run(build('vr_scope', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('ahead >= line * away', 'ahead >= -1.0f'), 'poses'),
    (('away <= far_ &&', '1 &&'), 'poses'),
    (('eye < 2; eye++)\n\t{\n\t\tfloat way[3]', 'eye < 1; eye++)\n\t{\n\t\tfloat way[3]'), 'poses'),
    (('>= gaze * away', '>= -1.0f'), 'poses'),
    (('|| off <= most', ''), 'close'),
    (('#define VR_SCOPE_OFF_OUT 0.070f', '#define VR_SCOPE_OFF_OUT 0.150f'), 'close'),
    (('scope->in ? VR_SCOPE_FAR : VR_SCOPE_NEAR', 'VR_SCOPE_NEAR'), 'poses'),
    (('scope->waited += seconds;', 'scope->waited = 1.0f;'), 'poses'),
    (('if (barred)', 'if (0)'), 'barred'),
    (('sight->turning < VR_SIGHT_STILL', '1'), 'sight'),
    (('#define VR_SIGHT_OFF_IN 0.04f', '#define VR_SIGHT_OFF_IN 0.07f'), 'sight'),
    (('scope->ours = 0;\n\t\t\tscope->dark = 0.0f;\n\t\t\treturn -1;', 'scope->ours = 0;'), 'level'),
    (('if (level < 0)\n\t\t\tlevel = 0;', ''), 'level'),
    (('scope->kept = level;', ''), 'level'),
    (('scope->kept >= levels', '0'), 'level'),
    (('scope->dark = VR_SCOPE_DARK;\n\t\t\treturn -1;', 'level = scope->kept;'), 'hit'),
    (('tap->away >= VR_TAP_AWAY', '1'), 'tap'),
    (('finger->speed <= VR_TAP_FASTEST', '1'), 'tap'),
    (('finger->speed >= VR_TAP_SLOWEST', '1'), 'tap'),
    (('finger->able && finger->points', 'finger->able'), 'tap'),
    (('tap->at_it = finger->able &&', 'tap->at_it ='), 'tap'),
    (('tap->wait = VR_TAP_WAIT;', 'tap->wait = 0.0f;'), 'tap'),
    (('#define VR_TAP_NEAR 0.05f', '#define VR_TAP_NEAR 0.0f'), 'trigger'),
    (('finger->trigger && !tap->trigger', 'finger->trigger'), 'trigger'),
    (('pulled && (was || finger->holds)', 'pulled && was'), 'trigger'),
    (('pulled && (was || finger->holds)', 'pulled'), 'trigger'),
    (('night->zoomed < VR_NIGHT_ZOOMED', '!zoomed'), 'night'),
    (('night->wait = VR_NIGHT_WAIT;', ''), 'night'),
    (('!= (night->asked != 0);', '!= 0;'), 'night'),
    (('night->asked = !night->asked;', 'night->asked = 1;'), 'night'),
    (('{ 1.75f, 0.7f }', '{ 2.75f, 0.7f }'), 'picture'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_scope', generated(fault)), case)
    assert status == CHECK_FAILED, output
