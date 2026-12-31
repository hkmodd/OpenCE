"""The headset's poses and fields of view in the game's terms (port/linux/game/vr_math.c): an eye's field through the
game's own render_camera_build_frustum, and OpenXR's LOCAL poses in the world's axes."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, mutated, read, run, structure

CASES = ["bounds", "pose", "scale", "helpers", "between", "axes", "steer", "heading", "throw", "elbow", "twist", "steady", "scope", "upright"]
CONTROLS = {
    "bottom-is-top": (("bounds[2] = (float)tan(fov->down);", "bounds[2] = (float)tan(fov->up);"), "bounds"),
    "no-aspect": (("bounds[0] = (float)tan(fov->left) / aspect;", "bounds[0] = (float)tan(fov->left);"), "bounds"),
    "left-is-right": (("left = -local[0]", "left = local[0]"), "pose"),
    "heading-turned-back": (("out[1] = forward * sine + left * cosine;", "out[1] = -forward * sine + left * cosine;"),
                            "pose"),
    "metres-as-units": (("turned[axis] * vr_player_metre;", "turned[axis];"), "pose"),
    "scale-not-the-view's": (("turned[axis] * vr_player_metre;", "turned[axis] * VR_UNITS_PER_METRE;"), "scale"),
    "scale-turned-over": (("VR_UNITS_PER_METRE / scale;", "VR_UNITS_PER_METRE * scale;"), "scale"),
    "scale-unlimited": (("if (scale > VR_WORLD_SCALE_MOST)", "if (0)"), "scale"),
    "scale-no-number": (("if (!(scale == scale))", "if (0)"), "scale"),
    "multiply-swapped": (("float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];",
                          "float x = a[3] * b[0] + a[0] * b[3] - a[1] * b[2] + a[2] * b[1];"), "helpers"),
    "world-to-local-unturned": (("float forward = world[0] * cosine + world[1] * sine,",
                                 "float forward = world[0] * cosine - world[1] * sine,"), "helpers"),
    "between-backwards": (("out[0] = from[1] * to[2] - from[2] * to[1];\n\t\tout[1] = from[2] * to[0] - from[0] * to[2];\n"
                           "\t\tout[2] = from[0] * to[1] - from[1] * to[0];",
                           "out[0] = to[1] * from[2] - to[2] * from[1];\n\t\tout[1] = to[2] * from[0] - to[0] * from[2];\n"
                           "\t\tout[2] = to[0] * from[1] - to[1] * from[0];"), "between"),
    "between-opposite-not-across": (("out[1] = -from[2];\n\t\t\tout[2] = from[1];", "out[1] = from[1];\n\t\t\tout[2] = from[2];"),
                                    "between"),
    "infinity-finite": (("values[index] - values[index] != 0.0f", "values[index] != values[index]"), "helpers"),
    "axes-transposed": (("orientation[0] = (y[2] - z[1]) / scale;", "orientation[0] = (z[1] - y[2]) / scale;"), "axes"),
    "axes-y-branch-swapped": (("orientation[3] = (z[0] - x[2]) / scale;\n\t\torientation[0] = (y[0] + x[1]) / scale;",
                               "orientation[3] = (x[2] - z[0]) / scale;\n\t\torientation[0] = (y[0] + x[1]) / scale;"),
                              "axes"),
    "steer-wrong-way": (("angle = (float)(-x * limit * VR_PI / 180.0);", "angle = (float)(x * limit * VR_PI / 180.0);"),
                        "steer"),
    "steer-one-limit": (("limit = (float)fabs(x > 0.0f ? right_limit : left_limit);", "limit = (float)fabs(left_limit);"),
                        "steer"),
    "heading-on-the-level": (("+ (float)asin(lean / level) -", "-"), "heading"),
    "heading-leans-out": (("lean = -side[2]", "lean = side[2]"), "heading"),
    "steer-backing-unmirrored": (("return backing ? -angle : angle;", "return angle;"), "steer"),
    "elbow-cosine-rule-swapped": (("out = (upper * upper + reach * reach - lower * lower) / (2.0f * reach);",
                                   "out = (lower * lower + reach * reach - upper * upper) / (2.0f * reach);"), "elbow"),
    "throw-unraised": (("raised = velocity[1] + VR_THROW_LIFT * (float)sqrt(level);", "raised = velocity[1];"), "throw"),
    "throw-raised-faster": (("scale = (float)sqrt(speed / scale);", "scale = 1.0f;"), "throw"),
    "facing-unlimited": (("else if (facing[2] < -steepest)", "else if (0)"), "throw"),
    "elbow-away-from-bend": (("elbow[axis] = shoulder[axis] + along[axis] * out + across[axis] / length * off;",
                              "elbow[axis] = shoulder[axis] + along[axis] * out - across[axis] / length * off;"), "elbow"),
    "elbow-shoulder-stays": (("\t\tmoved = 1;\n\t}\n\t/* the elbow's", "\t\tmoved = 0;\n\t}\n\t/* the elbow's"),
                             "elbow"),
    "twist-halved": (("return vr_wrap_angle(2.0f * (float)atan2(along, q[3]));",
                      "return vr_wrap_angle((float)atan2(along, q[3]));"), "twist"),
    "twist-unwrapped": (("return vr_wrap_angle(2.0f * (float)atan2(along, q[3]));",
                         "return 2.0f * (float)atan2(along, q[3]);"), "twist"),
    "steady-unfiltered": (("vr_quaternion_toward(state->steady, raw,\n\t\tvr_steady_share(VR_STEADY_CUTOFF + VR_STEADY_SPEED_CUTOFF * state->speed, seconds), state->steady);",
                           "vr_quaternion_toward(state->steady, raw, 1.0f, state->steady);"), "steady"),
    "steady-no-speed": (("VR_STEADY_CUTOFF + VR_STEADY_SPEED_CUTOFF * state->speed", "VR_STEADY_CUTOFF"), "steady"),
    "scope-squeezed-across": (("aspect = (float)window[0] / (float)window[1];", "aspect = 1.0f;"), "scope"),
    "scope-unmagnified": (("size[1] * 0.5f / VR_SCOPE_EYE / magnification;", "size[1] * 0.5f / VR_SCOPE_EYE;"), "scope"),
    "scope-not-the-picture's": (("bounds[1] = size[0] * 0.5f", "bounds[1] = size[1]"), "scope"),
    "upright-as-the-head": (("stand[axis] = world_up[axis] * (1.0f - share) + up[axis] * share;", "stand[axis] = up[axis];"),
                            "upright"),
    "upright-overhead-lost": (("share = share < 0.0f ? 0.0f", "share = share < 2.0f ? 0.0f"), "upright"),
    "toward-long-way": (("float sign = dot < 0.0f ? -1.0f : 1.0f;", "float sign = 1.0f;"), "steady"),
}


def generated(control=None):
    cameras = read("source/render/render_cameras.h")
    code = enum_with(read("source/render/render_cameras.c"), "_render_frustum_plane_left")
    code += "\n" + enum_with(read("source/render/render_cameras.c"), "_render_camera_warning_left_bottom_left")
    code += "\n" + structure(cameras, "render_camera") + "\n" + structure(cameras, "render_frustum")
    code += "\n" + function(read("source/render/render_cameras.c"), "render_camera_build_frustum")
    code += "\n" + read("port/linux/include/vr_math.h")
    code += "\n" + read("port/linux/game/vr_math.c").replace('#include "vr_math.h"', "")
    for name in ("vr_sight.h", "vr_scope.h", "vr_sight.c", "vr_scope.c"):
        code += "\n" + read(f"port/linux/game/{name}")
    for name in ("vr_sight.h", "vr_scope.h", "vr_math.h"):
        code = code.replace(f'#include "{name}"', "")
    if control:
        code = mutated(code, *CONTROLS[control][0])
    return (("under_test.inc", code),)


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("vr_math", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", CONTROLS)
def test_negative_control(control):
    status, output = run(build("vr_math", generated(control)), CONTROLS[control][1])
    assert status == CHECK_FAILED, f"{control} escaped its check: {output}"
