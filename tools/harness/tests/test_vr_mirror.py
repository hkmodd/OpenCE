"""The weapon in the headset's left hand stays in it as an animation moves both (port/linux/game/vr_view.c)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, function, mutated, read, run  # noqa: E402


def generated(fault=None):
    arms = read("port/linux/game/vr_arms.c").replace("\r\n", "\n")
    view = read("port/linux/game/vr_view.c").replace("\r\n", "\n")
    code = "\n".join(
        [function(arms, name) for name in ("vr_arms_dot", "vr_arms_vector_out", "vr_arms_attach", "vr_arms_detach")] +
        [function(view, name) for name in ("vr_matrix_mirror", "vr_arms_mirror")])
    return (("under_test.inc", mutated(code, *fault) if fault else code),)


def test_mirror():
    status, output = run(build("vr_mirror", generated()), "all")
    assert status == 0, output


@pytest.mark.parametrize("fault", [
    ("vr_arms_attach(&mirrored, &local, matrix);", "vr_arms_attach(&from_camera, &rest->nodes[index], matrix);"),
    ("vr_matrix_mirror(matrix, &middle, &normal);\n\t\t\tvr_arms_detach", "vr_arms_detach"),
    ("rest->weapon_index != weapon_index ||", ""),
    ("if (first_person_weapon_idle(weapon))", "if (1)"),
    ("along = 2.0f * dot_product3d(axes[axis], normal);", "along = 0.0f;"),
])
def test_negative_control(fault):
    status, output = run(build("vr_mirror", generated(fault)), "all")
    assert status == CHECK_FAILED, output
