"""The sounds of the reload done by hand, a piece for each step (port/linux/game/vr_reload_sound.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run, structure  # noqa: E402


def generated(fault=None):
    sounds = read('source/sound/sound_definitions.h')
    types = '\n'.join(structure(read('source/tag_files/tag_groups.h'), name) for name in
                      ('tag_reference', 'tag_block', 'tag_data'))
    types += '\n'.join(structure(sounds, name) for name in ('sound_permutation', 'sound_definition'))
    code = '\n'.join(read(f'port/linux/game/{name}').replace('\r\n', '\n') for name in
                     ('vr_reload.h', 'vr_reload_sound.h', 'vr_reload_sound.c'))
    if fault:
        code = mutated(code, *fault)
    code = re.sub(r'^#include [<"].*[>"]$', '', code, flags=re.M)
    frame = function(read('port/linux/game/vr_reload.c'), 'vr_reload_frame_seconds')
    return (('under_test.inc', '\n'.join((types, read('port/linux/src/xbox_adpcm.h'), '#define VR_RELOAD_FRAMES 30.0f\n#define VR_SOUND_FIRST_PERSON_NODE 0x4000',
                                          code.replace('#ifndef HALO_GLES\n', frame_first(frame), 1)))),)


def frame_first(frame):
    return f'#ifndef HALO_GLES\n{frame}\n'


@pytest.mark.parametrize('case', ['cut', 'stereo', 'odd', 'taken', 'clacks', 'slide'])
def test_case(case):
    status, output = run(build('vr_reload_sound', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('best = 0.0f, frame = vr_reload_frame_seconds(script)', 'best = 0.0f, frame = 1.0f / 30.0f'), 'cut'),
    (('#define VR_RELOAD_SOUND_QUIET 0.00158f', '#define VR_RELOAD_SOUND_QUIET 0.1f'), 'cut'),
    (('bursts[index].to + after, index', 'bursts[index].to + 9 * after, index'), 'cut'),
    (('- before, 0) * block_size', '- before, 0) * XBOX_ADPCM_BLOCK_BYTES'), 'stereo'),
    (('#define VR_RELOAD_SOUND_EARLY 0.12f', '#define VR_RELOAD_SOUND_EARLY 0.30f'), 'slide'),
    (('#define VR_RELOAD_SOUND_SNAPS 0.15f', '#define VR_RELOAD_SOUND_SNAPS 0.0f'), 'slide'),
    (('#define VR_RELOAD_SOUND_OVER 10.0f', '#define VR_RELOAD_SOUND_OVER 0.5f'), 'slide'),
    (('\tif (loudest <= 0.0f)\n\t\treturn;\n', ''), 'odd'),
    (('vr_reload_sound.pending[index].sound_index = NONE;\n\t\t\tscript', 'script'), 'taken'),
    (('vr_reload_sound.known[index].pieces[step].to == 0)', 'FALSE)'), 'taken'),
    (('\t\tif (step > 0)\n', '\t\tif (FALSE)\n'), 'taken'),
    (('if (script->clacks)', 'if (FALSE)'), 'clacks'),
    (('block >= peak - rise', 'block >= peak'), 'clacks'),
    (('\t\tend = start;\n', ''), 'clacks'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_reload_sound', generated(fault)), case)
    assert status == CHECK_FAILED, f'{fault[0]!r} escaped {case}: {output}'
