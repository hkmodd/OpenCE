"""A VR session's trace, as the game writes it (port/linux/src/vr_trace.c) and tools/vr_trace.py reads it."""
import os
import re
import sys
from pathlib import Path

import pytest

TOOLS = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(TOOLS), str(TOOLS / 'harness')]
import vr_trace  # noqa: E402
from harness import CHECK_FAILED, build, enum_with, mutated, read, run, structure  # noqa: E402


def generated(fault=None):
    header = read('port/linux/include/halo_vr.h')
    code = read('port/linux/src/vr_trace.c').replace('\r\n', '\n')
    if fault:
        code = mutated(code, *fault)
    code = re.sub(r'^#include .*$|^(int config_boolean|void platform_log)\(.*;$|^extern .*$|^#(ifndef HALO_GLES|endif)$', '', code, flags=re.M)
    maths = read('port/linux/include/vr_math.h')
    return (('math.inc', structure(maths, 'vr_pose') + structure(maths, 'vr_fov')),
            ('states.inc', enum_with(header, 'VR_BUTTON_LOWER') + enum_with(header, 'VR_HAND_COUNT') + enum_with(header, 'VR_THUMB_PLACES') +
             structure(header, 'vr_hand') + structure(header, 'vr_frame')),
            ('under_test.inc', code))


def played(case, folder, fault=None):
    program = build('vr_trace', generated(fault))
    before = os.getcwd()
    os.chdir(folder)
    try:
        status, output = run(program, case)
    finally:
        os.chdir(before)
    return status, output, sorted(folder.glob('vr_trace-*.bin'))


def test_off(tmp_path):
    status, output, files = played('off', tmp_path)
    assert status == 0 and not files, output


def check(folder, fault=None):
    status, output, files = played('written', folder, fault)
    assert status == 0 and len(files) == 1, output
    data = files[0].read_bytes()
    records = list(vr_trace.read(data))
    frames = [record for record in records if isinstance(record, vr_trace.Frame)]
    lines = [record for record in records if isinstance(record, vr_trace.Line)]
    assert len(frames) == 4 and [line.text[:9] for line in lines] == ['vr: the h', 'vr: the h', 'xxxxxxxxx']
    assert [round(frame.time, 3) for frame in frames] == [0.011, 0.022, 0.033, 1.033]
    assert lines[1].text == 'vr: the hand lets go 7' and round(lines[1].time, 3) == 0.033 and len(lines[2].text) == 400
    left, right = frames[1].hands
    assert frames[1].head == (0, 1.5, 0) and frames[1].head_orientation[3] == 1
    assert right.position == (0.3, 0, -0.4) and abs(right.orientation[0] + 0.5) < 1e-4
    assert right.tracked and not right.guessed and frames[2].hands[1].guessed and not left.tracked
    assert right.squeeze == 1 and right.buttons == 32 and left.stick == (0, -1)
    assert left.position[0] == 32.767 and frames[2].hands[0].position[0] == -32.767
    assert abs(vr_trace.speeds(frames, 1)[1] - 4.5) < 0.1
    return data


def test_written(tmp_path):
    data = check(tmp_path)
    # a file cut short by a crash is read as far as it goes
    for cut in (1, 30, 66, 70):
        assert len(list(vr_trace.read(data[:-cut]))) in (5, 6)
    with pytest.raises(ValueError):
        list(vr_trace.read(b'nothing at all'))


def test_full(tmp_path):
    status, output, _ = played('full', tmp_path)
    assert status == 0, output


@pytest.mark.parametrize('fault', [
    ('whole >> 8 & 0xff', 'whole & 0xff'),
    ('(held->guessed != 0) << 1', '0'),
    ('length = VR_TRACE_LINE;', ';'),
    ('now >> 8 * byte', 'now'),
    ('value <= -32767.0f ? -32767 :', ''),
])
def test_negative_control(fault, tmp_path):
    with pytest.raises((AssertionError, ValueError)):
        check(tmp_path, fault)


def test_negative_control_full(tmp_path):
    status, output, _ = played('full', tmp_path, ('vr_trace.written + (long)size > VR_TRACE_MOST ||', ''))
    assert status == CHECK_FAILED, output
