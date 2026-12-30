"""A foe's vehicle boarded by a headset's player: on by the hand and the hook, the canopy, the driver beaten or thrown, the seat, every
way off, and a view with nothing in it to be sick of (port/linux/game/vr_board.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, mutated, read, run, structure  # noqa: E402

CASES = ["hand", "where", "hook", "canopy", "beaten", "killed", "tough", "grabbed", "jabbed", "shot", "outward", "arms", "steady", "leap", "opened", "ends", "apart", "leaves",
         "swept", "view", "steers", "legs", "asks", "guest", "others", "fuzz"]
CONTROLS = {
    "friends-too": ("up.k < VR_BOARD_OVER || !vr_board_foe(driver_index))", "up.k < VR_BOARD_OVER)", "hand"),
    "closed-hand": ("hands->hand[index].closed && !vr_board->hand[index].closed &&", "hands->hand[index].closed &&", "hand"),
    "unset": ('vr_active() && config_boolean("vr.board_foes")', 'vr_active()', "where"),
    "asks-nothing": ("	return vr_board == vr_board_own && network_game_distributed_client();", "	return FALSE;", "asks"),
    "opens-it-itself": ("	else\n		unit_open(vr_board->vehicle_index);", "	unit_open(vr_board->vehicle_index);", "asks"),
    "unanswered": ("!vr_board->known && vr_board->ticks > VR_BOARD_KNOWN_TICKS", "0", "asks"),
    "any-ride": ("vr_board->vehicle_index != NONE && vr_board->count == word->count)\n		{\n			if", "vr_board->vehicle_index != NONE)\n		{\n			if", "asks"),
    "corrected-at-once": ("	vr_board->settles = VR_BOARD_SETTLES;\n", "", "asks"),
    "same-ride": ("		vr_board->count++;\n", "", "asks"),
    "any-word": ("vr_board->vehicle_index == word->vehicle_index &&\n		vr_board->count == word->count", "vr_board->vehicle_index == word->vehicle_index", "guest"),
    "through-the-canopy": ("vr_board->thrown = vr_board->open && vr_board->reached;", "vr_board->thrown = vr_board->reached;", "guest"),
    "any-speed": ("if (magnitude_squared3d(&over) <= most * most)", "if (1)", "guest"),
    "untold-ride": ("		network_vr_board_tell(vr_board->unit_index, _network_vr_board_seat, vehicle_index, seat_index, vr_board->count);\n", "", "guest"),
    "from-anywhere": ("(vr_board == vr_board_own ? 0.0f : VR_BOARD_BEHIND)", "99.0f", "guest"),
    "from-near-alone": ("(vr_board == vr_board_own ? 0.0f : VR_BOARD_BEHIND)", "0.0f", "guest"),
    "their-canopy": ("!vr_board->open && vr_board == vr_board_own)", "!vr_board->open)", "guest"),
    "their-landing": ("		network_vr_hook_lands_softly(vr_board->unit_index);", "		;", "guest"),
    "run-over": ("|| vr_board_roped(biped_index, vehicle_index)", "", "hook"),
    "their-rope": ("network_vr_hook_held(biped_index, (short)hand)", "network_vr_hook_held(NONE, (short)hand)", "guest"),
    "from-the-way-there": ("vr_board->open && vr_board->reached;", "vr_board->open;", "guest"),
    "told-late": ("			vr_board->count = word->count;\n			vr_board_tells_on();\n", "			vr_board->count = word->count;\n", "guest"),
    "the-hosts-setting": ("!cinematic_in_progress() && config_boolean(\"vr.board_foes\")", "!cinematic_in_progress()", "guest"),
    "a-friend-thrown": ("	/* (another player who rode it too has the seat) */\n	if (driver_index != NONE && !vr_board_foe(driver_index))", "	if (0)", "guest"),
    "a-friend-ridden": ("	long driver_index = vr_board_driver(vehicle);\n\n	if (driver_index != NONE && !vr_board_foe(driver_index))", "	long driver_index = vr_board_driver(vehicle);\n\n	if (0)", "asks"),
    "end-lost": ("			network_vr_board_send(unit_index, _network_vr_board_off, word->vehicle_index, 0, word->count, NULL);", "			;", "asks"),
    "eastward": ("			vr_board_sets_course(vr_board_vehicle(word->vehicle_index));\n", "", "others"),
    "told-anew": ("vr_board->vehicle_index != word->vehicle_index || vr_board->count != word->count)\n	{\n		vr_board_clear();", "TRUE)\n	{\n		vr_board_clear();", "others"),
    "fought-by-all": ("	if (network_game_distributed_client())\n	{", "	if (0)\n	{", "others"),
    "any-server": ("(vr_render_alone() || vr_rules_active())", "(vr_render_alone() || vr_rules_active() || 1)", "where"),
    "from-afar": ("distance3d(chest, &hips) > (VR_BOARD_FROM +", "0 > (VR_BOARD_FROM +", "hook"),
    "left-behind": ("add_vectors3d(&to, &vehicle->object.translational_velocity, &physics->new_velocity);",
                    "physics->new_velocity = to;", "hook"),
    "open-at-once": ("vr_board->canopy_blows >= VR_BOARD_CANOPY_BLOWS", "1", "canopy"),
    "shut-shell": ("collision->object_index = vr_board->driver_index;", ";", "canopy"),
    "hull-eats-blows": ("\t\treturn FALSE;\n\t}\n\treturn TRUE;\n}\n\nvoid vr_board_struck", "\t\treturn FALSE;\n\t}\n\treturn FALSE;\n}\n\nvoid vr_board_struck", "canopy"),
    "opens-by-itself": ("if (vr_board->hand[index].fastest < VR_BOARD_PULL_SPEED)", "if (0)", "canopy"),
    "shield-or-not": ("off = driver->object.shield_vitality <= 0.0f || ", "off = TRUE || ", "beaten"),
    "falls-between": ("if (vr_board->driver_index == NONE && !vr_board_sits())", "if (0)", "beaten"),
    "untold": ("ai_handle_exit_vehicle(driver_index, vr_board->vehicle_index);", ";", "beaten"),
    "dropped-dead": ("if (vr_board->struck)\n\t\t\tvr_board_off(vr_board->driver_index, FALSE);", "", "killed"),
    "for-ever": ("|| vr_board->driver_blows >= VR_BOARD_DRIVER_BLOWS", "", "tough"),
    "thrown-anyhow": ("vr_board->throw_way = way;", ";", "grabbed"),
    "pushed-off": ("vr_board->hand[index].holds == _vr_board_driver && vr_board_jabs(hands, &moved)", "0", "jabbed"),
    "never-pulled": ("dot_product3d(&way, &at) > VR_BOARD_JAB_AT * gone", "1", "jabbed"),
    "shot-off": ("object_index != vr_board->vehicle_index && object->object.parent_object_index != vr_board->vehicle_index", "1", "shot"),
    "tied-to-the-level": ("return vr_board->hooked > VR_BOARD_HOOKED_TICKS;", "return FALSE;", "shot"),
    "off-by-a-fist": ("return vr_board->hooked > VR_BOARD_HOOKED_TICKS;", "return vr_board->hooked > 0;", "shot"),
    "adds-up": ("level && !here ? vr_board->hooked + 1 : 0", "level && !here ? vr_board->hooked + 1 : vr_board->hooked", "shot"),
    "from-the-games-exit": ("object_set_position(driver_index, &place, NULL, NULL);", ";", "outward"),
    "back-into-the-hull": ("vr_boards[index].apart[1].ticks > 0 && physics->biped_index", "0 && physics->biped_index", "outward"),
    "runs-astride": ("vr_rules_active() && !vr_board_rides(vr_view.unit_index, NONE)", "vr_rules_active()", "arms"),
    "world-hand": ("matrix4x3_inverse_transform_point(root, palm, &local);\n\tif (!hands", "local = *palm;\n\tif (!hands", "steady"),
    "hard-fall": ("vr_hook_soften(vr_board->unit_index);", ";", "leap"),
    "again-at-once": ("vr_board->again = VR_BOARD_AGAIN_TICKS;", "", "leap"),
    "one-hand": ("if (!vr_board->both || least < VR_BOARD_OPEN)", "if (least < VR_BOARD_OPEN)", "opened"),
    "at-any-opening": ("vr_board->both = FALSE;\n\t\t}\n\t\treturn FALSE;", "}\n\t\treturn FALSE;", "opened"),
    "wreck": ("return vehicle && !TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ? vehicle : NULL;", "return vehicle;",
              "ends"),
    "upside-down": ("up.k < VR_BOARD_OVER)\n\t\tvr_board_let_go(\"it turned over\", FALSE);\n\telse if (jump", "up.k < -9.0f)\n\t\tvr_board_let_go(\"it turned over\", FALSE);\n\telse if (jump", "ends"),
    "checkpoint": ("if (time < vr_board->time)", "if (0)", "ends"),
    "eyes-from-the-ride": ("\t\tif (cinematic_in_progress())\n\t\t{\n\t\t\tvr_board->seen = FALSE;", "\t\tif (0)\n\t\t{\n\t\t\tvr_board->seen = FALSE;", "ends"),
    "checkpoint-unheard": ("\t\tvr_board_forget();\n\t\tvr_board->leaves = FALSE;\n\t\tvr_board->seen = FALSE;", "\t\tvr_board->leaves = FALSE;", "ends"),
    "film": ("player_input_enabled() && !cinematic_in_progress()", "player_input_enabled()", "ends"),
    "run-over": ("\tvr_board_part(0, vr_board->unit_index, vr_board->vehicle_index);\n", "", "apart"),
    "pilot-run-over": ("\tvr_board_part(1, driver_index, vr_board->vehicle_index);\n", "", "apart"),
    "in-the-air": ("(!TEST_FLAG(((struct biped_datum const *)biped)->biped.flags, _biped_airborne_bit) &&", "(1 &&", "apart"),
    "stops-dead": ("vr_board->leaves_at = vr_board->carried;", "vr_board->leaves_at = *global_zero_vector3d;", "apart"),
    "forgotten-in-a-film": ("hands->unit_index != NONE && vr_board->unit_index != hands->unit_index",
                            "vr_board->unit_index != hands->unit_index", "ends"),
    "thrown-who-left": ("if (vr_board->struck)\n\t\t\tvr_board_off", "if (1)\n\t\t\tvr_board_off", "leaves"),
    "stuck-to-it": ('\tif (vr_board->driver_index == NONE && !vr_board_sits())\n\t\tvr_board_let_go("no seat to take", FALSE);',
                    "\tif (vr_board->driver_index == NONE)\n\t\tvr_board_sits();", "leaves"),
    "through-walls": ("++ride->swept >= VR_BOARD_SWEPT_TICKS", "0", "swept"),
    "jumps": ("if (vr_board->glide > 0.0f)\n", "if (0)\n", "view"),
    "whirls": ("PIN(vr_board->owed, -VR_BOARD_VIEW_TURN * seconds, VR_BOARD_VIEW_TURN * seconds)", "vr_board->owed", "view"),
    "stiff": ("eyes->z += vr_board->give;", "", "view"),
    "wild": ("PIN(turn, -VR_BOARD_TURN, VR_BOARD_TURN)", "turn", "steers"),
    "crossed": ("ride->side > 0.0f ? foot : 1 - foot", "foot", "legs"),
}


def generated(fault=None):
    riding = read("port/linux/game/vehicle_riding_bipeds.h")
    code = "\n".join((
        enum_with(riding, "_biped_physics_in_airborne_bit"), enum_with(riding, "_biped_physics_out_airborne_bit"),
        structure(riding, "biped_physics"),
        *(re.sub(r'#include "(?!harness)[^"]+"', "", read(path)) for path in (
            "port/linux/game/network_vr_board.h", "port/linux/game/vr_board.h", "port/linux/game/vr_board.c")),
        function(read("port/linux/game/vr_view.c").replace("\r\n", "\n"), "vr_render_can_run")))
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_board_foes", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_board_foes", generated((old, new))), case)
    assert status == CHECK_FAILED, output
