#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "harness.h"
/* A VR session's trace (port/linux/src/vr_trace.c, whole): written here, read back by tools/vr_trace.py. */
typedef unsigned long long Uint64;
/* (the system's own may be here already, by its other headers) */
#undef PTHREAD_MUTEX_INITIALIZER
#undef pthread_mutex_lock
#undef pthread_mutex_unlock
#define pthread_mutex_t int
#define PTHREAD_MUTEX_INITIALIZER 0
static int locked;
#define pthread_mutex_lock(lock) ((void)(lock), locked++)
#define pthread_mutex_unlock(lock) ((void)(lock), locked--)
static Uint64 clock_ns = 5000000000ULL;
static int wanted = 1;
static Uint64 SDL_GetTicksNS(void) { return clock_ns; }
static const char *SDL_GetBasePath(void) { return "./"; }
static int config_boolean(const char *key) { return wanted && !strcmp(key, "debug.vr_trace"); }
void (*platform_log_listener)(const char *line);
static char opened[1200];
static void platform_log(const char *format, ...)
{
	va_list list;
	char line[1200];

	va_start(list, format);
	vsnprintf(line, sizeof(line), format, list);
	va_end(list);
	if (strstr(line, "written to"))
		strcpy(opened, line);
	if (platform_log_listener)
		platform_log_listener(line);
}
#include "math.inc"
#include "states.inc"
#include "under_test.inc"

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	struct vr_frame frame;
	int index;

	memset(&frame, 0, sizeof(frame));
	CASE("off") {
		wanted = 0;
		vr_trace_start();
		vr_trace_frame(&frame);
		CHECK(!opened[0] && !platform_log_listener && !vr_trace.file, "not asked for: no file");
	} else CASE("written") {
		char longest[600];

		vr_trace_start();
		CHECK(opened[0], "opened");
		frame.head.position[1] = 1.5f;
		frame.head.orientation[3] = 1.0f;
		for (index = 0; index < 3; index++)
		{
			clock_ns += 11111111ULL;
			frame.hand[1].tracked = 1;
			frame.hand[1].guessed = index == 2;
			frame.hand[1].buttons = VR_BUTTON_GRIP;
			frame.hand[1].grip.position[0] = 0.25f + 0.05f * (float)index;
			frame.hand[1].grip.position[2] = -0.4f;
			frame.hand[1].grip.orientation[0] = -0.5f;
			frame.hand[1].squeeze = 1.0f;
			frame.hand[0].grip.position[0] = index == 1 ? 1e9f : -99.0f;
			frame.hand[0].stick[1] = -1.0f;
			vr_trace_frame(&frame);
		}
		platform_log("vr: the hand lets go %d", 7);
		memset(longest, 'x', sizeof(longest));
		longest[sizeof(longest) - 1] = 0;
		platform_log("%s", longest);
		clock_ns += 1000000000ULL;
		vr_trace_frame(&frame);
	} else CASE("full") {
		vr_trace_start();
		vr_trace.written = VR_TRACE_MOST - VR_TRACE_FRAME - 3;
		vr_trace_frame(&frame);
		CHECK(vr_trace.file != NULL, "room for one more");
		vr_trace_frame(&frame);
		CHECK(!vr_trace.file, "full: closed");
		vr_trace_frame(&frame);
		platform_log("and the game goes on");
	}
	else return 2;
	CHECK(!locked, "every lock let go (%d)", locked);
	return 0;
}
