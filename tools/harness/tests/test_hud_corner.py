"""A weapon's HUD drawn at the bottom right (port/linux/game/hud_corner.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = '\n'.join(read(f'port/linux/game/{name}').replace('\r\n', '\n') for name in ('hud_corner.h', 'hud_corner.c'))
    if fault:
        code = mutated(code, *fault)
    return (('under_test.inc', re.sub(r'^#include ".*"$', '', code, flags=re.M)),)


def test_corner():
    status, output = run(build('hud_corner', generated()), 'corner')
    assert status == 0, output


@pytest.mark.parametrize('fault', [
    ('if (!hud_corner.moving)\n\t\treturn;', ''),
    ('hud_corner.last.x = left;', ''),
    ('if (hud_corner.apart)\n\t\treturn;', ''),
    ('|| hud_corner.apart', ''),
    ('if (hud_corner.any)\n\t\thud_corner.reach', 'hud_corner.reach.x1 = 0.0f; if (hud_corner.any)\n\t\thud_corner.reach'),
    ('- hud_corner.reach.x0 -', '-'),
    ('- hud_corner.reach.y0 -', '-'),
    ('MAX(hud_corner.now.x1, hud_corner.last.x + across)', 'hud_corner.last.x + across * 0.5f'),
    ('hud_corner.reach = hud_corner.now;\n\thud_corner.moving = FALSE;', 'hud_corner.reach = hud_corner.now;'),
    ('if (hud_corner.hud_index != hud_index)', 'if (0)'),
])
def test_negative_control(fault):
    status, output = run(build('hud_corner', generated(fault)), 'corner')
    assert status == CHECK_FAILED, output
