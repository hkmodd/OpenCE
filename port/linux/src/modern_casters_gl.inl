/* The draws of the Modern shadow maps. Included by modern_shadows_gl.c.

   Every mesh lies in one pair of buffers and a queue's poses in one buffer
   texture, so casters that differ in nothing else are one multi-draw. Each
   command's first instance is its pose's first matrix, which the vertex
   shader reads from an attribute that advances once per instance. */

/* Past the units of the game's stages and of the receivers' maps. */
enum { CASTER_POSE_UNIT = 16 };

/* A buffer that stays mapped, written section after section. A section is
   written again only once the graphics card has passed the fence put after
   the last draw that read it. A whole queue's poses fit in one section. */
enum { STREAM_SECTIONS = 3 };
enum { POSE_SECTION = SUN_DRAWS * SHADOW_NODES, COMMAND_SECTION = 8 * SUN_DRAWS,
	POSE_STREAM = STREAM_SECTIONS * POSE_SECTION };
struct caster_stream
{
	GLuint buffer;
	char *mapped;
	int next, turn, section, size;
	GLsync fences[STREAM_SECTIONS];
};

struct caster_command
{
	GLuint count, instances, first_index;
	GLint first_vertex;
	GLuint pose;
};

/* One of the two buffers that hold every mesh. */
struct caster_items
{
	GLuint buffer;
	int count, capacity;
};

static struct
{
	GLuint array, sequence, pose_texture;
	struct caster_items vertices, indices;
	struct caster_stream poses, commands;
	int pose_base, uploaded, command_count;
	struct caster_command queue[SUN_DRAWS];
} casters;

#define CASTER_POSES \
	"layout(location=4) in int pose; uniform samplerBuffer bones;\n" \
	"mat4 bone(float node){int i=(pose+int(node))*4;\n" \
	" return mat4(texelFetch(bones,i),texelFetch(bones,i+1),texelFetch(bones,i+2),texelFetch(bones,i+3));}\n"

/* A caster program's samplers keep their units for as long as it lives. */
static void set_caster_samplers(GLuint caster)
{
	glUseProgram(caster);
	glUniform1i(glGetUniformLocation(caster, "alpha_map"), 9);
	glUniform1i(glGetUniformLocation(caster, "bones"), CASTER_POSE_UNIT);
}

static const float *draw_pose(int draw)
{
	return poses[draws[draw].pose];
}

static int create_stream(struct caster_stream *stream, int section, int size)
{
	GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
	GLsizeiptr bytes = (GLsizeiptr)STREAM_SECTIONS * section * size;
	stream->section = section;
	stream->size = size;
	glGenBuffers(1, &stream->buffer);
	glBindBuffer(GL_COPY_WRITE_BUFFER, stream->buffer);
	glBufferStorage(GL_COPY_WRITE_BUFFER, bytes, NULL, flags);
	stream->mapped = glMapBufferRange(GL_COPY_WRITE_BUFFER, 0, bytes, flags);
	return stream->mapped != NULL;
}

/* Deleting a buffer also ends its mapping. */
static void dispose_stream(struct caster_stream *stream)
{
	int i;
	for (i = 0; i < STREAM_SECTIONS; i++)
		if (stream->fences[i]) glDeleteSync(stream->fences[i]);
	if (stream->buffer) glDeleteBuffers(1, &stream->buffer);
	memset(stream, 0, sizeof(*stream));
}

static int stream_has_room(const struct caster_stream *stream, int count)
{
	return stream->next + count <= (stream->turn + 1) * stream->section;
}

/* Moves on to the next section unless this one has room for the items. Every
   draw that reads the section being left must have been submitted. */
static void reserve_stream(struct caster_stream *stream, int count)
{
	if (!stream_has_room(stream, count))
	{
		GLsync *fence;
		stream->fences[stream->turn] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
		stream->turn = (stream->turn + 1) % STREAM_SECTIONS;
		stream->next = stream->turn * stream->section;
		fence = &stream->fences[stream->turn];
		if (*fence)
		{
			/* (however long a stalled card takes: it still reads the section) */
			while (glClientWaitSync(*fence, GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000ull) == GL_TIMEOUT_EXPIRED) ;
			glDeleteSync(*fence);
			*fence = 0;
		}
	}
}

