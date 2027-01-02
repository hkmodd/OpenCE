/*
VR_WINDOW.H

The window's picture of the headset's view, for who watches it or films it:
what it shows (port/linux/src/vr_window.c, vr.window_view, vr.window_steady),
and its drawing (vr_window_gl.c).
*/

#ifndef VR_WINDOW_H
#define VR_WINDOW_H

#include "vr_math.h"

struct vr_window
{
	/* the eye's turn of the last frame, and the camera's, which follows it by
	two steps */
	float last[4];
	float first[4];
	float steady[4];
	int valid;
};

/* a frame, `seconds` long, of the eye turned `eye` (a quaternion, LOCAL), whose
picture reaches the tangents given (left, right, down, up; left and down
negative), for a window `aspect` times as wide as it is high. The window's
pixel at (x, y), from -1 to 1, right and up, shows what the eye's picture has
on the ray rays[0] + x rays[1] + y rays[2], in the eye's own axes (-z ahead) */
void vr_window_step(struct vr_window *window, const float eye[4], const float tangents[4], float aspect,
	float seconds, float rays[3][3]);
/* ... and not steadied: the widest view of the window's shape about the middle
of the picture */
void vr_window_crop(const float tangents[4], float aspect, float rays[3][3]);

/* an eye's picture: where it was seen from (LOCAL) and the tangents it reaches
(left, right, down, up; left and down negative) */
struct vr_window_eye
{
	struct vr_pose pose;
	float tangents[4];
};

/* the tangents both eyes' pictures reach together, seen from the eye `own`: its
own, and as far to each side as the other sees */
void vr_window_field(const struct vr_window_eye *own, const struct vr_window_eye *other, float tangents[4]);
/* what the other eye sees at what this one does: of the point the way `ray`
(own axes, -z ahead) at the distance 1 / w along the eye's axis (ray's z is -1),
the other's place for it, times w, is rows * (ray, w) */
void vr_window_across(const struct vr_window_eye *own, const struct vr_window_eye *other, float rows[3][4]);
/* a picture held in the room at `place`, facing its +z: the camera at `pose`
(LOCAL) with these rays, in the picture's own axes: where it is, and its rays.
0 when it is behind the picture */
int vr_window_before(const struct vr_pose *place, const struct vr_pose *pose, float rays[3][3], float from[3],
	float turned[3][3]);

#ifndef HALO_GLES
/* ---------- the drawing (vr_window_gl.c): OpenGL's names as its own types */

/* an eye's picture kept with its depth: `texture` and `depth`, width by height,
their rows from the top. One over a pixel's distance (metres) is depth *
scale[0] + scale[1]; where the stencil's first bit is set (the hands and the
weapon, drawn in a projection of their own), `weapon` times that. `nearest` is
the depth of what the lens hides. 0 when it could not be kept */
int vr_window_gl_keep(int eye, unsigned int texture, unsigned int depth, int width, int height, const float scale[2],
	float weapon, float nearest);
/* one eye's picture (`texture`, its rows from the bottom) that reaches these
tangents, or both eyes' kept (`texture` 0), `own` the eye it is seen from, into
the framebuffer bound, width by height; 0 when it could not be */
int vr_window_gl_draw(unsigned int texture, int own, const struct vr_window_eye eyes[2], float rays[3][3], int width,
	int height);
/* a picture of the headset's layers over it: its size in metres, its rows from
the top or not, whether what is clear in it is */
void vr_window_gl_layer(unsigned int texture, const float from[3], float rays[3][3], float across, float high,
	int rows_from_top, int clear, int width, int height);
void vr_window_gl_dispose(void);
#endif

#endif
