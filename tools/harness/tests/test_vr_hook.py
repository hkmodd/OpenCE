"""The grappling hook whole, in a world of boxes: its rope round corners, what lets it go, falls, and a long play by chance
(port/linux/game/vr_hook.c, port/linux/src/vr_rope_bend.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, mutated, read, run, structure  # noqa: E402

CASES = ["corner", "close", "trunk", "boulder", "things", "still", "over", "arm-kept", "steer", "steer-in", "round", "lets-go", "checkpoint", "seat", "teleported", "item", "weights", "reach", "again", "falls",
         "sling", "slide", "hop", "leap", "chain", "stops", "own", "fuzz"]
CONTROLS = {
    "straight": ("corner == VR_ROPE_CORNERS || path->count >= VR_ROPE_BENDS)", "1)", "corner"),
    "stays-bent": ("vr_bend_dot(turn, bend->edge) < 0.0f && ", "0 && ", "corner"),
    "by-the-trunk": ("#define VR_ROPE_STEPS 8", "#define VR_ROPE_STEPS 1", "trunk"),
    "in-the-leaves": ("if (!vr_hook_parts(collision.material_type))", "if (1)", "trunk"),
    "five-bends": ("#define VR_ROPE_BENDS 20", "#define VR_ROPE_BENDS 5", "trunk"),
    "seen-one-way": ("\t\tif (vr_bend_clear(ray, pivot, body))\n\t\t{", "\t\tstruct vr_rope_met met;\n\n\t\tif (!ray(pivot, body, &met))\n\t\t{", "boulder"),
    "by-its-edge": ("\t\tin = other;\n\t\ttwo = 0;", "\t\treturn 0;", "boulder"),
    "left-behind": ("\t\tif (bend->rides)\n\t\t{\n\t\t\twas = ", "\t\tif (0)\n\t\t{\n\t\t\twas = ", "things"),
    "dragged-off": (" &&\n\t\t\tmagnitude3d(&velocity) < fastest", "", "things"),
    "on-the-door": ("device_get(object_index)->device.position_velocity == 0.0f", "TRUE", "things"),
    "rolled-through": ("if (!vr_bend_came(pivot, body, ray, &bend))", "if (1)", "things"),
    "its-own-hull": ("line->bite.object_index != object_index) &&", "1) &&", "things"),
    "trembles": ("vr_bend_dot(turn, bend->edge) < 0.0f && ", "", "still"),
    "on-the-corner": ("#define VR_ROPE_OFF 0.01f", "#define VR_ROPE_OFF 0.0f", "still"),
    "whole-again": ("line->rope.length + wrapped - line->path.wrapped", "line->rope.length", "corner"),
    "longer": ("line->path.count > bent || !carried ? ", "0 && carried ? ", "close"),
    "held-at-it": ("if (rope->bent)", "if (0)", "round"),
    "no-ledge": ("if (!bend->ledge)", "if (1)", "over"),
    "arm-leaps": ("if (!hands->hand[hand].valid || hands->hand[hand].kept)", "if (!hands->hand[hand].valid)", "arm-kept"),
    "arm-stuck": ("(line->rope.bent && line->pulled > 0.0f", "(0 && line->pulled > 0.0f", "over"),
    "open-hand": ("if (!input->out)\n\t\t{\n\t\t\tvr_hook_let_go(hand, FALSE);", "if (!input->out)\n\t\t{", "lets-go"),
    "films": ("|| !vr_hook_allowed())\n", "|| 0)\n", "lets-go"),
    "still-soft": ("vr_hook_drop();\n\tvr_hook.flying = FALSE;\n\tvr_hook.soft = 0;", "vr_hook_drop();", "checkpoint"),
    "still-held": ("vr_hook_drop();\n\tvr_hook.flying = FALSE;\n\tvr_hook.soft = 0;",
                   "vr_hook.flying = FALSE;\n\tvr_hook.soft = 0;", "checkpoint"),
    "soft-ride": ("if (!vr_hook_biped())\n\t\t{", "if (0)\n\t\t{", "seat"),
    "hard-film": ("if (!vr_hook_biped())\n\t\t{", "if (1)\n\t\t{", "seat"),
    "yanked": ("distance3d(&chest, &vr_hook.chest) > VR_HOOK_BODY_JUMP", "0", "teleported"),
    "every-jump": ("vr_hook.wished <= 0 || !vr_hook.flying || vr_hook.vault > 0 || !biped)",
                   "vr_hook.wished <= 0 || vr_hook.vault > 0 || !biped)", "own"),
    "small-world": ("MIN(VR_HOOK_REACH * hands->metre, VR_HOOK_REACH_WORLD)", "VR_HOOK_REACH * hands->metre", "reach"),
    "far-items": ("MIN(VR_HOOK_ITEM_REACH * hands->metre, met + 0.3f)", "MIN(reach, met + 0.3f)", "reach"),
    "endless-item": ("away > vr_hook_longest() / vr_hook.metre || (object", "(object", "item"),
    "shot-lost": ("fires = line->shots != input->shots && line->state == _vr_hook_none;",
                  "fires = line->shots != input->shots && line->state == _vr_hook_none; line->shots = input->shots;", "again"),
    "falls-to-death": ("physics->new_velocity.k = -VR_ROPE_FASTEST;", "", "falls"),
    "too-far": ("#define VR_HOOK_FALL_GROUND 600.0f", "#define VR_HOOK_FALL_GROUND 60.0f", "falls"),
    "hurt": ("physics->landing_velocity = most;", "", "falls"),
    "through": ("!vr_bend_find(straight", "1 || !vr_bend_find(straight", "fuzz"),
    "planted": ("*sling = begun;", "", "sling"),
    "braked": ("if (line->sling.on)\n\t\t{\n\t\t\tvr_hook_slung", "if (0)\n\t\t{\n\t\t\tvr_hook_slung", "sling"),
    "along-the-floor": ("way[2] += VR_SLING_RISE;", "", "sling"),
    "under-the-claw": ("sling->normal[axis] * (VR_SLING_CLEAR - over)", "sling->normal[axis] * -over", "sling"),
    "never-lets-go": ("vr_sling_passed(&line->sling, chest.n)", "0", "sling"),
    "stuck-feet": ("physics->acceleration_maximum = vr_sling_grip(vr_hook.ground, physics->acceleration_maximum);", ";", "slide"),
    "ice": ("(most - VR_SLING_GLIDE) * part", "0 * part", "slide"),
    "no-brake": ("wished[0] * physics->velocity.i + wished[1] * physics->velocity.j >= 0.0f", "1", "slide"),
    "press-lost": ("#define VR_HOOK_WISH_TICKS 9", "#define VR_HOOK_WISH_TICKS 1", "hop"),
    "slow-legs": ("biped->biped.jump_recovery_timer = MAX(biped->biped.jump_recovery_timer, VR_HOOK_JUMP_RECOVERY);", "",
                  "hop"),
    "leaps-late": ("#define VR_HOOK_LEAP_TICKS 14", "#define VR_HOOK_LEAP_TICKS 40", "leap"),
    "goes-to-the-light": ("if (line->comes >= 1.0f)\n\t\t{\n\t\t\tvr_hook_foe", "if (0)\n\t\t{\n\t\t\tvr_hook_foe", "weights"),
    "client-moves-it": ("if (game_connection() == _game_connection_network_client)\n\t\tthere", "if (0)\n\t\tthere", "weights"),
    "waits-for-ever": ("line->stuck > VR_HOOK_FOE_STUCK ||", "", "weights"),
    "held-on": ("if (vr_hook.line[hand].bite.kind != _vr_hook_item)\n\t\t\tvr_hook_let_go(hand, TRUE);",
                "if (0)\n\t\t\tvr_hook_let_go(hand, TRUE);", "leap"),
    "rope-lost": ("#define VR_HOOK_DRAWN 13.0f", "#define VR_HOOK_DRAWN 0.0f", "leap"),
    "at-the-wall": ("physics->position.z - physics->width < vr_hook.ledge.z", "0", "leap"),
    "no-faster": ("#define VR_HOOK_FASTER 4.0f", "#define VR_HOOK_FASTER 0.0f", "chain"),
    "for-ever": ("#define VR_HOOK_HOP_KEEPS 0.9f", "#define VR_HOOK_HOP_KEEPS 1.0f", "chain"),
    "always-slung": ("pushed < VR_HOOK_PUSHED * VR_ROPE_SPEED", "pushed < -1.0f", "stops"),
    "stick-back": ("< -VR_HOOK_PUSHED * VR_ROPE_SPEED", "< -1.0f", "stops"),
    "dives": ("#define VR_SLING_STEEP 0.545f", "#define VR_SLING_STEEP 0.99f", "stops"),
    "into-the-wall": ("&over, &ray, physics->biped_index, &collision))\n\t{\n\t\tline->unslung = TRUE;",
                      "&over, &ray, physics->biped_index, &collision) && 0)\n\t{\n\t\tline->unslung = TRUE;", "stops"),
    "off-the-roof": ("magnitude3d((real_vector3d const *)line->rope.moved) > VR_HOOK_CARRIED ||", "", "stops"),
    "steers-at-rest": ("#define VR_HOOK_ASIDE 0.35f", "#define VR_HOOK_ASIDE 0.0f", "steer"),
    "steers-faster": ("\tif (rope->steered)\n", "\tif (0)\n", "steer"),
    "goes-round": ("\tif (limit < most)\n\t\tlimit = most;", "\tlimit += VR_ROPE_DRAW;\n\tif (limit < most)\n\t\tlimit = most;", "steer-in"),
    "draws-no-more": ("left_over = vr_sling_speed(sqrtf(all), rope->most);", "left_over = vr_sling_speed(along, rope->most);", "steer-in"),
    "turned-by-the-stick": ("sine = (real)sin(hands->heading - line->heading);", "sine = 0;", "steer-in"),
    "hidden-by-another": ("if (ignored == vr_hook.unit_index)", "if (0)", "things"),
    "carried-off": ("object_get_velocities(object_index, &velocity, NULL);", "velocity = object->object.translational_velocity;", "things"),
    "again-and-again": ("line->moved = bend->thing;", "line->moved = NONE;", "things"),
    "lost-in-the-leaves": ("if (leaf == VR_HOOK_LEAVES - 1)", "if (0)", "things"),
    "put-elsewhere": ("if (distance3d(&was, (real_point3d const *)bend->place) > VR_HOOK_SLIPS)", "if (was.x > 1e9f)", "things"),
    "steers-off": ("if (!hands->steers || !line->rope.reel", "if (!line->rope.reel", "steer"),
    "steers-past": ("#define VR_ROPE_ASIDE 0.7f", "#define VR_ROPE_ASIDE 50.0f", "steer"),
    "steers-by-a-leap": ("if (line->from_head_valid && magnitude3d(&step) < VR_HOOK_JUMP * hands->metre)", "if (line->from_head_valid)", "steer"),
    "energy": ("held[axis] *= sqrtf(wanted) / speed;", "held[axis] *= 1.05f * sqrtf(wanted) / speed;", "fuzz"),
}


def cut(text, first, last):
    """without what goes from `first` up to `last`: the code of things that this world has none of"""
    assert text.count(first) == 1, first
    start = text.index(first)
    return text[:start] + text[text.index(last, start):]


def bipeds():
    """the engine's own movement of a biped, and its jump"""
    source = read("source/units/bipeds.c")
    physics = function(source, "biped_update_physics")
    # (a floor that is climbed about its edges; lifts; one who crouches under a ceiling)
    physics = cut(physics, "\tif (!collision_count && physics->existing_support_surface_index != NONE)\n",
                  "\t{\n\t\treal magnitude_squared = facing.j")
    physics = cut(physics, "\tphysics->elevator_object_index = NONE;\n", "\tphysics->new_position = clipped_position;")
    physics = cut(physics, "\tif (TEST_FLAG(physics->in_flags, _biped_physics_in_crouched_bit) &&\n",
                  '\tmatch_assert_valid_real_point3d("c:\\\\halo\\\\SOURCE\\\\units\\\\bipeds.c", 0xF10')
    # (and the jet pack)
    jumping = cut(function(source, "biped_update_jumping"), "\t/* port: MCC clients use", "\treturn;")
    return (function(read("port/linux/game/vehicle_riding.c"), "vehicle_riding_landing_velocity"), physics,
            function(source, "biped_jump"), jumping)


def generated(fault=None):
    riding = read("port/linux/game/vehicle_riding_bipeds.h")
    code = "\n".join((
        enum_with(riding, "_biped_physics_in_airborne_bit"), enum_with(riding, "_biped_physics_out_airborne_bit"),
        structure(riding, "biped_physics"),
        *(re.sub(r'#include "(?!harness)[^"]+"', "", read(path)) for path in (
            "port/linux/include/vr_rope.h", "port/linux/include/vr_rope_bend.h", "port/linux/include/vr_sling.h",
            "port/linux/include/vr_hook_hand.h", "port/linux/game/network_vr_hook.h", "port/linux/game/vr_hook.h",
            "port/linux/src/vr_rope.c", "port/linux/src/vr_rope_bend.c", "port/linux/src/vr_sling.c",
            "port/linux/src/vr_hook_hand.c", "port/linux/game/vr_hook.c")), *bipeds()))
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
