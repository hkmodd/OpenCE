"""The player's own body in a headset, seated and on foot (port/linux/game/first_person_legs.c): in a vehicle's seat it was
turned by the vehicle's heading once too much, its forward being the seat's and not the world's."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run

FUNCTIONS = ('first_person_legs_name_has', 'first_person_legs_node', 'first_person_legs_headset_node', 'first_person_legs_stance',
             'first_person_legs_face', 'first_person_legs_node_matrices', 'first_person_legs_posed', 'first_person_legs_new_frame',
             'first_person_legs_chest')


def generated(fault=None):
    source = read('port/linux/game/first_person_legs.c').replace('\r\n', '\n')
    code = '\n'.join(re.findall(r'^#define FIRST_PERSON_LEGS_.*$', source, flags=re.M))
    code += '\n' + '\n'.join(re.findall(r'^static short first_person_legs_\w+_node = NONE;$', source, flags=re.M))
    code += '\n' + '\n'.join(function(source, name) for name in FUNCTIONS)
    if fault:
        code = mutated(code, *fault)
    return (('under_test.inc', code),)


@pytest.mark.parametrize('case', ['seated', 'foot', 'stood'])
def test_case(case):
    status, output = run(build('vr_seated_body', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('if (headset && !seated && !own)\n\t{', 'if (headset)\n\t{'), 'seated'),
    (('headset && !seated ? first_person_legs_headset_node', 'headset ? first_person_legs_headset_node'), 'seated'),
    (('if (headset && !seated && !own)\n\t{', 'if (0)\n\t{'), 'foot'),
    (('if (headset && !seated && !own)\n\t{', 'if (headset && !seated)\n\t{'), 'stood'),
    (('- (seated ? vr_render_seat_low() : 0.0f)', ''), 'seated'),
    (('(seated ? vr_render_seat_low() : 0.0f)', 'vr_render_seat_low()'), 'foot'),
    (('\t\tfirst_person_legs_node_matrices(object_index, object_get_node_matrices(object_index));', '\t\t;'), 'stood'),
    (('first_person_legs_chest_node == NONE && first_person_legs_wanted(object_index)', 'first_person_legs_chest_node == NONE'), 'stood'),
    (('!folded[index] && first_person_legs_name_has', 'first_person_legs_name_has'), 'seated'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_seated_body', generated(fault)), case)
    assert status == CHECK_FAILED, output
