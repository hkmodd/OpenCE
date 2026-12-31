"""The eyes of a headset's player while dead stay where they fell (port/linux/game/vr_death.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CONTROLS = {
    "flown-with-the-camera": ("body", "\t\t*eye = vr_death.place;\n", ""),
    "placed-each-frame": ("body", "\t\t\tvr_death.placed = TRUE;\n", ""),
    "no-cut-to-life": ("body", "boolean back = vr_death.dead;", "boolean back = FALSE;"),
    "through-the-wall": ("walls", "length = MAX(0.0f, collision.t * (length + margin) - margin);", ";"),
    "pushed-into-the-wall": ("walls", "MAX(0.0f, collision.t * (length + margin) - margin)", "collision.t * length"),
    "round-with-the-head": ("other", "vr_death_behind(eye, vr_death.yaw,", "vr_death_behind(eye, yaw,"),
    "in-steps": ("other", "nodes = render_interpolation_object_node_matrices(unit_index);", "nodes = NULL;"),
    "from-nowhere": ("unknown", "\t\tif (!vr_death.lived)\n\t\t\treturn cut;\n", ""),
}


def generated(fault=None):
    code = "\n".join(re.sub(r"^#include.*$", "", read(f"port/linux/game/vr_death.{kind}").replace("\r\n", "\n"), flags=re.M)
                     for kind in ("h", "c"))
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", ["body", "walls", "other", "unknown"])
def test_death(case):
    status, output = run(build("vr_death", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    case, old, new = CONTROLS[control]
    status, output = run(build("vr_death", generated((old, new))), case)
    assert status == CHECK_FAILED, output
