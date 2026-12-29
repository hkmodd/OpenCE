/*
VR_SCREEN_GL.H

A Ghost's screen and its display drawn (port/linux/src/vr_screen_gl.c), for the game's side
of them (port/linux/game/vr_view.c).
*/

#ifndef VR_SCREEN_GL_H
#define VR_SCREEN_GL_H

/* the glass, in the depth buffer's stencil: the game's models use bits 1 and
2, the modern shadows 128 */
#define VR_SCREEN_STENCIL 4

struct vr_screen_view
{
	/* the glass's own frame (vr_screen.h) to the picture's clip space
	(Direct3D's, column by column) */
	float clip[16];
	float open;    /* how much of it is, from its middle */
	float eye[4];  /* the picture's eye, and the world's up, in its frame */
	float up[4];
	float heading; /* the vehicle's, in radians to the left */
	float speed;   /* of its most */
	float kilometres; /* ... and an hour */
	float seat[4]; /* its frame's origin in the vehicle's model: ahead and up (metres) */
};

int vr_screen_gl_store(const void *vertices, int vertex_bytes, int stride, int rim_offset,
	const unsigned short *indices, int glass_indices, int index_count);
int vr_screen_gl_mark(const struct vr_screen_view *view);
void vr_screen_gl_draw(const struct vr_screen_view *view);
/* the vehicle's own display: `count` corners of the hull's triangles it is
painted on (three floats each, the glass's frame), 0 for none; and what it
shows, drawn on it over the world */
void vr_screen_gl_display_store(const float *corners, int count);
void vr_screen_gl_display_draw(const struct vr_screen_view *view);
/* d3d8_gl.c: the draws that follow are the vehicle's hull, or no longer; or
they mark where they are, as the glass is marked: the arms, whose depths are
of a nearer picture than the world's, with a shell drawn round them */
#define VR_SCREEN_HULL_MARKS 2
void halo_vr_screen_hull(int drawing);

/* corners of one of the hull's vertex buffers, somewhere else: a stick the
player tilts, which the model has as a part of the hull */
#define VR_MOVED_VERTICES 96
struct vr_moved_vertices
{
	const void *data; /* the buffer (the game's), its stride and its vertices */
	unsigned long stride;
	unsigned long count;
	int moved;
	unsigned short which[VR_MOVED_VERTICES];
	float places[VR_MOVED_VERTICES][3];
};
/* d3d8_gl.c: the draws that follow have those of `lists` moved (each with a
buffer or, moved 0, none), or with `count` 0 no longer any. `serial` changes
with their places */
#define VR_MOVED_LISTS 2
void halo_vr_moved_vertices(const struct vr_moved_vertices *lists, int count, unsigned long serial);

#endif
