"""A level's loading in the headset (port/linux/src/vr_loading.c, vr.loading)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402

FILES = ("port/linux/include/vr_math.h", "port/linux/game/vr_math.c", "port/linux/include/vr_loading.h",
         "port/linux/src/vr_loading.c")


def text(name):
    return read(name).replace("\r\n", "\n")


def generated(fault=None):
    parts = [text(name) for name in FILES]
    if fault:
        parts[-1] = mutated(parts[-1], *fault)
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", "\n".join(parts), flags=re.M)),)


@pytest.mark.parametrize("case", ["place", "built", "leave", "rays"])
def test_ring(case):
    status, output = run(build("vr_loading", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("case, fault", [
    ("place", ("yaw = (float)atan2(-way[0], -way[2]);", "yaw = 0.0f;")),
    ("place", ("vr_quaternion_multiply(turn, lean, loading->ring.orientation);",
               "vr_quaternion_multiply(head->orientation, lean, loading->ring.orientation);")),
    ("place", ("#define VR_LOADING_TURNED 0.62f", "#define VR_LOADING_TURNED 1.5f")),
    ("place", ("if (!loading->on || loading->leaving)", "if (1)")),
    ("built", ("done > loading->built && seconds > 0.0f", "seconds > 0.0f")),
    ("built", ("(1.0f - (float)exp(-seconds / VR_LOADING_LAG))", "0.2f")),
    ("built", ("	if (done >= 1.0f)\n		loading->built = 1.0f;\n	else if", "	if")),
    ("leave", ("if (loading->leaving && seconds > 0.0f)", "if (seconds > 0.0f)")),
    ("leave", ("if (!loading->on || loading->leaving)", "if (!loading->on)")),
    ("leave", ("#define VR_LOADING_LEAVES_MOST 0.034f", "#define VR_LOADING_LEAVES_MOST 9.0f")),
    ("rays", ("{ tangents[0], tangents[3], -1.0f }", "{ tangents[0], tangents[2], -1.0f }")),
    ("rays", ("vr_quaternion_multiply(back, eye->orientation, way);", "vr_quaternion_multiply(eye->orientation, back, way);")),
])
def test_negative_control(case, fault):
    status, output = run(build("vr_loading", generated(fault)), case)
    assert status == CHECK_FAILED, output


def test_the_band_tells_the_headset():
    """The headset's frame of a load is begun where the band is drawn, before its picture is presented."""
    render = text("source/interface/progress_bar.c")
    body = render[render.index("static void progress_bar_render(\n\treal progress)\n{"):]
    assert body.index("last_t= progress;") < body.index("vr_loading_at(PIN(progress, 0.f, 1.f));") < body.index("current_time=")
    openxr = text("port/linux/src/vr_openxr.c")
    at = function(openxr, "vr_loading_at")
    assert at.index("if (!vr.frame_begun)\n\t\tvr_frame_begin();") < at.index("vr.loading_now = 1;")
    present = function(openxr, "vr_present")
    assert present.index("vr_loading_eyes()") < present.index("stereo = ")


def test_the_shader_takes_what_it_is_given():
    shader = text("port/linux/src/vr_loading_gl.c")
    openxr = text("port/linux/src/vr_openxr.c")
    for name, kind, call in (("place", "vec4 place", "glUniform4fv(vr.loading_place, 1"),
                             ("rays", "vec4 rays[3]", "glUniform4fv(vr.loading_rays, 3"),
                             ("state", "vec2 state", "glUniform2f(vr.loading_state")):
        assert f"uniform {kind};" in shader, name
        assert call in openxr, name
