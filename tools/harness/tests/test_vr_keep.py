"""A hand out of the headset's sight for a moment (port/linux/src/vr_keep.c): kept where it was beside the head."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["beside", "turned", "ends", "other", "moved"]
CONTROLS = {
    "stays-in-the-room": ("frame->head.position[axis] + keep->hand[hand].from_head[axis]", "keep->hand[hand].from_head[axis]", "beside"),
    "says-nothing": ("state->tracked = state->guessed = state->kept = 1;", "state->tracked = 1;", "beside"),
    "kept-though-seen": ("		state->kept = 0;\n", "", "beside"),
    "aim-not-turned": ("vr_rotate(state->grip.orientation, keep->hand[hand].aim_from, from);",
                       "memcpy(from, keep->hand[hand].aim_from, sizeof(from));", "turned"),
    "aim-as-the-grip": ("keep->hand[hand].aim_turned, state->aim.orientation);", "keep->hand[hand].aim_turned, back);", "turned"),
    "for-good": ("keep->hand[hand].unseen > VR_KEEP_SECONDS", "0", "ends"),
    "adds-up": ("			keep->hand[hand].unseen = 0.0f;\n", "", "ends"),
    "never-seen": ("!keep->hand[hand].known || ", "", "other"),
    "headset-off": ("!frame->focused || ", "", "moved"),
    "recentred": (" || keep->recentres != frame->recentres", "", "moved"),
}


def generated(fault=None):
    keep = read("port/linux/src/vr_keep.c").replace("\r\n", "\n")
    code = read("port/linux/include/vr_math.h") + "\n" + \
        read("port/linux/include/halo_vr.h").replace('#include "vr_math.h"', "") + "\n" + \
        read("port/linux/include/vr_keep.h").replace('#include "halo_vr.h"', "") + "\n" + \
        read("port/linux/game/vr_math.c").replace('#include "vr_math.h"', "") + "\n" + \
        (mutated(keep, *fault) if fault else keep).replace('#include "vr_keep.h"', "").replace('#include "vr_math.h"', "")
    return (("under_test.inc", code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_keep", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_keep", generated((old, new))), case)
    assert status == CHECK_FAILED, output
