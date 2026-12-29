"""The mixer's listener in a headset (port/linux/src/dsound_headset.inl), heard at each ear (headset_sound.c): the
time and the level between the ears round the head and near it, what tells behind and above, and the sound's way
between the ears while the head turns at 300 degrees a second.

    python tools/harness/tests/test_headset_sound.py metrics   the figures, beside those without the headset
    python tools/harness/tests/test_headset_sound.py bench     what it costs
"""

import subprocess
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, run  # noqa: E402
from harness.tests.test_mixer import build_mixer, generated  # noqa: E402

CASES = ["sphere", "sweep", "near", "cues", "turn", "hand", "jump", "axes", "stereo"]

# a fault in the headset's part, and the case that must catch it
NEGATIVE_CONTROLS = {
    # the sound's place from the head taken for the room's: the world turns with the head
    "head-locked": (("return;\n\t}\n\tfor (index = 0; index < 3; index++)\n\t\taxis[index] = turn[index] / angle;",
                     "return;\n\t}\n\tangle = 1.0f;\n\tcosine = 1.0f;\n\tsine = 0.0f;\n"
                     "\tfor (index = 0; index < 3; index++)\n\t\taxis[index] = turn[index] / angle;"), "turn"),
    # turned the other way
    "turned-back": (("turn[axis] = headset.turn[axis] * (float)ahead;", "turn[axis] = -headset.turn[axis] * (float)ahead;"),
                    "turn"),
    # each block's change in the 64 frames of a game's, then held
    "ramp-short": (("\t\t\tstream->ramp_frames = frames;", "\t\t\tstream->ramp_frames = PARAMETER_RAMP_FRAMES / 4;"), "turn"),
    # the ears swapped near by
    "ears-swapped": (("headset_near(radii, ear ? side : -side, near_field);",
                      "headset_near(radii, ear ? -side : side, near_field);"), "near"),
    # louder as it nears
    "power-grows": (("scale = sqrtf(far_power / power);", "scale = far_power > 0.0f && power > 0.0f ? 1.0f : 0.0f;"), "near"),
    # faded to the middle within 76 cm, as without a headset
    "middle": (("if (radii < HEADSET_NEAREST)", "if (radii < 8.7f)"), "near"),
    # no room: a hand's sound by the picture's steps
    "steps": (("stream->glide_frames = stream->gains_valid ? (unsigned long)(headset.period * OUTPUT_RATE) : 0;",
               "stream->glide_frames = 0;"), "hand"),
    # a recentre taken for a turn
    "recentre-turns": (("if (sine * speed > HEADSET_TURN_MOST ||", "if (0 * speed > HEADSET_TURN_MOST ||"), "jump"),
    # the sphere's surface term of the wrong order
    "sphere-order": (("(order + 1) / wave * surface[1][part]", "order / wave * surface[1][part]"), "sphere"),
    # the game's places taken by the mixer's axes, not by the listener they are from
    "axes": (("along[2] = dot3(offset, headset.game_front);", "along[2] = offset[2];"), "axes"),
    # a stereo sound panned, no more
    "stereo-panned": (("\t\t\t*hrtf_on = TRUE;\n\t\t\theadset_place", "\t\t\t*hrtf_on = FALSE;\n\t\t\theadset_place"), "stereo"),
    # behind taken for ahead
    "ahead-behind": (("azimuth = (180.0f / 3.14159265f) * atan2f(fabsf(right), ahead);",
                      "azimuth = (180.0f / 3.14159265f) * atan2f(fabsf(right), fabsf(ahead));"), "cues"),
}


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build_mixer(generated(), "headset_sound"), case)
    assert status == 0, output


@pytest.mark.parametrize("control", NEGATIVE_CONTROLS)
def test_negative_control(control):
    fault, case = NEGATIVE_CONTROLS[control]
    status, output = run(build_mixer(generated(fault=fault), "headset_sound"), case)
    assert status == CHECK_FAILED, f"the headset's listener with a fault ({control}) passed '{case}'"


if __name__ == "__main__":
    executable = build_mixer(generated(), "headset_sound")
    sys.exit(subprocess.run([str(executable), *(sys.argv[1:] or ["metrics"])]).returncode)
