/* A reload's sound cut into a piece for each step of it (port/linux/game/vr_reload_sound.c). */
#include "harness.h"
#include <math.h>
static long asked_index;
static int asked;
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
typedef struct { real n[13]; } real_matrix4x3;
struct real_bounds { real lower, upper; };
static real_point3d const origin;
static real_vector3d const ahead;
#define global_origin3d (&origin)
#define global_forward3d (&ahead)
long object_impulse_sound_new(long object_index, long definition_index, short marker, real_point3d const *position,
	real_vector3d const *forward, real scale);
struct sound_definition;
struct sound_definition *sound_definition_get(long index);
#include "under_test.inc"

#define RATE 22050
#define BLOCK (XBOX_ADPCM_BLOCK_BYTES)
static unsigned char samples[BLOCK * 2 * 1100];
static struct sound_permutation permutation;
static struct sound_definition definition;
static struct vr_reload_script script;

struct sound_definition *sound_definition_get(long index)
{
	(void)index;
	return &definition;
}

long object_impulse_sound_new(long object_index, long definition_index, short marker, real_point3d const *position,
	real_vector3d const *forward, real scale)
{
	(void)definition_index, (void)marker, (void)position, (void)forward, (void)scale;
	CHECK(object_index == 5, "not from the weapon");
	asked++;
	return asked_index;
}

void platform_log(char const *format, ...)
{
	(void)format;
}

/* a clack in the silence, `level` of the loudest, over these seconds */
static void clack(double from, double to, double level, unsigned long channels)
{
	short frames[XBOX_ADPCM_BLOCK_SAMPLES * 2];
	int steps[2] = { 40, 40 };
	long block;
	unsigned long k;

	for (block = (long)(from * RATE / 64 + 0.5); block < (long)(to * RATE / 64 + 0.5); block++)
	{
		for (k = 0; k < 64 * channels; k++)
			frames[k] = (short)(level * 20000.0 * sin((double)(k / channels) * 0.7));
		xbox_adpcm_encode_block(frames, 64, channels, steps, samples + block * BLOCK * (long)channels);
	}
}

static double seconds_of(long bytes, long channels)
{
	return (double)bytes / (BLOCK * channels) * 64.0 / RATE;
}

static void near_to(char const *what, double value, double expected)
{
	CHECK(fabs(value - expected) < 0.012, "%s at %.3f s, not %.3f", what, value, expected);
}

/* the assault rifle's: a pull, a magazine out, in, pushed home, and the handle home */
static void rifle(real frame_seconds)
{
	static short const strokes[5][2] = { { 7, 10 }, { 23, 33 }, { 33, 38 }, { 42, 45 }, { 55, 58 } };
	int k;

	memset(&script, 0, sizeof(script));
	script.frames = 72;
	script.count = 5;
	script.frame_seconds = frame_seconds;
	for (k = 0; k < 5; k++)
	{
		script.steps[k].from = strokes[k][0];
		script.steps[k].to = strokes[k][1];
	}
}

static void sounds(unsigned long channels)
{
	memset(samples, 0, sizeof(samples));
	clack(0.26, 0.47, 1.0, channels);
	clack(1.09, 1.17, 0.14, channels);
	clack(1.78, 1.84, 0.8, channels);
	clack(2.27, 2.31, 0.9, channels);
	/* (a breath in it: one piece still) */
	clack(2.35, 2.41, 0.9, channels);
}

