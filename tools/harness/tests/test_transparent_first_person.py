"""A weapon in a player's hand whose shader is drawn before the water (an
energy sword's), in the actual transparent queue: it is drawn last, and gives
its depth range to nothing else."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, mutated, read, run
from harness.render_types import transparent_types

CASES = ["sword", "no-water", "weapon"]
CONTROLS = {
    "as-it-was": ("!TEST_FLAG(group->geometry_flags, _rasterizer_geometry_first_person_bit) &&\n\t\t", ""),
    "sorted-with-the-water": ("if (transparent_geometry_group_before_water(", "if (SORTED_WITH_THE_WATER("),
}


def generated(control=None):
    core = read("source/rasterizer/rasterizer_transparent_geometry.c")
    code = function(read("source/shaders/shaders.c"), "shader_is_water_decal")
    for name in ["rasterizer_sort_internal", "transparent_geometry_group_before_water", "group_sorted_indices_cmpfn",
                 "rasterizer_sort_external", "rasterizer_transparent_geometry_draw"]:
        code += "\n" + function(core, name)
    types = transparent_types() + enum_with(read("source/rasterizer/rasterizer.h"),
                                            "_rasterizer_geometry_weapon_projection_bit")
    if control == "sorted-with-the-water":
        # (qsort may hand the sword as either of the two)
        assert code.count(CONTROLS[control][0]) == 2
        code = code.replace(*CONTROLS[control])
    elif control:
        code = mutated(code, *CONTROLS[control])
    return (("types.inc", types), ("under_test.inc", code))


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("transparent_first_person", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("transparent_first_person", generated(control)), "sword")
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"
