"""A tank's driver in a headset shut in under the hatch (port/linux/game/vr_hatch.c): what shuts and opens it, and the
shell of glass and metal round them."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = read("port/linux/game/vr_hatch.c").replace("\r\n", "\n")
    header = read("port/linux/game/vr_hatch.h").replace("\r\n", "\n")
    if fault:
        code = mutated(code, *fault)
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", header + "\n" + code, flags=re.M)),)


@pytest.mark.parametrize("case", ["duck", "hand", "button", "low", "shell"])
def test_case(case):
    status, output = run(build("vr_hatch", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("fault,case", [
    (("#define VR_HATCH_DUCKS 0.2f", "#define VR_HATCH_DUCKS 0.0f"), "duck"),
    (("up < -VR_HATCH_DUCK && aside < -up * VR_HATCH_LEAN", "up < -VR_HATCH_DUCK && aside < 9.0f"), "duck"),
    (("up > VR_HATCH_RISE ? 1", "up > -VR_HATCH_RISE ? 1"), "duck"),
    (("#define VR_HATCH_SETTLES 3.0f", "#define VR_HATCH_SETTLES 3000.0f"), "duck"),
    (("hand > VR_HATCH_TAKES ? 1 : -1", "1"), "hand"),
    (("now->hand < hatch->pulled - VR_HATCH_PULL", "now->hand < hatch->pulled"), "hand"),
    (("now->hand_valid && hand > VR_HATCH_PUSH ? 2 : 0", "0"), "hand"),
    (("hatch->since >= VR_HATCH_WAIT && ", ""), "button"),
    # who sits lower than they did is ducking for good
    (("hatch->rest[2] = now->head[2];", ";"), "low"),
    # ... and the roof is as high as it was for them
    (("hand = now->hand - hatch->rest[2];", "hand = now->hand;"), "low"),
    # opened on the toes, that is where they sit
    (("if (now->head[2] < hatch->rest[2])", "if (1)"), "duck"),
    (("hatch->shut && hatch->since > VR_HATCH_DARK", "hatch->shut"), "button"),
    (("sector < VR_HATCH_SECTORS && row", "sector < VR_HATCH_SECTORS - 1 && row"), "shell"),
    (("{ 0.86f, -1.000f }, { 0.0f, -1.000f }", "{ 0.86f, -1.000f }, { 0.5f, -1.000f }"), "shell"),
])
def test_negative_control(fault, case):
    status, output = run(build("vr_hatch", generated(fault)), case)
    assert status == CHECK_FAILED, output
