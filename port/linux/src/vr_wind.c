/*
VR_WIND.C

The wind of the player's own speed. The game has none: its player goes at 8
metres a second at most, and a headset's by the run's sprint at 15, on the
hook's rope at 30. What the eyes see go by at the edges tells of speed too,
but makes a seated head sick; what the ears hear does not.

It is noise, made here once, as a wind about a helmet sounds: a rumble under
some 250 Hz, and a hiss about 1.2 kHz that comes in as one goes faster. Each
has two channels that share a little, so that it is all about the head and not
in it, and swells unevenly, as gusts do. Its end runs over into its beginning.
At a walk, and at the game's own run, there is none.
*/

#include "vr_wind.h"

#ifndef HALO_GLES

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "vr_wind_sound.h"

/* none up to this speed (metres a second: over the game's own run), and all
of it at this */
#define VR_WIND_STARTS 9.0f
#define VR_WIND_WHOLE 28.0f
/* the hiss comes in from here */
#define VR_WIND_HISSES 11.0f
/* how loud each is, at most */
#define VR_WIND_RUMBLES 0.80f
#define VR_WIND_HISSING 0.40f
/* it comes in sooner than the speed: a sprint's, a third of the way, is about
half of it, or the level's own air would hide it */
#define VR_WIND_CURVE 0.65f
/* it follows the speed over this (seconds) */
#define VR_WIND_EASES 0.18f
/* the loop's end and beginning, laid one over the other (frames) */
#define VR_WIND_SEAM (VR_WIND_RATE / 2)
/* quieter than this it is not played */
#define VR_WIND_SILENT 0.002f

#define VR_WIND_PI 3.14159265f

static struct
{
	void *sound[VR_WIND_LAYERS];
	int made, playing;
	float speed;
} vr_wind;

static float vr_wind_noise(unsigned int *seed)
{
	*seed = *seed * 1664525u + 1013904223u;
	return (float)(int)(*seed >> 16 & 0xffff) / 32768.0f - 1.0f;
}

/* one value of the sound: its filters' state goes on */
struct vr_wind_voice
{
	float low[4], high;
};

static float vr_wind_filter(struct vr_wind_voice *voice, int layer, float noise)
{
	/* (one pole each: 1 - exp(-2 pi f / rate)) */
	float cut = layer == VR_WIND_RUMBLE ? 0.055f : 0.38f, value = noise;
	int pole;

	for (pole = 0; pole < (layer == VR_WIND_RUMBLE ? 3 : 2); pole++)
	{
		voice->low[pole] += (value - voice->low[pole]) * cut;
		value = voice->low[pole];
	}
	/* (no direct current; the hiss with nothing of the rumble) */
	voice->high += (value - voice->high) * (layer == VR_WIND_RUMBLE ? 0.006f : 0.20f);
	return value - voice->high;
}

void vr_wind_fill(int layer, short *samples, int frames)
{
	/* (gusts: whole times in the loop, so that they meet at its ends) */
	static float const gusts[3] = { 2.0f, 5.0f, 11.0f };
	struct vr_wind_voice voice[2];
	unsigned int seed = layer == VR_WIND_RUMBLE ? 20011115u : 343u;
	float level = layer == VR_WIND_RUMBLE ? 5.2f : 1.5f;
	int frame, channel, gust;

	memset(voice, 0, sizeof(voice));
	memset(samples, 0, sizeof(*samples) * 2 * (size_t)frames);
	/* (the first seam's length is made twice: as the loop begins, and going
	on after its end) */
	for (frame = -VR_WIND_SEAM; frame < frames; frame++)
	{
		float shared = vr_wind_noise(&seed), swell = 1.0f, at = (float)frame / (float)frames, in = 1.0f;
		int place = frame < 0 ? frame + frames : frame;

		for (gust = 0; gust < 3; gust++)
			swell += 0.16f * sinf(2.0f * VR_WIND_PI * (gusts[gust] * at + 0.37f * (float)(gust + layer)));
		/* (before the beginning it comes in, while the end goes) */
		if (frame < 0)
			in = sinf(0.5f * VR_WIND_PI * (1.0f + (float)frame / (float)VR_WIND_SEAM));
		else if (frame >= frames - VR_WIND_SEAM)
			in = cosf(0.5f * VR_WIND_PI * (float)(frame - (frames - VR_WIND_SEAM)) / (float)VR_WIND_SEAM);
		for (channel = 0; channel < 2; channel++)
		{
			float value = vr_wind_filter(&voice[channel], layer, 0.45f * shared + 0.89f * vr_wind_noise(&seed));

			value = value * swell * level * in * 12000.0f + (float)samples[place * 2 + channel];
			samples[place * 2 + channel] = (short)(value > 32000.0f ? 32000.0f : value < -32000.0f ? -32000.0f : value);
		}
	}
}

float vr_wind_loudness(int layer, float speed)
{
	float from = layer == VR_WIND_HISS ? VR_WIND_HISSES : VR_WIND_STARTS;
	float part = (speed - from) / (VR_WIND_WHOLE - from);

	part = part > 0.0f ? part < 1.0f ? part : 1.0f : 0.0f;
	return powf(part, VR_WIND_CURVE) * (layer == VR_WIND_HISS ? VR_WIND_HISSING : VR_WIND_RUMBLES);
}

float vr_wind_pitch(float speed)
{
	float part = (speed - VR_WIND_STARTS) / (VR_WIND_WHOLE - VR_WIND_STARTS);

	return 0.85f + 0.45f * (part > 0.0f ? part < 1.0f ? part : 1.0f : 0.0f);
}

void vr_wind_make(void)
{
	short *samples;
	int layer;

	if (vr_wind.made)
		return;
	samples = malloc(sizeof(*samples) * 2 * VR_WIND_FRAMES);
	vr_wind.made = 1;
	for (layer = 0; samples && layer < VR_WIND_LAYERS; layer++)
	{
		vr_wind_fill(layer, samples, VR_WIND_FRAMES);
		vr_wind.sound[layer] = vr_wind_sound_new(samples, VR_WIND_FRAMES, VR_WIND_RATE);
	}
	free(samples);
}

void vr_wind_update(float speed, float seconds)
{
	int layer, heard;

	vr_wind.speed += (speed - vr_wind.speed) * (seconds < VR_WIND_EASES ? seconds / VR_WIND_EASES : 1.0f);
	heard = vr_wind_loudness(VR_WIND_RUMBLE, vr_wind.speed) > VR_WIND_SILENT;
	if (!heard && !vr_wind.playing)
		return;
	vr_wind_make();
	for (layer = 0; layer < VR_WIND_LAYERS; layer++)
	{
		if (vr_wind.sound[layer])
			vr_wind_sound_set(vr_wind.sound[layer], heard, vr_wind_loudness(layer, vr_wind.speed),
				vr_wind_pitch(vr_wind.speed));
	}
	vr_wind.playing = heard;
}

void vr_wind_reset(void)
{
	vr_wind.speed = 0.0f;
	vr_wind_update(0.0f, 1.0f);
}

#endif
