"""The energy sword in the game's hands (port/linux/game/vr_sword.c): a pause, a saved game, a film and a seat end what it
does; its lunge follows no foe that is carried; it turns the blows that would reach its player."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402

CASES = ["pause", "kept", "reverted", "one-wound", "unseen", "seat", "carried", "falls", "turns"]
FUNCTIONS = ["vr_sword_cut_new", "vr_sword_cuts_body", "vr_sword_hand_frame", "vr_sword_checkpoint", "vr_sword_unseen", "vr_sword_reverted", "vr_sword_frame",
             "vr_sword_tick", "vr_sword_lets_go", "vr_sword_biped_prepare", "vr_sword_turns"]
CONTROLS = {
    "cuts-in-a-pause": ("energy_sword_blade(weapon_index) < 1.0f || game_time_get_paused()", "energy_sword_blade(weapon_index) < 1.0f", "pause"),
    "asks-in-a-pause": ("		vr_lunge_given(&sword->asks);\n	}\n	else", "	}\n	else", "pause"),
    "cuts-unseen": ("game_time_get_paused() || is->kept)", "game_time_get_paused())", "kept"),
    "forgets-no-cut": ("	if (time < vr_swords.time)\n		vr_sword_checkpoint();\n", "", "reverted"),
    "three-wounds": ("cut.share < 1.0f && ++cut.quiet <= VR_SWORD_RIPE", "0", "one-wound"),
    "waits-for-ever": ("++cut.quiet <= VR_SWORD_RIPE", "1", "one-wound"),
    "out-of-the-past": ("vr_swords.time - cut.time > VR_SWORD_RIPE + 2", "0", "one-wound"),
    "tells-too-late": ("!network_vr_blow_asks() || !unit_try", "1 || network_vr_blow_asks() || !unit_try", "one-wound"),
    "never-whole": ("cut->share + share > 0.999f ? 1.0f : cut->share + share", "cut->share + share * 0.99f", "one-wound"),
    "all-one": ("cut->object_index == object_index && cut->hand == hand", "1", "one-wound"),
    "hums-on": ("	}\n	vr_sword_heard(TRUE);", "	}", "unseen"),
    "holds-on": ("		vr_swords.hands[hand].weapon_index = NONE;\n		vr_swords.hands[hand].was_valid = FALSE;", "", "unseen"),
    "goes-on-after-a-seat": ("		vr_swords.lunge.going.on = FALSE;\n	}\n	vr_sword_heard(game", "	}\n	vr_sword_heard(game", "seat"),
    "after-the-carried": ("if (target && target->object.parent_object_index != NONE)", "if (0)", "carried"),
    "stops-in-the-air": ("if (TEST_FLAG(biped_get(physics->biped_index)->biped.flags, _biped_airborne_bit))\n			return;", "", "falls"),
    "turns-another's": ("target_object_index != NONE ? target_object_index != parent_index :", "", "turns"),
    "turns-the-far": ("distance3d(blow, &unit->object.bounding_sphere_center) > ", "0.0f > ", "turns"),
    "of-a-sword-gone": ("|| !object_try_and_get(sword->weapon_index))", ")", "turns"),
}


def generated(fault=None):
    source = read("port/linux/game/vr_sword.c").replace("\r\n", "\n")
    state = source[source.index("/* ---------- structures */"):]
    state = state[:state.index("} vr_swords;") + len("} vr_swords;")]
    code = "\n".join(function(source, name) for name in FUNCTIONS)
    if fault:
        code = mutated(code, *fault)
    lunge = read("port/linux/include/vr_lunge.h") + "\n" + \
        read("port/linux/src/vr_lunge.c").replace("\r\n", "\n").replace('#include "vr_lunge.h"', "")
    return (("lunge.inc", lunge), ("blade.inc", read("port/linux/include/vr_blade.h")),
            ("view.inc", read("port/linux/game/vr_sword.h").replace('#include "math/real_math.h"', "")),
            ("state.inc", state), ("under_test.inc", code))


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_sword", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_sword", generated((old, new))), case)
    assert status == CHECK_FAILED, output
