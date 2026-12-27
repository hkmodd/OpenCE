/* The driver's side of the casters' buffers (modern_casters_gl.inl), with real
   memory behind every buffer. The graphics card runs as late as it may: a draw
   reads its command and pose again only once a fence it is behind is waited
   for, or at caster_gl_finish, and must find what was there when it was sent. */
#ifndef CASTER_GL_H
#define CASTER_GL_H
#include <stddef.h>
#include <stdlib.h>

typedef unsigned int GLuint, GLenum, GLbitfield;
typedef int GLint, GLsizeiptr, GLintptr;
typedef struct caster_gl_fence { int draws; } *GLsync;
enum { GL_COPY_WRITE_BUFFER = 9000, GL_DRAW_INDIRECT_BUFFER, GL_TEXTURE_BUFFER, GL_STATIC_DRAW, GL_INT,
    GL_RGBA32F, GL_MAX_TEXTURE_BUFFER_SIZE, GL_SYNC_GPU_COMMANDS_COMPLETE, GL_TIMEOUT_EXPIRED = 0x911B, GL_SYNC_FLUSH_COMMANDS_BIT = 1,
    GL_MAP_WRITE_BIT = 2, GL_MAP_PERSISTENT_BIT = 64, GL_MAP_COHERENT_BIT = 128 };

struct caster_gl_command { GLuint count, instances, first_index; GLint first_vertex; GLuint pose; };
static void caster_drawn(const struct caster_gl_command *command, const float *pose); /* the test's */
static struct { int draw; const float *from; float matrix[16]; } *caster_gl_reads;
static int caster_gl_read_count, caster_gl_read_done;

static struct { char *data; int size, stored; } caster_gl_buffers[256];
static struct { struct caster_gl_command command, *from; float pose[16]; const float *pose_from; } *caster_gl_sent;
static int caster_gl_names, caster_gl_live, caster_gl_error, caster_gl_no_memory, caster_gl_texels = 1 << 27;
static int caster_gl_copy, caster_gl_array, caster_gl_indirect, caster_gl_poses;
static int caster_gl_draws, caster_gl_done, caster_gl_multi_draws, caster_gl_fences, caster_gl_waits;
static struct { int buffer, stride; size_t offset; } caster_gl_attributes[5];
static int caster_gl_elements;

