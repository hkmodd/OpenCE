"""A closed fist's punch (port/linux/src/vr_fist.c), and where it takes the game's melee's stead."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402

CASES = ["lands", "late", "open", "again", "leap", "throw"]
CONTROLS = {
    "at-once": ("fist->touched < VR_FIST_TOUCHES)", "0)", "lands"),
    "never-struck": ("fist->struck = 1;", "", "lands"),
    "any-speed": ("|| fist->fastest < least", "", "lands"),
    "forgets": ("#define VR_FIST_FORGETS 15.0f", "#define VR_FIST_FORGETS 500.0f", "late"),
    "open-hand": ("if (!closed)", "if (0)", "open"),
    "no-draw-back": ("if (speed < VR_FIST_REST)", "if (0)", "again"),
    "waits": ("#define VR_FIST_WAIT 0.12f", "#define VR_FIST_WAIT 0.6f", "again"),
    "any-leap": ("if (speed > VR_FIST_MOST)", "if (0)", "leap"),
    "no-weight": ("* weight * weight / length", "* weight / length", "throw"),
    "flat": ("#define VR_FIST_LIFTS_HARD 0.60f", "#define VR_FIST_LIFTS_HARD 0.25f", "throw"),
    "into-the-ground": ("(up > 0.0f ? up : 0.0f)", "up", "throw"),
}


def generated(fault=None):
    code = read("port/linux/include/vr_fist.h") + "\n" + \
        read("port/linux/src/vr_fist.c").replace("\r\n", "\n").replace('#include "vr_fist.h"', "")
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_fist", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_fist", generated((old, new))), case)
    assert status == CHECK_FAILED, output


def test_a_hand_that_takes_hits_no_vehicle():
    body = function(read("port/linux/src/vr_input.c").replace("\r\n", "\n"), "vr_fists")
    assert "!settings->board_reach[hand] &&" in body and "!settings->grab_reach[hand])" in body


@pytest.mark.parametrize("fault", [None, ("if (late < 0 || late > VR_PUNCH_LATE)", "if (0)"), ("late < 0 ||", ""),
                                   ("#define VR_PUNCH_LATE 2", "#define VR_PUNCH_LATE 1")])
def test_a_fist_that_no_tick_dealt_is_none(fault):
    source = read("port/linux/game/vr_punch.c").replace("\r\n", "\n")
    code = source[source.index("/* ---------- constants */"):source.index("/* ---------- code */")] + \
        function(source, "vr_punch_strikes") + function(source, "vr_player_punches")
    status, output = run(build("vr_fist_late", (("under_test.inc", mutated(code, *fault) if fault else code),)), "late")
    assert status == (CHECK_FAILED if fault else 0), output


def test_whose_game_it_is():
    """Its own, or a VR server's, a client's too (its host deals the blow: network_vr_blow.c), against other players as
    well; on a normal server it stays the game's melee."""
    body = function(read("port/linux/game/vr_view.c").replace("\r\n", "\n"), "vr_render_fists")
    assert "vr_render_alone()" in body
    assert "|| vr_rules_active())" in body and "game_engine_running" not in body


def test_a_fist_is_a_fist():
    """whatever the other hand carries, but a zombie's (the host's own: units.c; a guest's: network_vr_blow.c)"""
    melee = function(read("source/units/units.c").replace("\r\n", "\n"), "unit_cause_player_melee_damage")
    at = melee.index("if (vr_player_punch_lands(unit_index) && !infection_unit_is_zombie(unit_index)")
    assert melee.index("melee_damage_effect_index = unit_definition->unit.melee_damage.index") < at
    assert at < melee.index("damage_data_new(&damage_data, melee_damage_effect_index)")


def test_a_fist_in_the_campaign():
    """whose maps' globals list no weapon: the rifle's all the same, not the cyborg's own blow, which kills"""
    fist = function(read("source/units/units.c").replace("\r\n", "\n"), "unit_fist_melee_damage")
    listed, named = fist.index("unarmed_melee_weapon_definition_index()"), fist.index("tag_loaded(WEAPON_DEFINITION_TAG")
    assert listed < named and '"weapons\\\\assault rifle\\\\assault rifle"' in fist


@pytest.mark.parametrize("fault", [None, ("&& !vr_input_fist(hand)", ""), ("player_melee_ticks && !vr_input_fist(hand)", "player_melee_ticks && 0")])
def test_a_fist_waits_for_no_melee(fault):
    code = function(read("port/linux/game/vr_view.c").replace("\r\n", "\n"), "vr_melee_update")
    status, output = run(build("vr_fist_touch", (("under_test.inc", mutated(code, *fault) if fault else code),)), "touches")
    assert status == (CHECK_FAILED if fault else 0), output
