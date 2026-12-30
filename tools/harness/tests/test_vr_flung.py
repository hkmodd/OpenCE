"""The bodies that a headset's player's fist sends through the air: whom they bowl over, the wall that stops them, and that
they go on whatever becomes of who sent them (port/linux/game/vr_flung.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["reckons", "flies", "spared", "gone", "reverted", "full", "blade"]
CONTROLS = {
    "a-roll-bowls": ("if (speed < VR_FLUNG_BOWLS)", "if (0)", "reckons"),
    "any-rub-a-wall": ("before - after < VR_FLUNG_CRASH", "before < after", "reckons"),
    "bowls-nobody": ("			vr_flung_runs_into(body, now);", "			;", "flies"),
    "hurts-ever-after": ("		body->velocity = object->object.translational_velocity;\n		if (now", "		if (now", "flies"),
    "friends": ("!game_team_is_enemy(body->team_index, other->object.owner_team_index)", "0", "spared"),
    "players": ("((struct unit_datum *)other)->unit.player_index != NONE ||", "", "spared"),
    "behind": ("if (dot_product3d(&way, &body->velocity) <= 0.0f)", "if (0)", "spared"),
    "in-a-seat": ("object->object.parent_object_index != NONE || ++body->ticks", "++body->ticks", "spared"),
    "of-the-gone": ("unit_try_and_get(body->unit_index) ? body->unit_index : NONE", "body->unit_index", "gone"),
    "of-the-left": ("body->player_index != NONE && player_try_and_get(body->player_index) ?\n		body->player_index : NONE",
                    "body->player_index", "gone"),
    "for-ever": ("++body->ticks > VR_FLUNG_LONGEST", "0", "gone"),
    "in-the-air-too": ("vr_flung_flies(near_indices[index]) ||", "", "gone"),
    "saved-game": ("if (time < vr_flung.time)", "if (0)", "reverted"),
    "watched-blade": ("VR_FLUNG_BLADE * object", "9.0f * VR_FLUNG_BLADE * object", "blade"),
}


def generated(fault=None):
    source = read("port/linux/game/vr_flung.c").replace("\r\n", "\n")
    code = source[source.index("/* ---------- constants */"):]
    if fault:
        code = mutated(code, *fault)
    header = re.sub(r'#include "math/real_math.h"', "", read("port/linux/game/vr_flung.h"))
    fist = read("port/linux/include/vr_fist.h") + "\n" + \
        read("port/linux/src/vr_fist.c").replace("\r\n", "\n").replace('#include "vr_fist.h"', "")
    return (("flung.inc", header + "\n" + fist), ("under_test.inc", code))


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_flung", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_flung", generated((old, new))), case)
    assert status == CHECK_FAILED, output


def test_the_game_asks_for_it():
    """Once a tick in every build; and a checkpoint's clock comes back in the same tick, so it is told."""
    assert "\tvr_flung_tick();" in read("source/game/players.c")
    distributed = read("port/linux/game/network_distributed.c").replace("\r\n", "\n")
    restore = distributed[distributed.index("static void distributed_restore_checkpoint(void)\n{"):]
    assert "vr_flung_reset();" in restore[:restore.index("\n}\n")]
