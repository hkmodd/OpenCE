"""The grappling hook whole, in a world of boxes: its rope round corners, what lets it go, falls, and a long play by chance
(port/linux/game/vr_hook.c, port/linux/src/vr_rope_bend.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, mutated, read, run, structure  # noqa: E402

CASES = ["corner", "close", "still", "over", "round", "lets-go", "checkpoint", "seat", "teleported", "item", "reach", "again", "falls", "fuzz"]
CONTROLS = {
    "straight": ("path->count >= VR_ROPE_BENDS ||\n", "1 ||\n", "corner"),
    "stays-bent": ("vr_bend_dot(turn, bend->edge) < 0.0f && ", "0 && ", "corner"),
    "trembles": ("vr_bend_dot(turn, bend->edge) < 0.0f && ", "", "still"),
    "on-the-corner": ("#define VR_ROPE_OFF 0.01f", "#define VR_ROPE_OFF 0.0f", "still"),
    "whole-again": ("line->rope.length + wrapped - line->path.wrapped", "line->rope.length", "corner"),
    "longer": ("line->path.count > bent || !carried ? ", "0 && carried ? ", "close"),
    "held-at-it": ("if (rope->bent)", "if (0)", "round"),
    "no-ledge": ("if (!bend->ledge)", "if (1)", "over"),
    "arm-stuck": ("(line->rope.bent && line->pulled > 0.0f", "(0 && line->pulled > 0.0f", "over"),
    "open-hand": ("if (!input->out)\n\t\t{\n\t\t\tvr_hook_let_go(hand, FALSE);", "if (!input->out)\n\t\t{", "lets-go"),
    "films": ("|| !vr_hook_allowed())\n", "|| 0)\n", "lets-go"),
    "still-soft": ("vr_hook_drop();\n\tvr_hook.flying = FALSE;\n\tvr_hook.soft = 0;", "vr_hook_drop();", "checkpoint"),
    "still-held": ("vr_hook_drop();\n\tvr_hook.flying = FALSE;\n\tvr_hook.soft = 0;",
                   "vr_hook.flying = FALSE;\n\tvr_hook.soft = 0;", "checkpoint"),
    "soft-ride": ("if (!vr_hook_biped())\n\t\t{", "if (0)\n\t\t{", "seat"),
    "hard-film": ("if (!vr_hook_biped())\n\t\t{", "if (1)\n\t\t{", "seat"),
    "yanked": ("distance3d(&chest, &vr_hook.chest) > VR_HOOK_BODY_JUMP", "0", "teleported"),
    "small-world": ("MIN(VR_HOOK_REACH * hands->metre, VR_HOOK_REACH_WORLD)", "VR_HOOK_REACH * hands->metre", "reach"),
    "far-items": ("MIN(VR_HOOK_ITEM_REACH * hands->metre, met + 0.3f)", "MIN(reach, met + 0.3f)", "reach"),
    "endless-item": ("away > vr_hook_longest() / vr_hook.metre || (object", "(object", "item"),
    "shot-lost": ("fires = line->shots != input->shots && line->state == _vr_hook_none;",
                  "fires = line->shots != input->shots && line->state == _vr_hook_none; line->shots = input->shots;", "again"),
    "falls-to-death": ("physics->new_velocity.k = -VR_ROPE_FASTEST;", "", "falls"),
    "too-far": ("#define VR_HOOK_FALL_GROUND 600.0f", "#define VR_HOOK_FALL_GROUND 60.0f", "falls"),
    "hurt": ("physics->landing_velocity = most;", "", "falls"),
    "through": ("!vr_bend_find(straight", "1 || !vr_bend_find(straight", "fuzz"),
    "energy": ("held[axis] *= sqrtf(wanted) / speed;", "held[axis] *= 1.05f * sqrtf(wanted) / speed;", "fuzz"),
}


def generated(fault=None):
    riding = read("port/linux/game/vehicle_riding_bipeds.h")
    code = "\n".join((
        enum_with(riding, "_biped_physics_in_airborne_bit"), enum_with(riding, "_biped_physics_out_airborne_bit"),
        structure(riding, "biped_physics"),
        *(re.sub(r'#include "(?!harness)[^"]+"', "", read(path)) for path in (
            "port/linux/include/vr_rope.h", "port/linux/include/vr_rope_bend.h", "port/linux/include/vr_hook_hand.h",
            "port/linux/game/network_vr_hook.h", "port/linux/game/vr_hook.h", "port/linux/src/vr_rope.c", "port/linux/src/vr_rope_bend.c",
            "port/linux/src/vr_hook_hand.c", "port/linux/game/vr_hook.c"))))
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_hook", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_hook", generated((old, new))), case)
    assert status == CHECK_FAILED, output
