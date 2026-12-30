"""vr_render_windows (port/linux/game/vr_view.c) clears vr_view.stereo as a frame begins and sets it once the eyes are
placed: what it calls between the two must not read it, or it never does anything (the wind and the felt shield did not)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import read

BEGINS, ENDS = "\tvr_view.stereo = FALSE;\n", "\tvr_view.stereo = TRUE;\n"


def too_early(source):
    """The chains of calls, from the frame's beginning, that reach a read of it."""
    bodies = {match[1]: match[2] for match in
              re.finditer(r"^[a-z_][\w \*]*?\**\b(\w+)\([^;{}]*?\)\n\{\n(.*?)^\}", source, re.M | re.S)}
    body = source[source.index(BEGINS) + len(BEGINS):source.index(ENDS)]
    found = []

    def follow(name, chain):
        if name in chain or name not in bodies:
            return
        if "vr_view.stereo" in bodies[name]:
            found.append(" > ".join(chain + (name,)))
            return
        for called in dict.fromkeys(re.findall(r"\b(\w+)\(", bodies[name])):
            follow(called, chain + (name,))

    for name in dict.fromkeys(re.findall(r"\b(\w+)\(", body)):
        follow(name, ())
    return found


def view():
    return read("port/linux/game/vr_view.c").replace("\r\n", "\n")


def test_nothing_reads_it_too_early():
    assert too_early(view()) == []


@pytest.mark.parametrize("name", ["vr_wind_speed", "vr_feel_shield"])
def test_negative_control(name):
    source = view()
    place = source.index("{\n", source.index(f" {name}(\n")) + 2
    assert any(name in chain for chain in too_early(source[:place] + "\tif (!vr_view.stereo) return;\n" + source[place:]))
