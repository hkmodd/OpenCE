/*
VR_WIND_SOUND.C

The wind's sounds (port/linux/src/vr_wind.c) on the port's DirectSound: each a
buffer of its own, beside the game's channels, so that it takes none of theirs.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_wind_sound.h"

#include <xtl.h>
#include <math.h>

/* DirectSound's silence, in hundredths of a decibel */
#define VR_WIND_NONE (-10000)

struct vr_wind_sound
{
	LPDIRECTSOUNDBUFFER buffer;
	int rate, plays;
};

static struct vr_wind_sound vr_wind_sounds[2];
static int vr_wind_sound_count;

void *vr_wind_sound_new(
	short const *samples,
	int frames,
	int rate)
{
	struct vr_wind_sound *sound = &vr_wind_sounds[vr_wind_sound_count];
	WAVEFORMATEX format;
	DSBUFFERDESC description;

	if (vr_wind_sound_count >= NUMBEROF(vr_wind_sounds))
		return NULL;
	csmemset(&format, 0, sizeof(format));
	format.wFormatTag = WAVE_FORMAT_PCM;
	format.nChannels = 2;
	format.nSamplesPerSec = rate;
	format.wBitsPerSample = 16;
	format.nBlockAlign = 4;
	format.nAvgBytesPerSec = 4 * rate;
	csmemset(&description, 0, sizeof(description));
	description.dwSize = sizeof(description);
	description.lpwfxFormat = &format;
	if (DirectSoundCreateBuffer(&description, &sound->buffer) < 0)
		return NULL;
	if (IDirectSoundBuffer_SetBufferData(sound->buffer, (void *)samples, 4 * frames) < 0)
	{
		IDirectSoundBuffer_Release(sound->buffer);
		return NULL;
	}
	sound->rate = rate;
	sound->plays = FALSE;
	vr_wind_sound_count++;
	return sound;
}

void vr_wind_sound_set(
	void *of,
	int plays,
	float loudness,
	float times)
{
	struct vr_wind_sound *sound = of;

	/* (pitch: 4096 an octave, over 48 kHz) */
	IDirectSoundBuffer_SetPitch(sound->buffer, (long)(4096.0f * logf(times * (float)sound->rate / 48000.0f) / 0.693147f));
	IDirectSoundBuffer_SetVolume(sound->buffer,
		loudness > 0.00001f ? MAX((long)(2000.0f * log10f(loudness)), VR_WIND_NONE) : VR_WIND_NONE);
	if (plays && !sound->plays)
		IDirectSoundBuffer_Play(sound->buffer, 0, 0, DSBPLAY_LOOPING);
	else if (!plays && sound->plays)
		IDirectSoundBuffer_Stop(sound->buffer);
	sound->plays = plays;
}

#endif
