"""What a dead player's hands did does nothing in the life after (vr_places_update, port/linux/game/vr_view.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402

FORGET = "damage_flags, _object_dead_bit))\n\t\t\tvr_places_forget();"
CONTROLS = {
    "in-the-life-after": ("opened", FORGET, "damage_flags, _object_dead_bit))\n\t\t\t(void)0;"),
    "only-as-it-is-gone": ("opened", "|| TEST_FLAG(unit->object." + FORGET, ")\n\t\t\tvr_places_forget();"),
    "the-switch": ("others", "vr_view.weapon_switches = vr_input_weapon_switches();\n\tvr_view.grab", "vr_view.grab"),
    "the-ground": ("others", "\tvr_view.grab_requests = vr_input_grab_request(&hand, &pulled);\n}", "}"),
    "the-unseen-too": ("unseen", "if (!unit || unit->unit.player_index == NONE || TEST_FLAG", "if (TRUE || TEST_FLAG"),
}


def generated(fault=None):
    places = "\n".join(re.sub(r"^#.*$", "", read(f"port/linux/game/vr_places.{kind}").replace("\r\n", "\n"), flags=re.M)
                       for kind in ("h", "c"))
    constants = "\n".join(re.findall(r"^#define VR_PLACE.*$", read("port/linux/game/vr_places.h").replace("\r\n", "\n"), re.M))
    view = read("port/linux/game/vr_view.c").replace("\r\n", "\n")
    code = "\n".join(function(view, name) for name in
                     ("vr_places_game_read", "vr_places_let_fall", "vr_places_forget", "vr_places_update"))
    return (("places.inc", constants + "\n" + places), ("view.inc", mutated(code, *fault) if fault else code))


@pytest.mark.parametrize("case", ["opened", "others", "unseen"])
def test_life(case):
    status, output = run(build("vr_life", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    case, old, new = CONTROLS[control]
    status, output = run(build("vr_life", generated((old, new))), case)
    assert status == CHECK_FAILED, output
