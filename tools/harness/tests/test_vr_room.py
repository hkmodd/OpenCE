"""The body follows the head across the room, and nothing else that moves the unit is a walk (port/linux/game/vr_view.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402

CASES = ("step", "hook", "fall", "stick", "leap", "thrown", "carried")


def generated(fault=None):
    source = read("port/linux/game/vr_view.c").replace("\r\n", "\n")
    code = "\n".join(re.findall(r"^#define VR_(?:ROOM_\w+|HEAD_REACH) .*$", source, re.M)) + "\n"
    code += re.search(r"^enum\n\{\n\t_vr_room_none,.*?^\};\n", source, re.M | re.S).group(0)
    names = [name for name in ("vr_room_walked", "vr_room_slip", "vr_room_follow", "vr_render_room") if f"{name}(\n" in source]
    code += "\n".join(function(source, name) for name in names)
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_room(case):
    status, output = run(build("vr_room", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("case, fault", [
    ("hook", ("|| vr_hook_flying()", "")),
    ("fall", ("vr_view.room_settle > 0.0f && !airborne", "vr_view.room_settle > 0.0f")),
    ("thrown", ("vr_room_walked(head, local, vr_view.room_body);",
                "{ vr_view.room_body[0] += local[0]; vr_view.room_body[1] += local[1]; }")),
    ("carried", ("vr_hook_flying() || carried", "vr_hook_flying()")),
    ("stick", ("share = MIN(VR_ROOM_SLIP * way / apart, 1.0f);", "share = 0.0f;")),
    ("stick", ("share = MIN(VR_ROOM_SLIP * way / apart, 1.0f);", "share = 1.0f;")),
    ("step", ("vr_room_walked(head, local, vr_view.room_body);", ";")),
    ("leap", ("vr_view.room = state == _vr_room_on_foot;", "vr_view.room = state == _vr_room_on_foot && !airborne;")),
])
def test_negative_control(case, fault):
    status, output = run(build("vr_room", generated(fault)), case)
    assert status == CHECK_FAILED, output


def test_near_is_where_a_walk_begins():
    """vr_view.c's VR_ROOM_NEAR and vr_input.c's VR_ROOM_START are one distance."""
    near = re.search(r"#define VR_ROOM_NEAR (\S+)", read("port/linux/game/vr_view.c")).group(1)
    assert near == re.search(r"#define VR_ROOM_START (\S+)", read("port/linux/src/vr_input.c")).group(1)
