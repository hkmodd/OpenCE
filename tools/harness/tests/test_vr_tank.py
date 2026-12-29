"""A tank's driver in a headset (port/linux/game/vr_tank.c): the eyes high enough to see over the hull, and the gun, not the
game's aim, along the arm; what the driver sees and feels of it, and its reticle on the shell's own ray."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = read("port/linux/game/vr_tank.c").replace("\r\n", "\n")
    header = read("port/linux/game/vr_tank.h").replace("\r\n", "\n")
    shot = function(read("port/linux/game/vr_view.c"), "vr_render_shot_from_gun").replace("\r\n", "\n")
    if fault and fault[0] in shot:
        shot = mutated(shot, *fault)
    elif fault:
        code = mutated(code, *fault)
    return (("under_test.inc", re.sub(r'^#include ".*"$', "", header + "\n" + code, flags=re.M)),
            ("shot_from_gun.inc", shot))


@pytest.mark.parametrize("case", ["raise", "gun", "loads", "marks", "motors", "lands", "rock", "swing", "shot"])
def test_case(case):
    status, output = run(build("vr_tank", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("fault,case", [
    (("#define VR_TANK_UNDER (7.0f", "#define VR_TANK_UNDER (1.0f"), "raise"),
    (("#define VR_TANK_MOST 0.50f", "#define VR_TANK_MOST 0.30f"), "raise"),
    (("\t\tif (!shut)\n\t\t\treturn raise;\n\t}\n\treturn 0.0f;", "\t\tif (!shut)\n\t\t\treturn raise;\n\t}\n\treturn VR_TANK_MOST;"), "raise"),
    (("eye[2] = raise;", "eye[2] = 0.0f;"), "raise"),
    (("#define VR_TANK_LOOKS 12", "#define VR_TANK_LOOKS 1"), "gun"),
    (("#define VR_TANK_GAIN 0.7f", "#define VR_TANK_GAIN 1.4f"), "gun"),
    (("vr_tank_wrap(wanted[0] - points[0])", "(points[0] - wanted[0])"), "gun"),
    (("cannon->loaded < 1.0f && now->loaded >= 1.0f", "now->loaded >= 1.0f"), "loads"),
    (("now->loaded < cannon->loaded - 0.02f", "now->loaded < cannon->loaded - 2.0f"), "loads"),
    (("now->loading >= VR_TANK_LOADER", "now->loading >= 0.0f"), "loads"),
    (("#define VR_TANK_BREECH 0.63f", "#define VR_TANK_BREECH 0.9f"), "loads"),
    (("#define VR_TANK_CASE 1.1f", "#define VR_TANK_CASE 0.5f"), "loads"),
    (("was > VR_TANK_TICK && cannon->ready <= VR_TANK_TICK", "cannon->ready <= VR_TANK_TICK"), "loads"),
    (("float across = vr_tank_wrap(a[0] - b[0])", "float across = (a[0] - b[0])"), "marks"),
    (("cannon->parted && cannon->widest > VR_TANK_FAR", "cannon->widest >= 0.0f"), "marks"),
    (("away = vr_tank_apart(now->going, now->points)", "away = vr_tank_apart(now->wanted, now->points)"), "marks"),
    (("cannon->teeth = fmodf(cannon->teeth, VR_TANK_TOOTH)", "cannon->teeth = VR_TANK_TOOTH"), "marks"),
    (("now->rolls > VR_TANK_ROLLS ?", "now->rolls >= 0.0f ?"), "marks"),
    (("gun[motor] * VR_TANK_OTHER", "0.0f"), "motors"),
    (("if (coaxial && !shot)", "if (0)"), "motors"),
    (("loaded * loading < VR_TANK_SHOT", "loaded < 1.0f"), "motors"),
    (("speed[2] -= straight ? 0.0f : shell->fall;", ""), "lands"),
    (("(shell->range - gone) / length", "1.0f"), "lands"),
    (("* (1.0f - at) * (1.0f - at)", ""), "rock"),
    (("return VR_TANK_ROCK * 1.5f", "return -VR_TANK_ROCK * 1.5f"), "rock"),
    (("above = place[2] * cosf(from[1]) - ahead", "above = place[2] * cosf(from[1]) + ahead"), "swing"),
    (("vr_view.tank_shoots && ", "vr_view.stereo && "), "shot"),
])
def test_negative_control(fault, case):
    status, output = run(build("vr_tank", generated(fault)), case)
    assert status == CHECK_FAILED, output