int main(int argc, char **argv)
{
	char const *name = argc > 1 ? argv[1] : "";
	struct vr_reload_piece pieces[VR_RELOAD_STEPS];
	long const size = BLOCK * 1000;
	long from, to;
	int k;

	/* (a PAL map's 72 frames over 87 ticks) */
	rifle(87.0f / 72.0f / 30.0f);
	sounds(1);
	if (!strcmp(name, "cut"))
	{
		vr_reload_sound_cut(samples, size, 1, RATE, &script, pieces);
		near_to("the pull", seconds_of(pieces[0].from, 1), 0.254);
		near_to("its end", seconds_of(pieces[0].to, 1), 0.50);
		near_to("the magazine out", seconds_of(pieces[1].from, 1), 1.084);
		CHECK(pieces[2].to == 0, "the magazine set in has the next one's sound");
		near_to("pushed home", seconds_of(pieces[3].from, 1), 1.774);
		near_to("its end", seconds_of(pieces[3].to, 1), 1.87);
		near_to("the handle", seconds_of(pieces[4].from, 1), 2.264);
		near_to("its end", seconds_of(pieces[4].to, 1), 2.44);
		for (k = 0; k < 5; k++)
			CHECK(pieces[k].from % BLOCK == 0 && pieces[k].to % BLOCK == 0 && pieces[k].to <= size, "not whole blocks");
	}
	else if (!strcmp(name, "slide"))
	{
		/* the pistol's: the magazine out, in (it touches, then clicks in), and
		the slide home by itself, close behind */
		static short const strokes[3][2] = { { 15, 22 }, { 22, 33 }, { 39, 40 } };

		memset(&script, 0, sizeof(script));
		script.count = 3;
		script.frames = 55;
		script.frame_seconds = 67.0f / 55.0f / 30.0f;
		for (k = 0; k < 3; k++)
		{
			script.steps[k].kind = k == 0 ? _vr_reload_out : k == 1 ? _vr_reload_in : _vr_reload_own;
			script.steps[k].from = strokes[k][0];
			script.steps[k].to = strokes[k][1];
		}
		memset(samples, 0, sizeof(samples));
		clack(0.54, 0.69, 0.8, 1);
		clack(1.08, 1.16, 0.14, 1);
		clack(1.24, 1.44, 1.0, 1);
		clack(1.48, 1.52, 0.7, 1);
		vr_reload_sound_cut(samples, size, 1, RATE, &script, pieces);
		near_to("the magazine clicks in", seconds_of(pieces[1].from, 1), 1.234);
		CHECK(pieces[1].to == pieces[2].from && pieces[1].to > 0, "the slide's in the magazine's too");
		CHECK(seconds_of(pieces[2].from, 1) > 1.43 && seconds_of(pieces[2].from, 1) < 1.485, "the slide from %.3f",
			seconds_of(pieces[2].from, 1));
		near_to("its end", seconds_of(pieces[2].to, 1), 1.55);
		/* with no burst of its own there it has none */
		memset(samples, 0, sizeof(samples));
		clack(1.24, 1.54, 1.0, 1);
		vr_reload_sound_cut(samples, size, 1, RATE, &script, pieces);
		CHECK(pieces[1].to > 0 && pieces[2].to == 0, "half of the magazine's");
	}
	else if (!strcmp(name, "stereo"))
	{
		sounds(2);
		vr_reload_sound_cut(samples, size * 2, 2, RATE, &script, pieces);
		near_to("the pull", seconds_of(pieces[0].from, 2), 0.254);
		near_to("the handle", seconds_of(pieces[4].from, 2), 2.264);
	}
	else if (!strcmp(name, "odd"))
	{
		/* silence, nothing, or more than it takes: no pieces, and nothing read past the end */
		memset(samples, 0, sizeof(samples));
		vr_reload_sound_cut(samples, size, 1, RATE, &script, pieces);
		CHECK(pieces[0].to == 0 && pieces[4].to == 0, "pieces of silence");
		vr_reload_sound_cut(samples, 0, 1, RATE, &script, pieces);
		vr_reload_sound_cut(samples, -36, 1, RATE, &script, pieces);
		vr_reload_sound_cut(samples, 0x7fffffff, 1, RATE, &script, pieces);
		vr_reload_sound_cut(samples, size, 0, RATE, &script, pieces);
		vr_reload_sound_cut(samples, size, 1, 0, &script, pieces);
		CHECK(pieces[0].to == 0, "pieces of nothing");
	}
	else if (!strcmp(name, "clacks"))
	{
		/* the shotgun's pump: a scrape all its way, loudest as it leaves, comes back and is home */
		memset(samples, 0, sizeof(samples));
		clack(0.53, 1.00, 0.06, 1);
		clack(0.60, 0.62, 0.3, 1);
		clack(0.70, 0.74, 0.9, 1);
		clack(0.80, 0.84, 0.03, 1);
		clack(0.87, 0.91, 1.0, 1);
		memset(&script, 0, sizeof(script));
		script.clacks = TRUE;
		script.count = 3;
		script.frame_seconds = 1.4f / 34.0f;
		script.steps[0].to = 15;
		script.steps[1].to = 18;
		script.steps[2].to = 23;
		vr_reload_sound_cut(samples, size, 1, RATE, &script, pieces);
		for (k = 0; k < 3; k++)
		{
			static double const peaks[3] = { 0.60, 0.70, 0.87 }, ends[3] = { 0.70, 0.87, 1.04 };
			double from_seconds = seconds_of(pieces[k].from, 1), to_seconds = seconds_of(pieces[k].to, 1);

			CHECK(from_seconds <= peaks[k] + 0.003 && from_seconds > peaks[k] - 0.06, "clack %d from %.3f", k, from_seconds);
			CHECK(to_seconds > peaks[k] + 0.02 && to_seconds <= ends[k] + 0.003, "clack %d to %.3f", k, to_seconds);
		}
		CHECK(pieces[0].to == pieces[1].from && pieces[1].to == pieces[2].from, "a piece in two of them");
		/* a shell's rattle and its clack, and silence */
		script.count = 2;
		memset(samples, 0, sizeof(samples));
		clack(0.33, 0.43, 1.0, 1);
		vr_reload_sound_cut(samples, size, 1, RATE, &script, pieces);
		CHECK(pieces[2].to == 0, "more pieces than steps");
	}
	else if (!strcmp(name, "taken"))
	{
		permutation.unknown1 = (unsigned long)(size_t)samples;
		permutation.samples.size = size;
		definition.compression = 1;
		asked_index = 77;
		vr_reload_sound_play(5, 9, &script, 3);
		CHECK(asked == 1, "no sound asked for");
		from = to = -5;
		vr_reload_sound_take(78, 9, &permutation, &from, &to);
		CHECK(from == -5 && to == -5, "another sound cut");
		vr_reload_sound_take(77, 9, &permutation, &from, &to);
		near_to("pushed home", seconds_of(from, 1), 1.774);
		near_to("its end", seconds_of(to, 1), 1.87);
		from = to = -5;
		vr_reload_sound_take(77, 9, &permutation, &from, &to);
		CHECK(from == -5, "cut twice, a later sound of its number");
		/* a step known to have none is not asked for */
		vr_reload_sound_play(5, 9, &script, 2);
		CHECK(asked == 1, "a sound for a step that has none");
		/* samples not understood: whole at the first step, nothing after */
		definition.compression = 3;
		vr_reload_sound_play(5, 9, &script, 0);
		from = to = 0;
		vr_reload_sound_take(77, 9, &permutation, &from, &to);
		CHECK(from == 0 && to == 0, "not whole");
		vr_reload_sound_play(5, 9, &script, 1);
		vr_reload_sound_take(77, 9, &permutation, &from, &to);
		CHECK(to == 1, "whole again");
	}
	else
	{
		return 2;
	}
	return 0;
}
