"""The window's picture of the headset's view (port/linux/src/vr_window.c, vr.window_view and vr.window_steady)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

FILES = ("port/linux/include/vr_math.h", "port/linux/game/vr_math.c", "port/linux/include/vr_window.h",
         "port/linux/src/vr_window.c")


def generated(fault=None):
    parts = [read(name).replace("\r\n", "\n") for name in FILES]
    if fault:
        parts[-1] = mutated(parts[-1], *fault)
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", "\n".join(parts), flags=re.M)),)


@pytest.mark.parametrize("case", ["rest", "tremor", "turn", "level", "reset", "crop", "field", "across", "before"])
def test_window(case):
    status, output = run(build("vr_window", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("case, fault", [
    ("rest", ("half[1] = half[0] / aspect;", "half[1] = half[0];")),
    ("tremor", ("#define VR_WINDOW_LAG 0.14f", "#define VR_WINDOW_LAG 0.01f")),
    ("turn", ("if (!vr_window_rays(eye, turn, half, tangents, rays))", "if (0)")),
    ("turn", ("vr_quaternion_toward(turn, eye, in, turn);", "vr_quaternion_toward(turn, eye, 1.0f, turn);")),
    ("turn", ("""		vr_quaternion_toward(window->first, eye, in, window->first);
		vr_quaternion_toward(window->steady, eye, in, window->steady);
""", "")),
    ("level", ("vr_window_level(window->steady, turn);", "memcpy(turn, window->steady, sizeof(turn));")),
    ("level", ("share = share < 0.0f ? 0.0f : share > 1.0f ? 1.0f : share;", "share = 1.0f;")),
    ("reset", ("vr_quaternion_angle(window->last, eye) > VR_WINDOW_CUT", "0")),
    ("crop", ("rays[1][0] = wide < high * aspect ? wide : high * aspect;", "rays[1][0] = wide;")),
    ("crop", ("(tangents[0] + tangents[1]) * 0.5f", "0.0f")),
    ("field", ("if (side ? reach > tangents[1] : reach < tangents[0])", "if (0)")),
    ("field", ("vr_rotate(turn, edge, seen);", "memcpy(seen, edge, sizeof(seen));")),
    ("field", ("if ((float)fabs(seen[0]) < VR_WINDOW_WIDEST * -seen[2])", "if (1)")),
    ("across", ("rows[row][3] = moved[row];", "rows[row][3] = apart[row];")),
    ("across", ("own->pose.position[axis] - other->pose.position[axis]", "other->pose.position[axis] - own->pose.position[axis]")),
    ("across", ("vr_window_turn(&own->pose, &other->pose, turn);", "vr_window_turn(&other->pose, &own->pose, turn);")),
    ("before", ("vr_window_turn(pose, place, turn);", "vr_window_turn(place, pose, turn);")),
    ("before", ("return from[2] > 0.0f;", "return 1;")),
])
def test_negative_control(case, fault):
    status, output = run(build("vr_window", generated(fault)), case)
    assert status == CHECK_FAILED, output
