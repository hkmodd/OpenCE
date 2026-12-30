/*
VR_WIND_SOUND.H

A sound of the port's own that goes round and round, for vr_wind.c
(dsound_sdl.c's buffers; port/linux/game/vr_wind_sound.c).
*/

#ifndef __VR_WIND_SOUND_H
#define __VR_WIND_SOUND_H

/* `frames` of two channels at `rate` a second, copied (NULL: none) */
void *vr_wind_sound_new(short const *samples, int frames, int rate);
/* it plays or not, so loud (0 to 1, of audio.effects_volume) and at so many
times its rate */
void vr_wind_sound_set(void *sound, int plays, float loudness, float times);

#endif