/* Returns the place of the first of the items in the stream. */
static int append_stream(struct caster_stream *stream, const void *items, int count)
{
	int first;
	reserve_stream(stream, count);
	first = stream->next;
	memcpy(stream->mapped + (size_t)first * stream->size, items, (size_t)count * stream->size);
	stream->next += count;
	return first;
}

static void dispose_casters(void)
{
	if (casters.array) glDeleteVertexArrays(1, &casters.array);
	if (casters.vertices.buffer) glDeleteBuffers(1, &casters.vertices.buffer);
	if (casters.indices.buffer) glDeleteBuffers(1, &casters.indices.buffer);
	if (casters.sequence) glDeleteBuffers(1, &casters.sequence);
	if (casters.pose_texture) glDeleteTextures(1, &casters.pose_texture);
	dispose_stream(&casters.poses);
	dispose_stream(&casters.commands);
	memset(&casters, 0, sizeof(casters));
}

static int create_casters(void)
{
	static GLint sequence[POSE_STREAM];
	GLint texels = 0;
	int i;
	if (casters.array) return 1;
	glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &texels);
	if (texels < 4 * POSE_STREAM)
	{
		platform_log("GPU: modern shadows need buffer textures of %d texels; the driver allows %d", 4 * POSE_STREAM, texels);
		return 0;
	}
	if (!create_stream(&casters.poses, POSE_SECTION, sizeof(poses[0])) ||
		!create_stream(&casters.commands, COMMAND_SECTION, sizeof(struct caster_command)))
	{
		dispose_casters();
		return 0;
	}
	glGenTextures(1, &casters.pose_texture);
	glActiveTexture(GL_TEXTURE0 + CASTER_POSE_UNIT);
	glBindTexture(GL_TEXTURE_BUFFER, casters.pose_texture);
	glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, casters.poses.buffer);
	glGenVertexArrays(1, &casters.array);
	glBindVertexArray(casters.array);
	for (i = 0; i < 5; i++) glEnableVertexAttribArray(i);
	for (i = 0; i < POSE_STREAM; i++) sequence[i] = i;
	glGenBuffers(1, &casters.sequence);
	glBindBuffer(GL_ARRAY_BUFFER, casters.sequence);
	glBufferData(GL_ARRAY_BUFFER, sizeof(sequence), sequence, GL_STATIC_DRAW);
	glVertexAttribIPointer(4, 1, GL_INT, 0, NULL);
	glVertexAttribDivisor(4, 1);
	return 1;
}

/* An error of an earlier call is not the coming allocation's. (No more than a
   few: a lost context reports one each time.) */
static void forget_gl_errors(void)
{
	int i;
	for (i = 0; i < 8 && glGetError() != GL_NO_ERROR; i++) ;
}

/* Make room for more items. The buffer and the meshes in it stay as they
   were if a larger one cannot be had. */
static int reserve_caster_items(struct caster_items *items, int more, int size)
{
	GLuint next = 0;
	int capacity = items->capacity ? items->capacity : 65536;
	if (items->count + more <= items->capacity) return 1;
	while (capacity < items->count + more) capacity *= 2;
	glGenBuffers(1, &next);
	glBindBuffer(GL_COPY_WRITE_BUFFER, next);
	glBufferData(GL_COPY_WRITE_BUFFER, (GLsizeiptr)capacity * size, NULL, GL_STATIC_DRAW);
	if (glGetError() != GL_NO_ERROR)
	{
		glDeleteBuffers(1, &next);
		return 0;
	}
	if (items->count) glCopyNamedBufferSubData(items->buffer, next, 0, 0, (GLsizeiptr)items->count * size);
	if (items->buffer) glDeleteBuffers(1, &items->buffer);
	items->buffer = next;
	items->capacity = capacity;
	return 1;
}

static void append_caster_items(struct caster_items *items, const void *data, int count, int size)
{
	glBindBuffer(GL_COPY_WRITE_BUFFER, items->buffer);
	glBufferSubData(GL_COPY_WRITE_BUFFER, (GLintptr)items->count * size, (GLsizeiptr)count * size, data);
	items->count += count;
}

