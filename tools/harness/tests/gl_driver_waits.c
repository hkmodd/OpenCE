/*
GL_DRIVER_WAITS.C (test)

The real flare counters (visibility_results_initialize and
xgpu_draw_flare_visibility, d3d8_gl.c) and the sun's static map
(environment_draw_depth, modern_environment_gl.inl) over a fake GL that counts
the calls a threaded driver answers only once all queued ahead of them is
done. Once everything is made, a frame makes none of them, and each batch of
flares still starts from zero, and each uniform of the static map still goes
to its own location of the program bound. test_gl_driver_waits.py takes the
code from the sources (config.inc, under_test.inc).
*/

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include "harness.h"

typedef unsigned int GLuint, GLenum, GLbitfield;
typedef int GLint, GLsizei, BOOL;
typedef unsigned char GLboolean;
typedef float GLfloat;
typedef intptr_t GLintptr, GLsizeiptr;

enum
{
	GL_FALSE, GL_TRUE, GL_NO_ERROR = 0,
	GL_VENDOR, GL_FLOAT, GL_QUERY_BUFFER, GL_SHADER_STORAGE_BUFFER, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT,
	GL_BUFFER_UPDATE_BARRIER_BIT, GL_MAP_READ_BIT = 1, GL_MAP_WRITE_BIT, GL_MAP_PERSISTENT_BIT = 4,
	GL_MAP_COHERENT_BIT = 8, GL_FRAMEBUFFER = 20, GL_LOWER_LEFT, GL_ZERO_TO_ONE, GL_SCISSOR_TEST, GL_STENCIL_TEST,
	GL_BLEND, GL_CULL_FACE, GL_POLYGON_OFFSET_FILL, GL_FRONT_AND_BACK, GL_FILL, GL_DEPTH_TEST, GL_GREATER,
	GL_DEPTH_BUFFER_BIT, GL_COLOR_BUFFER_BIT, GL_TEXTURE9, GL_TEXTURE_2D, GL_TRIANGLES, GL_UNSIGNED_SHORT
};

/* the calls that wait for the driver's thread */
static unsigned long waits;

/* the buffers, whose commands are carried out as they come */
enum { VISIBILITY_BUFFER = 1, COUNTER_BUFFER, BUFFERS, BUFFER_BYTES = 4 * 4096 * 16 };
static unsigned char buffers[BUFFERS][BUFFER_BYTES];
static GLsizeiptr buffer_sizes[BUFFERS];
static GLuint bound_buffer, buffer_count;

static const char *glGetString(GLenum name) { return "NVIDIA Corporation"; }
static void glGenBuffers(GLsizei count, GLuint *names) { *names = ++buffer_count; }
static void glDeleteBuffers(GLsizei count, const GLuint *names) { CHECK(FALSE, "buffer %u deleted", *names); }
static void glBindBuffer(GLenum target, GLuint name) { bound_buffer = name; }

static void glBufferStorage(GLenum target, GLsizeiptr size, const void *data, GLbitfield flags)
{
	CHECK(bound_buffer && bound_buffer < BUFFERS && size <= BUFFER_BYTES, "a buffer of %ld bytes", (long)size);
	/* storage made without data holds anything */
	memset(buffers[bound_buffer], 0xA5, BUFFER_BYTES);
	buffer_sizes[bound_buffer] = size;
}

static void *glMapBufferRange(GLenum target, GLintptr offset, GLsizeiptr size, GLbitfield flags)
{
	return buffers[bound_buffer] + offset;
}

static void glClearNamedBufferSubData(GLuint buffer, GLenum internal, GLintptr offset, GLsizeiptr size, GLenum format,
	GLenum type, const void *data)
{
	waits++;
	CHECK(offset + size <= buffer_sizes[buffer], "a clear past the buffer's end");
	CHECK(!data || !*(const GLuint *)data, "cleared to another value");
	memset(buffers[buffer] + offset, 0, (size_t)size);
}

static void glCopyNamedBufferSubData(GLuint from, GLuint to, GLintptr read, GLintptr write, GLsizeiptr size)
{
	CHECK(read + size <= buffer_sizes[from] && write + size <= buffer_sizes[to], "a copy past a buffer's end");
	/* (an error in GL) */
	CHECK(from != to || read + size <= write || write + size <= read, "a copy over itself");
	memcpy(buffers[to] + write, buffers[from] + read, (size_t)size);
}

