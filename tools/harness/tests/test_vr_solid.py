"""Hands and weapons that stop at what is solid (port/linux/src/vr_solid.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["free", "stops", "slides", "tunnels", "barrel", "still", "corner", "rejoins", "walks", "crossed", "changed",
         "yields", "pressed", "slot", "along", "begins", "draws", "waved", "fits"]
CONTROLS = {
    # the step no shorter than what it may jump over
    "leaps": ("if (whole > most)\n\t\t\t\tsteps[hand] = most / whole;", "", "waved"),
    # the edges not looked at
    "edges": ("|| apart < 1e-5f)", "|| 1)", "tunnels"),
    # the turn not given way in
    "stiff": ("float const turn = 1.0f / (VR_SOLID_TURN * VR_SOLID_TURN);", "float const turn = 1e-9f;", "barrel"),
    # what was pushed too much not given back
    "sticky": ("if (push < -bound->pushed)\n\t\t\t\tpush = -bound->pushed;", "if (push < 0.0f)\n\t\t\t\tpush = 0.0f;",
        "crossed"),
    # it is never let go
    "caught": ("> VR_SOLID_FAR)", "> 1e9f)", "rejoins"),
    # ... or at once, not seen to go
    "jumps": ("solid->hands[hand].ease = VR_SOLID_EASE;", "", "rejoins"),
    # ... or let go into the wall it is at
    "blind": ("rejoins[hand] = vr_solid_back(solid, frame, hand, &backs[hand]);",
        "backs[hand] = frame->hands[hand].real, rejoins[hand] = 1;", "rejoins"),
    # ... or where its middle has room, its sides none
    "sides": ("if (bounds[index].apart < -VR_SOLID_DEEP)", "if (0)", "waved"),
    # what the bounds ask is done, though there is no room for it
    "jams": ("on[hand] && now[hand] < -VR_SOLID_DEEP && now[hand] < vr_solid_least(depth[hand])", "0", "waved"),
    # ... or it waits until they have none against anything
    "waits": ("if (vr_solid_fits(frame, hand, to))\n\t\treturn 1;", "return vr_solid_fits(frame, hand, to);", "along"),
    # the weapon waits for the bare hand
    "halts": ("if (bound->yields[0] > 0.0f && bound->yields[1] > 0.0f && bound->apart < pair)", "if (bound->apart < pair)",
        "pressed"),
    # what has no room is asked for again
    "stuck": ("bound->apart = bound->apart > 0.0f ? bound->apart : 0.0f;", "bound->apart += deep;", "slot"),
    # held from the first in what it began in
    "begun": ("if (!vr_solid_open(frame, hand, &raised))\n\t\treturn 0;", "", "begins"),
    # a weapon taken out before a wall is through it
    "drawn": ("*held = raised;\n\treturn 1;", "return 0;", "draws"),
    # the player's own way not known
    "stays": ("solid->hands[hand].held.place[axis] -= frame->moved[axis];", "", "walks"),
    # the weapons do not know of each other
    "crosses": ("int each_other = frame->each_other && on[0] && on[1],", "int each_other = 0,", "crossed"),
    # ... or the one still is as if fixed
    "yields": ("bound->yields[1] = bound->other >= 0 ? frame->hands[bound->other].yields : 0.0f;",
        "bound->yields[1] = 0.0f;", "crossed"),
    # one goes back into the other
    "alone": ("if (vr_solid_hands_bounds(frame->hands, goes, 0.0f, NULL, NULL) < 0.0f)", "if (0)", "waved"),
    # the free hand moves the weapon
    "heavy": ("bound->yields[0] = bound->other >= 0 ? frame->hands[bound->hand].yields : 1.0f;\n"
        "\t\t\tbound->yields[1] = bound->other >= 0 ? frame->hands[bound->other].yields : 0.0f;",
        "bound->yields[0] = 1.0f;\n\t\t\tbound->yields[1] = bound->other >= 0;", "yields"),
    # no longer the real hand itself when it is free
    "near": ("at[hand] = frame->hands[hand].real;\n\t\t\t\tcontinue;", "", "free"),
}


def generated(fault=None):
    header = "\n".join(read(f"port/linux/include/{name}.h") for name in ("vr_math", "vr_solid"))
    code = read("port/linux/game/vr_math.c") + "\n" + read("port/linux/src/vr_solid.c")
    for name in ("vr_math", "vr_solid"):
        code = code.replace(f'#include "{name}.h"', "")
    return (("under_test.inc", header + "\n" + (mutated(code, *fault) if fault else code)),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_solid", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_solid", generated((old, new))), case)
    assert status == CHECK_FAILED, output