static int append_caster_mesh(struct shadow_mesh *mesh, const struct modern_shadow_vertex *vertices,
	int vertex_count, const unsigned short *indices, int index_count)
{
	enum { STRIDE = sizeof(struct modern_shadow_vertex) };
	int reserved;
	forget_gl_errors();
	reserved = reserve_caster_items(&casters.vertices, vertex_count, STRIDE) &&
		reserve_caster_items(&casters.indices, index_count, sizeof(*indices));
	/* Without a buffer there is no mesh yet, so nothing to draw either. */
	if (!casters.vertices.buffer || !casters.indices.buffer) return 0;
	/* Either buffer may be a new one, even when the other had no room. */
	glBindVertexArray(casters.array);
	glBindBuffer(GL_ARRAY_BUFFER, casters.vertices.buffer);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, STRIDE, (void *)offsetof(struct modern_shadow_vertex, position));
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, STRIDE, (void *)offsetof(struct modern_shadow_vertex, nodes));
	glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, STRIDE, (void *)offsetof(struct modern_shadow_vertex, weight));
	glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, STRIDE, (void *)offsetof(struct modern_shadow_vertex, uv));
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, casters.indices.buffer);
	if (!reserved) return 0;
	mesh->first_vertex = casters.vertices.count;
	mesh->first_index = casters.indices.count;
	append_caster_items(&casters.vertices, vertices, vertex_count, STRIDE);
	append_caster_items(&casters.indices, indices, index_count, sizeof(*indices));
	return glGetError() == GL_NO_ERROR;
}

static void bind_caster_buffers(void)
{
	glBindVertexArray(casters.array);
	glActiveTexture(GL_TEXTURE0 + CASTER_POSE_UNIT);
	glBindTexture(GL_TEXTURE_BUFFER, casters.pose_texture);
	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, casters.commands.buffer);
}

/* The queue's poses are uploaded once, by the first pass that draws any. */
static void upload_casters(void)
{
	if (casters.uploaded == pose_count) return;
	casters.pose_base = append_stream(&casters.poses, poses, pose_count);
	casters.uploaded = pose_count;
}

static void bind_casters(void)
{
	bind_caster_buffers();
	upload_casters();
}

static void draw_casters(const struct caster_command *commands, int count)
{
	int first = append_stream(&casters.commands, commands, count);
	glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_SHORT, (void *)(first * sizeof(*commands)), count, 0);
}

static void flush_casters(void)
{
	if (casters.command_count) draw_casters(casters.queue, casters.command_count);
	casters.command_count = 0;
}

static void queue_caster(int draw, int first, int count)
{
	const struct shadow_mesh *mesh = &meshes[draws[draw].mesh];
	struct caster_command *command;
	if (casters.command_count == SUN_DRAWS) flush_casters();
	command = &casters.queue[casters.command_count++];
	command->count = count;
	command->instances = 1;
	command->first_index = mesh->first_index + first;
	command->first_vertex = mesh->first_vertex;
	command->pose = casters.pose_base + draws[draw].pose;
}

/* A cutout's mask, coverage and texture coordinates are not in its command.
   Draw what is queued before one of them changes. */
static void bind_cutout(int draw, int *previous, GLint uv, GLint alpha)
{
	int last = *previous;
	int coverage = last < 0 || !draws[last].alpha != !draws[draw].alpha ||
		draws[last].camouflage != draws[draw].camouflage;
	int texture = draws[draw].alpha && (last < 0 || draws[last].alpha != draws[draw].alpha);
	int transform = draws[draw].alpha && (last < 0 || !draws[last].alpha ||
		memcmp(draws[last].uv_transform, draws[draw].uv_transform, sizeof(draws[draw].uv_transform)));
	if (coverage || texture || transform) flush_casters();
	if (coverage) glUniform2f(alpha, draws[draw].alpha != 0, draws[draw].camouflage);
	if (texture) glBindTexture(GL_TEXTURE_2D, draws[draw].alpha);
	if (transform) glUniform4fv(uv, 2, draws[draw].uv_transform);
	*previous = draw;
}
