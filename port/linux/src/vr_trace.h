/*
VR_TRACE.H

A session's hands and head written to a file (debug.vr_trace; vr_trace.c).
*/

#ifndef __VR_TRACE_H
#define __VR_TRACE_H

struct vr_frame;

/* the file opened, if the setting asks for it */
void vr_trace_start(void);
/* a frame of the headset's: its head's and hands' poses, and their buttons */
void vr_trace_frame(struct vr_frame const *frame);

#endif
