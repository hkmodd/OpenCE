"""The wind that a headset's player hears as they go fast (port/linux/src/vr_wind.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["sound", "speed", "plays"]
CONTROLS = {
    "click": ("in = sinf(0.5f * VR_WIND_PI * (1.0f + (float)frame / (float)VR_WIND_SEAM));", "in = 0.0f;", "sound"),
    "in-the-head": ("0.45f * shared + 0.89f * vr_wind_noise(&seed)", "shared", "sound"),
    "too-loud": ("* 12000.0f", "* 60000.0f", "sound"),
    "at-a-walk": ("#define VR_WIND_STARTS 9.0f", "#define VR_WIND_STARTS 5.0f", "speed"),
    "at-once": ("(seconds < VR_WIND_EASES ? seconds / VR_WIND_EASES : 1.0f)", "1.0f", "plays"),
    "always-made": ("if (!heard && !vr_wind.playing)", "if (0)", "plays"),
    "never-ends": ("vr_wind.playing = heard;", "vr_wind.playing = 0;", "plays"),
}


def generated(fault=None):
    code = read("port/linux/src/vr_wind.c").replace("\r\n", "\n")
    for name in ("vr_wind.h", "vr_wind_sound.h"):
        code = code.replace(f'#include "{name}"', read(f"port/linux/include/{name}"))
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_wind", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_wind", generated((old, new))), case)
    assert status == CHECK_FAILED, output