static void glGenBuffers(int n, GLuint *id)
{
    CHECK(n == 1 && caster_gl_names < 255, "one buffer at a time");
    *id = ++caster_gl_names;
    caster_gl_live++;
}
static void glDeleteBuffers(int n, const GLuint *id)
{
    CHECK(n == 1 && *id && *id <= (GLuint)caster_gl_names, "a buffer that exists");
    free(caster_gl_buffers[*id].data);
    caster_gl_buffers[*id].data = NULL;
    caster_gl_live--;
}
static void glBindBuffer(GLenum target, GLuint id)
{
    if (target == GL_COPY_WRITE_BUFFER) caster_gl_copy = id;
    else if (target == GL_ARRAY_BUFFER) caster_gl_array = id;
    else if (target == GL_ELEMENT_ARRAY_BUFFER) caster_gl_elements = id;
    else if (target == GL_DRAW_INDIRECT_BUFFER) caster_gl_indirect = id;
}
static void glBufferData(GLenum target, GLsizeiptr size, const void *data, GLenum usage)
{
    int id = target == GL_ARRAY_BUFFER ? caster_gl_array : caster_gl_copy;
    CHECK(id && !caster_gl_buffers[id].data, "new storage for a new buffer");
    if (caster_gl_no_memory) { caster_gl_error = 1; return; }
    caster_gl_buffers[id].data = malloc(size);
    caster_gl_buffers[id].size = size;
    if (data) memcpy(caster_gl_buffers[id].data, data, size);
}
static void glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void *data)
{
    CHECK(offset >= 0 && offset + size <= caster_gl_buffers[caster_gl_copy].size, "items inside their buffer");
    memcpy(caster_gl_buffers[caster_gl_copy].data + offset, data, size);
}
static void glCopyNamedBufferSubData(GLuint from, GLuint to, GLintptr a, GLintptr b, GLsizeiptr size)
{
    CHECK(a + size <= caster_gl_buffers[from].size && b + size <= caster_gl_buffers[to].size, "copy inside both buffers");
    memcpy(caster_gl_buffers[to].data + b, caster_gl_buffers[from].data + a, size);
}
static void glBufferStorage(GLenum target, GLsizeiptr size, const void *data, GLbitfield flags)
{
    glBufferData(target, size, data, 0);
    caster_gl_buffers[caster_gl_copy].stored = flags;
}
static void *glMapBufferRange(GLenum target, GLintptr offset, GLsizeiptr size, GLbitfield flags)
{
    CHECK(!offset && (size == caster_gl_buffers[caster_gl_copy].size || caster_gl_no_memory), "the whole stream is mapped");
    CHECK(flags == (GLbitfield)caster_gl_buffers[caster_gl_copy].stored &&
          (flags & GL_MAP_PERSISTENT_BIT) && (flags & GL_MAP_COHERENT_BIT), "it stays mapped while it is drawn from");
    return caster_gl_buffers[caster_gl_copy].data;
}
static void glGetIntegerv(GLenum name, GLint *value)
{
    CHECK(name == GL_MAX_TEXTURE_BUFFER_SIZE, "the size of the pose texture is checked");
    *value = caster_gl_texels;
}
static void glGenTextures(int n, GLuint *id) { *id = 400; }
static void glTexBuffer(GLenum target, GLenum format, GLuint id)
{
    CHECK(target == GL_TEXTURE_BUFFER && format == GL_RGBA32F, "four texels a matrix");
    caster_gl_poses = id;
}
static void glGenVertexArrays(int n, GLuint *id) { *id = 300; }
static void glDeleteVertexArrays(int n, const GLuint *id) {}
static void glEnableVertexAttribArray(GLuint attribute) {}
static void glVertexAttribPointer(GLuint attribute, int n, GLenum type, int normalized, int stride, const void *offset)
{
    CHECK(caster_gl_array && caster_gl_buffers[caster_gl_array].data, "attributes come from a live buffer");
    caster_gl_attributes[attribute].buffer = caster_gl_array;
    caster_gl_attributes[attribute].stride = stride;
    caster_gl_attributes[attribute].offset = (size_t)offset;
}
static void glVertexAttribIPointer(GLuint attribute, int n, GLenum type, int stride, const void *offset)
{
    CHECK(attribute == 4 && n == 1 && type == GL_INT, "the pose is an integer");
    caster_gl_attributes[4].buffer = caster_gl_array;
}
static void glVertexAttribDivisor(GLuint attribute, GLuint divisor)
{
    CHECK(attribute == 4 && divisor == 1, "the pose advances once an instance");
}
static void caster_gl_retire(int draws)
{
    for (; caster_gl_read_done < caster_gl_read_count && caster_gl_reads[caster_gl_read_done].draw < draws; caster_gl_read_done++)
        CHECK(!memcmp(caster_gl_reads[caster_gl_read_done].matrix, caster_gl_reads[caster_gl_read_done].from, 64),
              "a stream was written over before draw %d had read it", caster_gl_reads[caster_gl_read_done].draw);
    for (; caster_gl_done < draws; caster_gl_done++)
        CHECK(!memcmp(&caster_gl_sent[caster_gl_done].command, caster_gl_sent[caster_gl_done].from, sizeof(struct caster_gl_command)) &&
              !memcmp(caster_gl_sent[caster_gl_done].pose, caster_gl_sent[caster_gl_done].pose_from, 64),
              "a stream was written over before draw %d had read it", caster_gl_done);
}
static GLsync glFenceSync(GLenum condition, GLbitfield flags)
{
    GLsync fence = malloc(sizeof(*fence));
    CHECK(condition == GL_SYNC_GPU_COMMANDS_COMPLETE && !flags, "a fence for finished commands");
    fence->draws = caster_gl_draws;
    caster_gl_fences++;
    return fence;
}
static GLenum glClientWaitSync(GLsync fence, GLbitfield flags, unsigned long long limit)
{
    CHECK(fence && flags == GL_SYNC_FLUSH_COMMANDS_BIT && limit, "a wait that can end");
    if (++caster_gl_waits % 3 == 0) return GL_TIMEOUT_EXPIRED; /* a stalled card: nothing is done yet */
    caster_gl_retire(fence->draws);
    return 0;
}
static void glDeleteSync(GLsync fence) { caster_gl_fences--; free(fence); }
static void glMultiDrawElementsIndirect(GLenum mode, GLenum type, const void *offset, int count, int stride)
{
    const struct caster_gl_command *commands = (const void *)(caster_gl_buffers[caster_gl_indirect].data + (size_t)offset);
    int i;
    CHECK(mode == GL_TRIANGLES && type == GL_UNSIGNED_SHORT && !stride && count > 0, "packed commands");
    caster_gl_multi_draws++;
    for (i = 0; i < count; i++)
    {
        const float *pose = (const float *)caster_gl_buffers[caster_gl_poses].data + commands[i].pose * 16;
        CHECK((commands[i].pose + 1) * 64 <= (GLuint)caster_gl_buffers[caster_gl_poses].size && commands[i].instances == 1,
              "one instance of a pose in the stream");
        if (!(caster_gl_draws & (caster_gl_draws - 1)))
            caster_gl_sent = realloc(caster_gl_sent, (caster_gl_draws ? 2 * caster_gl_draws : 1) * sizeof(*caster_gl_sent));
        caster_gl_sent[caster_gl_draws].command = commands[i];
        caster_gl_sent[caster_gl_draws].from = (struct caster_gl_command *)&commands[i];
        memcpy(caster_gl_sent[caster_gl_draws].pose, pose, 64);
        caster_gl_sent[caster_gl_draws].pose_from = pose;
        caster_gl_draws++;
        caster_drawn(&commands[i], pose);
    }
}
static const float *caster_gl_matrix(int matrix)
{
    CHECK(matrix >= 0 && (matrix + 1) * 64 <= caster_gl_buffers[caster_gl_poses].size, "a matrix in the stream");
    return (const float *)caster_gl_buffers[caster_gl_poses].data + matrix * 16;
}
/* A matrix that the draw at hand reads besides its first. */
static const float *caster_gl_read(int matrix)
{
    const float *from = caster_gl_matrix(matrix);
    if (!(caster_gl_read_count & (caster_gl_read_count - 1)))
        caster_gl_reads = realloc(caster_gl_reads, (caster_gl_read_count ? 2 * caster_gl_read_count : 1) * sizeof(*caster_gl_reads));
    caster_gl_reads[caster_gl_read_count].draw = caster_gl_draws - 1;
    caster_gl_reads[caster_gl_read_count].from = from;
    memcpy(caster_gl_reads[caster_gl_read_count++].matrix, from, 64);
    return from;
}
/* the card reaches the last draw; to be called before the streams are deleted */
static void caster_gl_finish(void) { caster_gl_retire(caster_gl_draws); }
#endif
