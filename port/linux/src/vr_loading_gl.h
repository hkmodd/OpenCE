/*
VR_LOADING_GL.H

The program that draws the loading's ring (port/linux/src/vr_loading_gl.c).
*/

#ifndef VR_LOADING_GL_H
#define VR_LOADING_GL_H

/* a fragment program for vr_openxr.c's triangle over an image (`position`, 0 to
1 from the picture's top left). Its uniforms: `place` and `rays[3]`, of
vr_loading_rays; `state`, how much is built and how much of it all is seen */
extern const char *const vr_loading_fragment_text;

#endif
