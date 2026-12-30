"""A biped gets out of an object that has no collision model (an MCC map's): its place is found, and nothing unfilled read."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run


def generated(fault=None):
    code = function(read('source/units/bipeds.c'), 'biped_fix_position')
    return (('under_test.inc', mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize('case', ['no-model', 'model'])
def test_case(case):
    status, output = run(build('biped_fix_position', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('(!line_of_sight_has_model || !collision_model_test_pill(', '(line_of_sight_has_model * 0 || !collision_model_test_pill('), 'no-model'),
    (('(!line_of_sight_has_model || !collision_model_test_pill(', '(line_of_sight_has_model * 0 + 1 || !collision_model_test_pill('), 'model'),
])
def test_negative_control(fault, case):
    status, output = run(build('biped_fix_position', generated(fault)), case)
    assert status == CHECK_FAILED, output
