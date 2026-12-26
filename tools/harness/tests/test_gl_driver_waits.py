"""The flare counters and the sun's static map ask a threaded GL driver for nothing once they are made, and give the
same results as when they did: each batch of flares counts from zero, whatever the last one left, and each uniform of
the static map goes to its own location."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, constant, enum_with, function, mutated, read, run, structure  # noqa: E402

CASES = ["flares", "sun"]

# a fault and the case that must catch it
NEGATIVE_CONTROLS = {
    # the clear that waited for the driver's thread
    "cleared-by-the-driver": (("""	glCopyNamedBufferSubData(device.flare_counter_buffer, device.flare_counter_buffer,
		VISIBILITY_TEST_SLOTS * sizeof(GLuint), 0, count * sizeof(GLuint));
""", """	glClearNamedBufferSubData(device.flare_counter_buffer, GL_R32UI, 0, count * sizeof(GLuint),
		GL_RED_INTEGER, GL_UNSIGNED_INT, NULL);
"""), "flares"),
    # no clear at all
    "not-cleared": (("""	glCopyNamedBufferSubData(device.flare_counter_buffer, device.flare_counter_buffer,
		VISIBILITY_TEST_SLOTS * sizeof(GLuint), 0, count * sizeof(GLuint));
""", ""), "flares"),
    # one counter short
    "last-not-cleared": (("0, count * sizeof(GLuint));\n\toffset", "0, (count - 1) * sizeof(GLuint));\n\toffset"),
                         "flares"),
    # the zeros never written
    "zeros-not-made": (("""		glClearNamedBufferSubData(device.flare_counter_buffer, GL_R32UI, 0,
			2 * VISIBILITY_TEST_SLOTS * sizeof(GLuint), GL_RED_INTEGER, GL_UNSIGNED_INT, NULL);
""", ""), "flares"),
    # no room for them
    "no-second-half": (("GL_SHADER_STORAGE_BUFFER, 2 * VISIBILITY_TEST_SLOTS",
                        "GL_SHADER_STORAGE_BUFFER, VISIBILITY_TEST_SLOTS"), "flares"),
    # a location asked for on every draw
    "asked-each-draw": (("eligible=sun.static_uniforms.eligible;", 'eligible=glGetUniformLocation(p,"eligible");'), "sun"),
    # two locations exchanged
    "locations-exchanged": (("uv=sun.static_uniforms.uv; alpha=sun.static_uniforms.alpha;",
                             "uv=sun.static_uniforms.alpha; alpha=sun.static_uniforms.uv;"), "sun"),
    # the ordinary caster's location used in the static map's program
    "other-program": (("frame=sun.static_uniforms.frame; ", ""), "sun"),
}


def block(source, start):
    """The if statement that starts so, with its body."""
    at = source.index(start)
    end = source.index("{", at) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[at:end]


def static_structure(source, name):
    """The definition of a static variable of an unnamed structure."""
    end = re.search(r"^\} " + re.escape(name) + r"\b[^;]*;", source, re.M).end()
    return source[source.rindex("\nstatic struct", 0, end):end]


def generated(fault=None):
    gl = read("port/linux/src/d3d8_gl.c")
    shadows = read("port/linux/src/modern_shadows_gl.c")
    casters = read("port/linux/src/modern_casters_gl.inl")
    sun = read("port/linux/src/modern_environment_gl.inl")
    config = "".join(f"#define {name} {constant(gl, name)}\n" for name in
                     ("VISIBILITY_TEST_SLOTS", "VISIBILITY_BATCH_COUNT"))
    code = "\n".join([
        enum_with(shadows, "SHADOW_MESHES = "),
        enum_with(read("port/linux/include/modern_shadows.h"), "SUN_TILE_NEAR"),
        enum_with(sun, "POSED_WIDE = "),
        structure(sun, "environment_receiver_uniforms"),
        static_structure(shadows, "meshes"), static_structure(shadows, "draws"),
        static_structure(sun, "environment"), static_structure(sun, "sun"),
        function(gl, "visibility_results_initialize"), function(gl, "xgpu_draw_flare_visibility"),
        function(casters, "set_caster_samplers"), function(casters, "bind_cutout"),
        function(sun, "environment_depth_state"),
        "static int sun_static_caster_create(const char *caster_vertex)\n{\n"
        + block(sun, "if (sun.projecting && !sun.static_caster)") + "\nreturn 1;\n}",
        function(sun, "environment_draw_depth"),
    ])
    return (("config.inc", config), ("under_test.inc", mutated(code, *fault) if fault else code))


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("gl_driver_waits", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", NEGATIVE_CONTROLS)
def test_negative_control(control):
    fault, case = NEGATIVE_CONTROLS[control]
    status, output = run(build("gl_driver_waits", generated(fault)), case)
    assert status == CHECK_FAILED, f"a fault ({control}) passed '{case}': {output}"
