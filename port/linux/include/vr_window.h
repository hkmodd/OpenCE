/*
VR_WINDOW.H

The window's picture of the headset's view, held steady for who watches it
or films it (port/linux/src/vr_window.c, vr.window_steady).
*/

#ifndef VR_WINDOW_H
#define VR_WINDOW_H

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

#endif
