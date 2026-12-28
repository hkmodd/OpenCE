/*
VR_RELOAD_SOUND.H

The sounds of the reload done by hand: each step its own piece of the sound
that the weapon's reload animation plays (vr_reload_sound.c).
*/

#ifndef __VR_RELOAD_SOUND_H
#define __VR_RELOAD_SOUND_H

#include "vr_reload.h"

/* a step's piece of the sound's samples, in bytes; none: from == to */
struct vr_reload_piece
{
	long from, to;
};

/* the pieces of a sound (Xbox ADPCM, `size` bytes of `channels` channels at
`rate` samples a second) that belong to the script's steps, one for each */
void vr_reload_sound_cut(void const *samples, long size, short channels, long rate,
	struct vr_reload_script const *script, struct vr_reload_piece *pieces);

/* the step of the weapon's reload is heard, from the weapon; the sound is
the reload animation's */
void vr_reload_sound_play(long weapon_index, long definition_index, struct vr_reload_script const *script, short step);

#endif
