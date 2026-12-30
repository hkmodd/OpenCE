"""The hands' gestures told to a headset's player who has not found them (port/linux/game/vr_hints.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CONTROLS = {
    "at-once": (("hints->waited[hint] >= vr_hint_patience[hint]", "1"), "patience"),
    "breaks-ignored": (("\t\t\thints->waited[hint] = 0.0f;\n", ""), "break"),
    "again": (("\t\t\thints->told |= 1u << hint;\n", ""), "once"),
    "reminded-late": (("	hints->waited[hint] = vr_hint_patience[hint];\n", ""), "remind"),
    "reminded-once": (("	hints->told &= ~(1u << hint);\n", ""), "remind"),
    "together": (("hints->quiet = VR_HINT_QUIET;", "hints->quiet = 0.0f;"), "apart"),
}


def generated(fault=None):
    code = read("port/linux/game/vr_hints.c").replace("\r\n", "\n").replace('#include "vr_hints.h"\n', "")
    return (("vr_hints.h", read("port/linux/game/vr_hints.h").replace("\r\n", "\n")),
            ("under_test.inc", mutated(code, *fault) if fault else code))


@pytest.mark.parametrize("case", ["patience", "break", "once", "apart", "remind"])
def test_case(case):
    status, output = run(build("vr_hints", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    fault, case = CONTROLS[control]
    status, output = run(build("vr_hints", generated(fault)), case)
    assert status == CHECK_FAILED, output


def test_the_messages_fit():
    """The HUD's message holds 63 letters with its end (hud_messaging.c), and there is one for each gesture."""
    view = read("port/linux/game/vr_view.c").replace("\r\n", "\n")
    texts = re.findall(r'L"([^"]*)"', view.split("texts[VR_HINT_COUNT] =", 1)[1].split("};", 1)[0])
    names = re.findall(r"^\tVR_HINT_(?!NONE|COUNT)\w+", read("port/linux/game/vr_hints.h"), re.M)
    assert len(texts) == len(names) == 7
    assert all(0 < len(text) <= 62 for text in texts)


def test_the_hints_are_asked_after_the_facing():
    """The facing says whether a hand aims, which the shoulders' answer needs: asked before it, "take a weapon" was
    never told."""
    view = read("port/linux/game/vr_view.c").replace("\r\n", "\n")
    body = view.split("\nvoid vr_player_control_facing(\n", 1)[1].split("\n}\n", 1)[0]
    assert 0 < body.index("vr_face_player(local_player_index);") < body.index("vr_hints_tell(local_player_index")
    assert view.count("vr_hints_tell(") == 2
