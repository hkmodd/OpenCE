"""A headset's player's body posed from the head and the hands (port/linux/game/vr_body.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = re.sub(r'^#include.*$', '', read('port/linux/game/vr_body.c').replace('\r\n', '\n'), flags=re.M)
    header = re.sub(r'^#include.*$', '', read('port/linux/game/vr_body.h').replace('\r\n', '\n'), flags=re.M)
    if fault:
        code = mutated(code, *fault)
    return (('vr_body.h', header), ('under_test.inc', code))


@pytest.mark.parametrize('case', ['stand', 'hands', 'far', 'lost', 'crouch', 'lean', 'hop', 'size', 'legs', 'steps', 'neck', 'astride', 'bones',
                                  'wild'])
def test_case(case):
    status, output = run(build('vr_body', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('wrist.scale = nodes[model->arms[side][_vr_body_lower]].scale;', ';'), 'hands'),
    (('point_from_line3d(&target->eyes, &head.up, -VR_BODY_EYES_DOWN, &posed[model->head].position);',
      'posed[model->head].position = target->eyes;'), 'stand'),
    (('matrix4x3_multiply(&to, &inverse, &posed[arm[_vr_body_end]]);', 'posed[arm[_vr_body_end]] = to;'), 'hands'),
    (('- back.forward.n[index] * 0.5f -', '+ back.forward.n[index] * 2.0f -'), 'hands'),
    (('point_from_line3d(&root, &reach, MIN(excess, VR_BODY_SHOULDER_GIVE), &root);', ''), 'far'),
    (('if (hips->z < target->origin.z + VR_BODY_HIPS_LEAST)', 'if (0)'), 'crouch'),
    (('PIN(down * VR_BODY_SQUAT_BACK, 0.0f, VR_BODY_SQUAT_MOST)', '0.0f'), 'crouch'),
    (('+ (neck->y - posed->y) * share', '+ (neck->y - posed->y)'), 'lean'),
    (('distance = PIN(distance, (real)fabs(upper - lower) + 0.01f, (upper + lower) * VR_BODY_STRAIGHT);', ''), 'hop'),
    (('nodes[index].scale *= target->size;', ''), 'size'),
    (('vr_body_scale_point(&target->origin, scale, &scaled.eyes);', ''), 'size'),
    (('vr_body_turned(&game[leg[_vr_body_end]], &target->origin, sine, cosine,',
      'vr_body_turned(&game[leg[_vr_body_end]], &target->origin, 0.0f, 1.0f,'), 'legs'),
    (('point_from_line3d(&ball, &foot->left, VR_BODY_BALL_AHEAD, &ball);', ''), 'steps'),
    (('foot->position.z -= rise * target->step_less;', 'foot->position.z -= rise * 0.0f;'), 'steps'),
    (('scaled.foot_shift[index].i *= scale;', ''), 'steps'),
    (('target->foot_shift[side], 1.0f,', 'target->foot_shift[side], 0.0f,'), 'steps'),
    (('target->neck_given ? 1.0f : VR_BODY_HIPS_SHARE', '0.0f'), 'neck'),
    (('share = back = 0.0f;', ';'), 'astride'),
    (('posed[model->pelvis].position = target->hips;', ';'), 'astride'),
    (('end = target->feet[side];', ';'), 'astride'),
    (('pole = target->knees[side];', 'pole.i = -1.0f;'), 'astride'),
    (('vr_body_scale_point(&target->origin, scale, &scaled.hips);', ''), 'astride'),
    (('vr_body_scale_point(&target->origin, scale, &scaled.feet[index]);', ''), 'astride'),
    (('bones->parents[bones->arms[side][bone]] != bones->arms[side][bone - 1] ||', '0 ||'), 'bones'),
    (('node->parent_node_index >= index ||', ''), 'bones'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_body', generated(fault)), case)
    assert status == CHECK_FAILED, output
