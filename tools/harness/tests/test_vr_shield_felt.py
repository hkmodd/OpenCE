"""The shield felt in the hands (port/linux/src/vr_shield_felt.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, mutated, read, run  # noqa: E402

CASES = ["breaks", "returns", "stops", "over", "another"]
CONTROLS = {
    "beats-forever": ("		felt->broken = 0;\n		if (felt->next", "		if (felt->next", "stops"),
    "no-tick": ("shield >= 1.0f && felt->less", "0", "returns"),
    "flat": ("(VR_SHIELD_SHIVER_WHOLE - VR_SHIELD_SHIVER_LEAST) * shield", "0", "returns"),
    "every-frame": ("		if (felt->next > 0.0f)\n			return 0;\n", "", "returns"),
    "another-breaks": ("	if (unit_index != felt->unit_index)", "	if (0)", "another"),
    "gaps-between-ticks": ("#define VR_SHIELD_STILL 0.12f", "#define VR_SHIELD_STILL 0.005f", "returns"),
}


def generated(fault=None):
    code = read("port/linux/src/vr_shield_felt.c").replace("\r\n", "\n")
    for name in ("vr_shield_felt.h",):
        code = code.replace(f'#include "{name}"', read(f"port/linux/include/{name}"))
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_shield_felt", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    old, new, case = CONTROLS[control]
    status, output = run(build("vr_shield_felt", generated((old, new))), case)
    assert status == CHECK_FAILED, output
