/*
VR_TRACE.C

debug.vr_trace: where the head and the hands were, each of the headset's
frames, and between them the log's lines as they were written, in a file of
its own beside the executable. A player says "the hand let go by itself" or
"I could not reach it" hours after it happened; the log has that it did, and
this the movement that did it, to be measured and played over.

Little-endian, "HVT1", then records, each a letter and the time (unsigned
32 bits, tenths of a millisecond from the start):
  F  a frame: a pose of the head, then each hand's (left, right): its flags
     (bit 0 tracked, 1 guessed), its buttons (VR_BUTTON_*), its grip's pose,
     trigger, squeeze, index and thumb (0 to 255), stick x and y (-127 to 127)
  L  a line of the log: its length (unsigned 16 bits), and its bytes
A pose is seven signed 16 bits: x, y, z in millimetres (LOCAL) and the
quaternion's x, y, z, w by 32767. tools/vr_trace.py reads it. 63 bytes a
frame: 20 MB an hour at 90 a second.
*/

#ifndef HALO_GLES

#include "halo_vr.h"
#include "vr_trace.h"

#include <SDL3/SDL.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

int config_boolean(const char *key);
void platform_log(const char *format, ...);
/* xbox_kernel.c: given each line platform_log writes */
extern void (*platform_log_listener)(const char *line);

/* no larger than this: ten hours */
#define VR_TRACE_MOST 200000000L
#define VR_TRACE_POSE 14
#define VR_TRACE_HAND (2 + VR_TRACE_POSE + 6)
#define VR_TRACE_FRAME (5 + VR_TRACE_POSE + VR_HAND_COUNT * VR_TRACE_HAND)
#define VR_TRACE_LINE 400

static struct
{
	FILE *file;
	Uint64 start;
	long written;
	pthread_mutex_t lock;
} vr_trace = { NULL, 0, 0, PTHREAD_MUTEX_INITIALIZER };

static unsigned char *vr_trace_short(unsigned char *out, float value)
{
	int whole = value >= 32767.0f ? 32767 : value <= -32767.0f ? -32767 : value == value ?
		(int)(value + (value < 0.0f ? -0.5f : 0.5f)) : 0;

	out[0] = (unsigned char)(whole & 0xff);
	out[1] = (unsigned char)(whole >> 8 & 0xff);
	return out + 2;
}

static unsigned char *vr_trace_pose(unsigned char *out, struct vr_pose const *pose)
{
	int axis;

	for (axis = 0; axis < 3; axis++)
		out = vr_trace_short(out, pose->position[axis] * 1000.0f);
	for (axis = 0; axis < 4; axis++)
		out = vr_trace_short(out, pose->orientation[axis] * 32767.0f);
	return out;
}

static unsigned char vr_trace_byte(float value, float scale)
{
	float scaled = value * scale;

	return (unsigned char)(int)(scaled > scale ? scale : scaled < -scale ? -scale : scaled == scaled ? scaled : 0.0f);
}

static unsigned char *vr_trace_begin(unsigned char *out, char kind)
{
	unsigned long now = (unsigned long)((SDL_GetTicksNS() - vr_trace.start) / 100000);
	int byte;

	*out++ = (unsigned char)kind;
	for (byte = 0; byte < 4; byte++)
		*out++ = (unsigned char)(now >> 8 * byte & 0xff);
	return out;
}

/* (whole records only, and none once the file is full or a write fails) */
static void vr_trace_write(unsigned char const *record, size_t size)
{
	pthread_mutex_lock(&vr_trace.lock);
	if (vr_trace.file)
	{
		if (vr_trace.written + (long)size > VR_TRACE_MOST || fwrite(record, 1, size, vr_trace.file) != size)
		{
			fclose(vr_trace.file);
			vr_trace.file = NULL;
		}
		else
		{
			vr_trace.written += (long)size;
		}
	}
	pthread_mutex_unlock(&vr_trace.lock);
}

static void vr_trace_line(const char *line)
{
	unsigned char record[5 + 2 + VR_TRACE_LINE], *out = vr_trace_begin(record, 'L');
	size_t length = strlen(line);

	if (length > VR_TRACE_LINE)
		length = VR_TRACE_LINE;
	*out++ = (unsigned char)(length & 0xff);
	*out++ = (unsigned char)(length >> 8);
	memcpy(out, line, length);
	vr_trace_write(record, (size_t)(out - record) + length);
	/* (what led to a crash is what is wanted most) */
	pthread_mutex_lock(&vr_trace.lock);
	if (vr_trace.file)
		fflush(vr_trace.file);
	pthread_mutex_unlock(&vr_trace.lock);
}

void vr_trace_frame(struct vr_frame const *frame)
{
	unsigned char record[VR_TRACE_FRAME], *out;
	int hand;

	if (!vr_trace.file)
		return;
	out = vr_trace_pose(vr_trace_begin(record, 'F'), &frame->head);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hand const *held = &frame->hand[hand];

		*out++ = (unsigned char)((held->tracked != 0) | (held->guessed != 0) << 1);
		*out++ = (unsigned char)held->buttons;
		out = vr_trace_pose(out, &held->grip);
		*out++ = vr_trace_byte(held->trigger, 255.0f);
		*out++ = vr_trace_byte(held->squeeze, 255.0f);
		*out++ = vr_trace_byte(held->index, 255.0f);
		*out++ = vr_trace_byte(held->thumb, 255.0f);
		*out++ = vr_trace_byte(held->stick[0], 127.0f);
		*out++ = vr_trace_byte(held->stick[1], 127.0f);
	}
	vr_trace_write(record, sizeof(record));
}

void vr_trace_start(void)
{
	char path[1024], stamp[32];
	const char *base = SDL_GetBasePath();
	time_t now = time(NULL);

	if (vr_trace.file || !config_boolean("debug.vr_trace"))
		return;
	strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", localtime(&now));
	snprintf(path, sizeof(path), "%svr_trace-%s.bin", base ? base : "", stamp);
	vr_trace.start = SDL_GetTicksNS();
	vr_trace.file = fopen(path, "wb");
	if (!vr_trace.file)
	{
		platform_log("vr: %s cannot be written: no trace", path);
		return;
	}
	vr_trace_write((unsigned char const *)"HVT1", 4);
	platform_log_listener = vr_trace_line;
	platform_log("vr: the head and the hands are written to %s (debug.vr_trace)", path);
}

#endif
