"""The weapon in a headset's other hand is drawn, and shoots, at that hand wherever the game's pose has it
(port/linux/game/dual_wield.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    source = read('port/linux/game/dual_wield.c').replace('\r\n', '\n')
    code = '\n'.join(function(source, name) for name in ('dual_wield_origin', 'dual_wield_projectile_ray',
                                                         'dual_wield_node_matrices'))
    if fault:
        code = mutated(code, *fault)
    return (('under_test.inc', code),)


@pytest.mark.parametrize('case', ['posed', 'moved', 'shot', 'others'])
def test_case(case):
    status, output = run(build('dual_wield_drawn', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    # (its root taken for its origin)
    (('matrix4x3_multiply(root, &inverse, origin);', ''), 'posed'),
    (('matrix4x3_multiply(root, &inverse, origin);', ''), 'shot'),
    (('dual_wield_origin(object_index, &nodes[0], &origin);', 'dual_wield_origin(object_index, &grip, &origin);'), 'moved'),
    (('if (!model || model->nodes.count <= 0)\n\t\treturn;', ''), 'shot'),
])
def test_negative_control(fault, case):
    status, output = run(build('dual_wield_drawn', generated(fault)), case)
    assert status not in (0, 2), output
