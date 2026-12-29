"""A long weapon's stock at the shoulder (port/linux/src/vr_stock.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["steadies", "away", "turns", "bounded", "blends", "glance", "lost"]
CONTROLS = {
    "no-stock": ("* stock->share;\n\tfor", "* 0.0f;\n\tfor", "steadies"),
    "the-hands-alone": ("#define VR_STOCK_REST 1.0f", "#define VR_STOCK_REST 20.0f", "steadies"),
    "everywhere": ("#define VR_STOCK_FAR 0.28f", "#define VR_STOCK_FAR 1.0f", "away"),
    "late": ("VR_STOCK_TURNS * speed", "0.0f * speed", "turns"),
    "unbounded": ("error = 1.0f / sqrtf(1.0f + error / (VR_STOCK_MOST * VR_STOCK_MOST));", "error = 1.0f;", "bounded"),
    "snaps": ("#define VR_STOCK_EASE 0.15f", "#define VR_STOCK_EASE 0.001f", "lost"),
    "by-the-estimate": ("VR_STOCK_LINE * (line[axis] - stock->line[axis])", "0.2f * (line[axis] - stock->way[axis])", "glance"),
    "says-it-twice": ("stock->settled ? stock->share > 0.1f : stock->share > 0.9f", "1", "blends"),
    "keeps-a-lost-hand": ("!off_hand->tracked ||", "", "lost"),
    "the-other-shoulder": ("left_handed ? -VR_STOCK_SIDE : VR_STOCK_SIDE", "left_handed ? 0.25f : -0.25f", "steadies"),
}


def generated(fault=None):
    header = "\n".join(read(f"port/linux/include/{name}.h") for name in ("vr_math", "halo_vr", "vr_stock"))
    code = read("port/linux/game/vr_math.c") + "\n" + read("port/linux/src/vr_stock.c")
    header = header.replace('#include "vr_math.h"', "")
    for name in ("vr_math", "halo_vr", "vr_stock"):
        code = code.replace(f'#include "{name}.h"', "")
    return (("under_test.inc", header + "\n" + (mutated(code, *fault) if fault else code)),)


@pytest.mark.parametrize("hand", ["right", "left"])
@pytest.mark.parametrize("case", CASES)
def test_case(case, hand):
    status, output = run(build("vr_stock", generated()), ("left-" if hand == "left" else "") + case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_stock", generated((old, new))), case)
    assert status == CHECK_FAILED, output