static void glMemoryBarrier(GLbitfield bits) { }

/* the programs: a uniform's location is its program's own */
enum { LOCATIONS = 16 };
static const char *const uniform_names[] =
	{ "frame", "radius", "uv_transform", "coverage", "eligible", "alpha_map", "bones" };
/* those of every map drawn, then those set once in a program */
enum { FRAME, RADIUS, UV_TRANSFORM, COVERAGE, ELIGIBLE, DRAWN_UNIFORMS, ALPHA_MAP = DRAWN_UNIFORMS, BONES, UNIFORM_NAMES };
enum { CASTER_POSE_UNIT = 16 };
static GLuint current_program, programs_made;
static unsigned long sets[UNIFORM_NAMES];

static GLuint environment_program(const char *vertex, const char *fragment) { return ++programs_made; }

static GLint glGetUniformLocation(GLuint program, const char *name)
{
	int index;

	waits++;
	for (index = 0; index < UNIFORM_NAMES; index++)
		if (!strcmp(name, uniform_names[index]))
			return (GLint)(program * LOCATIONS + index);
	return -1;
}

static void uniform_set(GLint location, int expected)
{
	CHECK(location == (GLint)(current_program * LOCATIONS + expected), "%s set at %d in program %u",
		uniform_names[expected], location, current_program);
	sets[expected]++;
}

static void glUseProgram(GLuint program) { current_program = program; }
static void glUniform1f(GLint location, GLfloat value) { uniform_set(location, RADIUS); }
static void glUniform4fv(GLint location, GLsizei count, const GLfloat *values) { uniform_set(location, UV_TRANSFORM); }
static void glUniform2f(GLint location, GLfloat x, GLfloat y) { uniform_set(location, COVERAGE); }
static void glUniform1i(GLint location, GLint value)
{
	uniform_set(location, value == 9 ? ALPHA_MAP : value == CASTER_POSE_UNIT ? BONES : ELIGIBLE);
}
static void glUniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat *values)
{
	uniform_set(location, FRAME);
}
static void ignored(int first, ...) { }

#define glBindFramebuffer(...) ((void)0)
#define glViewport(...) ignored(__VA_ARGS__)
#define glClipControl(...) ((void)0)
#define glEnable(...) ((void)0)
#define glDisable(...) ((void)0)
#define glPolygonMode(...) ((void)0)
#define glDepthFunc(...) ((void)0)
#define glDepthMask(...) ((void)0)
#define glDepthRange(...) ((void)0)
#define glClearDepth(...) ((void)0)
#define glColorMask(...) ((void)0)
#define glScissor(...) ignored(__VA_ARGS__)
#define glClear(...) ((void)0)
#define glClearColor(...) ((void)0)
#define glBindVertexArray(...) ((void)0)
#define glActiveTexture(...) ((void)0)
#define glBindSampler(...) ((void)0)
#define glBindTexture(...) ((void)0)

#include "config.inc"

static struct
{
	BOOL visibility_logging, visibility_cpu_queries;
	GLuint visibility_buffer, flare_counter_buffer, stream_buffer;
	volatile GLuint *visibility_mapped;
	struct { unsigned long count; } visibility_batches[VISIBILITY_BATCH_COUNT];
	unsigned long visibility_batch, flare_draw_count;
	float flare_vertices[VISIBILITY_TEST_SLOTS][4][4];
} device;

struct vertex_layout { int unused; };
struct vertex_array_entry { int unused; } flare_array;
#define layout_attribute(...) ((void)0)
#define vertex_array_get(layout) (&flare_array)
#define state_vertex_array(array) ((void)0)
#define state_vertex_buffer(...) ignored(__VA_ARGS__)
#define stream_upload(data, size) 0UL
#define config_boolean(name) FALSE
#define platform_log(...) ((void)0)
static BOOL visibility_readback_gl_ok(const char *phase) { return TRUE; }

/* the flares' draw: each test's samples are added to its counter */
static GLuint samples[4096];

