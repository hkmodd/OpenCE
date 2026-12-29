"""How each weapon sits in the hand, written and set by the hands (port/linux/src/vr_trim.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["reads", "bad", "writes", "none", "left-none", "hands", "left-hands", "buttons", "changed", "gone",
         "idle", "place", "left-place"]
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
    "never-lets-go": ("\t\tif (hand->holds)\n\t\t\tdid |= VR_TRIM_KEPT;\n\t\thand->on = able;", "\t\thand->on = able;", "buttons"),
    "any-weapon-goes-on": ("(hand->holds && strncmp(hand->name, frame->weapon, VR_TRIM_NAME - 1))", "0", "changed"),
    "the-grip-goes-on": ("hand->gripped = frame->grip;\n\t\thand->pulled", "hand->pulled", "changed"),
    "resets-another": ("vr_trim_about(hand, frame->weapon, trim);\n\t\thand->holds = 0;", "hand->holds = 0;", "changed"),
    "kept-as-taken": ("\thand->has = *trim;\n\treturn did;", "\treturn did;", "gone"),
    "forgets-what-it-took": ("vr_trim_about(hand, frame->weapon, trim);\n\t\thand->holds = 1;", "hand->holds = 1;", "gone"),
    "waits-for-a-weapon": ("hand->idle + frame->seconds", "hand->idle + (able ? frame->seconds : 0.0f)", "idle"),
    "any-grip-is-use": ("(able && frame->grip)", "frame->grip", "idle"),
    "ends-in-use": ("!frame->on || (able && frame->grip)", "!frame->on", "idle"),
    "straight-place": ("vr_rotate(lies, place, turned);", "vr_rotate(hand, place, turned);", "place"),
    "place-the-other-way": ("vr_trim_lies(trim, left, pitch, lies);\n\tvr_trim_lies(&none", "vr_trim_lies(trim, !left, pitch, lies);\n\tvr_trim_lies(&none", "left-place"),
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
