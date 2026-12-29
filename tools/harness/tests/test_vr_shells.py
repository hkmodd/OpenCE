"""The shotgun loaded by hand, shell after shell, and its pump, in a headset (port/linux/game/vr_shells.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    arms = read('port/linux/game/vr_arms.c').replace('\r\n', '\n')
    code = '\n'.join(read(f'port/linux/game/{name}').replace('\r\n', '\n')
                     for name in ('vr_reload.h', 'vr_shells.h', 'vr_shells.c'))
    weapons = read('source/items/weapons.c').replace('\r\n', '\n')
    game = function(weapons, 'weapon_magazine_finish_reload')
    if fault:
        game, code = (mutated(text, *fault) if fault[0] in text else text for text in (game, code))
    return (('under_test.inc', '\n'.join((function(arms, 'vr_arms_dot'), function(arms, 'vr_arms_detach'),
                                          re.sub(r'^#include [<"].*[>"]$', '', code, flags=re.M)))),
            ('game.inc', game))


@pytest.mark.parametrize('case', ['learn', 'learn-none', 'loaded', 'one-each', 'closed', 'full', 'button', 'soonest',
                                  'pump', 'drift', 'aiming-hand', 'let-go', 'due'])
def test_case(case):
    status, output = run(build('vr_shells', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('> VR_SHELLS_BY * metre)', '> 1000.0f)'), 'learn-none'),
    (('> VR_SHELLS_PUMP_SLIP * metre)', '> 1000.0f)'), 'learn-none'),
    (('most < VR_SHELLS_PUMP_MOST * metre', 'TRUE'), 'learn'),
    (('#define VR_SHELLS_IN 0.04f', '#define VR_SHELLS_IN 0.30f'), 'learn'),
    (('if (!ends &&\n', 'if ((ends || TRUE) &&\n'), 'one-each'),
    (('return --shells->set == 0;', 'return --shells->set >= 0;'), 'loaded'),
    (('\tif (shells->again)\n\t\ttaken = FALSE;\n', ''), 'closed'),
    (('shells->again && hand->room > shells->set', 'shells->again'), 'full'),
    (('if (hand->room > shells->set && (', 'if (('), 'full'),
    (('(!hand->loading || shells->set > 0)', 'TRUE'), 'button'),
    (('if (shells->set <= 0)\n\t\treturn FALSE;\n', ''), 'button'),
    (('elapsed + shells->set_carried / tick_seconds', 'whole'), 'soonest'),
    (('shells->set_carried = shells->carried;', ';'), 'soonest'),
    (('#define VR_SHELLS_PULL_SPEED 0.3f', '#define VR_SHELLS_PULL_SPEED 0.01f'), 'drift'),
    (('VR_SHELLS_PULL_OWN * vr_shells_apart', '0.0f * vr_shells_apart'), 'aiming-hand'),
    (('hand->squeeze < VR_SHELLS_PULL_GRIP', 'FALSE'), 'drift'),
    (('if (shells->back && !(shells->pump > 0.0f))', 'if (FALSE)'), 'let-go'),
    (('shells->back = shells->due = FALSE;', 'shells->back = FALSE;'), 'due'),
    (('if (hand->trigger)\n\t\tshells->due = FALSE;', ';'), 'due'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_shells', generated(fault)), case)
    assert status == CHECK_FAILED, f'{fault[0]!r} escaped {case}: {output}'