static void draw_sequential_quads(unsigned long vertices)
{
	GLuint *counters = (GLuint *)buffers[COUNTER_BUFFER];
	unsigned long flare;

	for (flare = 0; flare < vertices / 4; flare++)
		counters[flare] += samples[flare];
}

static int failed, draw_count, environment_drawing;
static GLuint vao, alpha_sampler;
static struct { int rendering, size, spot_partial; } spots;
static float modern_environment_sun_outer_radius(float radius) { return 2 * radius; }
static int environment_order_casters(void) { return 0; }

/* the casters' queue (modern_casters_gl.inl) */
static unsigned long triangles;
static void bind_casters(void) { }
static void flush_casters(void) { }
static void queue_caster(int draw, int first, int count) { triangles += count / 3; }

#include "under_test.inc"

/* a batch of flares, each counting what its number and the batch's give */
static void flares(unsigned long batch, unsigned long count, GLuint seed)
{
	unsigned long first, index;

	device.visibility_batch = batch;
	first = device.visibility_batches[batch].count;
	device.visibility_batches[batch].count += count;
	device.flare_draw_count = count;
	for (index = 0; index < count; index++)
		samples[index] = seed + index;
	xgpu_draw_flare_visibility();
	CHECK(!device.flare_draw_count, "the flares are still to be drawn");
	for (index = 0; index < count; index++)
	{
		GLuint counted = device.visibility_mapped[batch * VISIBILITY_TEST_SLOTS + first + index];

		CHECK(counted == seed + index, "flare %lu of %lu counted %u, not %lu", index, count, counted, seed + index);
	}
}

static unsigned char sky_owners[2] = { 1, 0 };

/* the static map of two surfaces, one with a cutout, each of two triangles
that the sky does and does not own */
static void static_map(void)
{
	unsigned long before[UNIFORM_NAMES], drawn = triangles;
	int index;

	memcpy(before, sets, sizeof(before));
	CHECK(sun_static_caster_create("vertex"), "no program for the static map");
	CHECK(environment_draw_depth(1), "the static map failed");
	CHECK(triangles == drawn + 4, "%lu triangles drawn, not 4", triangles - drawn);
	for (index = 0; index < DRAWN_UNIFORMS; index++)
		CHECK(sets[index] > before[index], "%s not set", uniform_names[index]);
	CHECK(sets[ALPHA_MAP] == programs_made && sets[BONES] == programs_made, "a program's samplers not set");
}

static void static_scene(void)
{
	int index;

	sun.projecting = TRUE;
	sun.writing = SUN_TILE_NEAR;
	sun.sky = 1;
	environment.caster = 90;
	environment.radius = 1;
	draw_count = 2;
	for (index = 0; index < 2; index++)
	{
		draws[index].mesh = index;
		draws[index].nodes = 2;
		draws[index].alpha = index ? 5 : 0;
		meshes[index].count = 6;
		sun.surface_sky[index] = sky_owners;
		sun.surface_tiles[index] = SUN_TILE_NEAR;
	}
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	unsigned long before;
	int frame;

	/* fewer flares after more, more after fewer, every slot at once, and a
	second group in the same batch: each counts from zero */
	CASE("flares")
	{
		visibility_results_initialize();
		CHECK(device.flare_counter_buffer == COUNTER_BUFFER, "no counters");
		before = waits;
		flares(0, 40, 1000);
		flares(0, 7, 5);
		flares(1, VISIBILITY_TEST_SLOTS, 70);
		flares(2, 300, 1);
		CHECK(waits == before, "the driver waited for %lu times by the flares", waits - before);
		return 0;
	}
	/* the static map drawn again and again, then after everything is let go
	of and made again, with another program */
	CASE("sun")
	{
		static_scene();
		static_map();
		before = waits;
		for (frame = 0; frame < 5; frame++)
			static_map();
		CHECK(programs_made == 1 && waits == before, "%u programs, the driver waited for %lu times", programs_made,
			waits - before);
		memset(&sun, 0, sizeof(sun));
		static_scene();
		static_map();
		CHECK(programs_made == 2, "the static map kept a deleted program");
		return 0;
	}
	fprintf(stderr, "unknown case '%s'\n", case_name);
	return 2;
}
