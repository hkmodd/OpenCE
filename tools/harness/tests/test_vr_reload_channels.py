"""Every step of a reload by hand is heard, however soon after the one before it (sound_manager.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402
from harness.audio import manager_types  # noqa: E402

CASES = ['steps', 'game', 'many']
NEGATIVE_CONTROLS = {
    # the original's rule: one of a weapon's at a time, for half a second
    'one-channel': (('!vr_reload_sound_piece(sound_index) &&', ''), 'steps'),
    'every-sound': (('!vr_reload_sound_piece(sound_index) &&', 'FALSE &&'), 'game'),
    'more-than-one': (('summary->like_source_count < summary->maximum_source_instance_count)', 'TRUE)'), 'many'),
}


def generated(fault=None):
    manager = read('source/sound/sound_manager.c')
    code = '\n'.join(function(manager, name) for name in ('sound_channel_summary_build', 'sound_find_like_channel',
                                                          'sound_find_channel'))
    if fault:
        code = mutated(code, *fault)
    return (('types.inc', manager_types()), ('under_test.inc', code))


@pytest.mark.parametrize('case', CASES)
def test_case(case):
    status, output = run(build('vr_reload_channels', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('control', NEGATIVE_CONTROLS)
def test_negative_control(control):
    fault, case = NEGATIVE_CONTROLS[control]
    status, output = run(build('vr_reload_channels', generated(fault)), case)
    assert status == CHECK_FAILED, f'{control} escaped {case}: {output}'
