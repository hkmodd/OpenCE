"""How each weapon sits in the hand, written and set by the hands (port/linux/src/vr_trim.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["reads", "bad", "writes", "none", "left-none", "hands", "left-hands", "buttons"]
CONTROLS = {
    "any-weapon": ("vr_trim_named(name, weapon))\n\t\t\t*trim", "1)\n\t\t\t*trim", "reads"),
    "no-most": ("return value > most ? most : value < -most ? -most : value;", "return value + 0.0f * most;", "reads"),
    "no-number": ("after == from || after > end ||", "", "bad"),
    "not-finite": (" || !vr_finite(&values[index], 1)", "", "bad"),
    "more-than-five": ("index < 4 ? *from != ',' : from != end", "index < 4 && *from != ','", "bad"),
    "twice": ("if (kind && !vr_trim_named(name, weapon))", "if (kind)", "writes"),
    "cut-short": ("return more < 0 || more >= size - length ? -1 : length + more;", "return length + more;", "writes"),
    "one-hand": ("(left ? trim->yaw : -trim->yaw)", "-trim->yaw", "left-none"),
    "one-side": ("(left ? -trim->right : trim->right)", "trim->right", "left-none"),
    "jumps": ("memcpy(hand->place, place, sizeof(place));", "", "hands"),
    "forgets-the-pitch": (" - frame->pitch) /", ") /", "hands"),
    "about-the-main-hand": ("vr_rotate(by, away, offset);", "memcpy(offset, away, sizeof(away));", "hands"),
    "held-is-pressed": ("frame->grip && hand->on && !hand->gripped", "frame->grip && !hand->gripped", "buttons"),
    "never-lets-go": ("did = hand->on && hand->holds ? VR_TRIM_KEPT : 0;", "did = 0;", "buttons"),
}


def generated(fault=None):
    header = read("port/linux/include/vr_math.h") + "\n" + read("port/linux/include/vr_trim.h")
    code = read("port/linux/game/vr_math.c") + "\n" + read("port/linux/src/vr_trim.c")
    for name in ("vr_math", "vr_trim"):
        code = code.replace(f'#include "{name}.h"', "")
    return (("under_test.inc", header + "\n" + (mutated(code, *fault) if fault else code)),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_trim", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_trim", generated((old, new))), case)
    assert status == CHECK_FAILED, output
