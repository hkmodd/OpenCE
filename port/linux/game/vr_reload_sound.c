/*
VR_RELOAD_SOUND.C

What the hand does to a weapon is heard as it does it. The game's reload has
one sound for all of it, started with its animation, whose clacks were cut
to the animation's strokes with silence between them. Done by hand
(vr_reload.c) the strokes come when the player makes them, so the sound is
cut at its silences, each piece given to the stroke it lies nearest to, and
a step plays its own. No sound is added to the game's: a map's own weapon
has its own.

The shotgun's have little silence in them (a shell rattles all its way, a
pump slides from one end to the other), so theirs are cut by their peaks: the
loudest about the end of each stroke, from just before it (vr_reload.h's
`clacks`).

The samples are in memory only once the sound cache has loaded them, so a
piece is found when its sound starts (sound_manager.c asks), from the sound
that starts.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_reload_sound.h"
#include "vr_sound.h"
#include "halo_vr.h"
#include "sound/sound_definitions.h"
#include "sound/game_sound.h"
#include "tag_files/tag_files.h"
#include "objects/objects.h"
#include "../src/xbox_adpcm.h"

#include <math.h>
#include <string.h>

/* silence: so far under the loudest (power: 28 dB), for so long (seconds) */
#define VR_RELOAD_SOUND_QUIET 0.00158f
#define VR_RELOAD_SOUND_GAP 0.06f
/* what is kept before a piece and after it, if the next leaves it (seconds) */
#define VR_RELOAD_SOUND_BEFORE 0.006f
#define VR_RELOAD_SOUND_AFTER 0.03f
/* a peak is heard this soon after its step at most, from the quietest there
for so long (seconds) */
#define VR_RELOAD_SOUND_RISE 0.05f
/* what is heard this long before the magazine is in is not of the hand that
sets it; the weapon's own part snaps from this long before it is seen to, in
a burst that the step before it has (seconds), so far over the quietest there */
#define VR_RELOAD_SOUND_EARLY 0.12f
#define VR_RELOAD_SOUND_SNAPS 0.15f
#define VR_RELOAD_SOUND_OVER 10.0f
#define VR_RELOAD_SOUND_LULL 0.01f
/* more pieces than any reload has; a sound of more blocks than this (11 s at
22 kHz) is not cut */
#define VR_RELOAD_SOUND_PIECES 32
#define VR_RELOAD_SOUND_BLOCKS 4096
/* sounds asked for whose first samples are not in memory yet; and those cut */
#define VR_RELOAD_SOUND_PENDING 8
#define VR_RELOAD_SOUND_KNOWN 4
/* sound_definition's compression, encoding and sample rate, those used here */
#define VR_RELOAD_SOUND_XBOX_ADPCM 1
#define VR_RELOAD_SOUND_STEREO 1
#define VR_RELOAD_SOUND_22K 0

void platform_log(char const *format, ...);

/* ---------- globals */

static struct
{
	struct
	{
		long sound_index;
		struct vr_reload_script script;
		short step;
	} pending[VR_RELOAD_SOUND_PENDING];
	short next_pending;
	boolean used;
	struct
	{
		struct sound_permutation const *permutation;
		long definition_index;
		long size;
		short frames, count, from;
		struct vr_reload_piece pieces[VR_RELOAD_STEPS];
	} known[VR_RELOAD_SOUND_KNOWN];
	short next_known;
} vr_reload_sound;

/* ---------- code */

/* the step whose stroke lies nearest to `seconds` */
static short vr_reload_sound_step(
	struct vr_reload_script const *script,
	real seconds)
{
	short index, nearest = NONE;
	real best = 0.0f, frame = vr_reload_frame_seconds(script);

	for (index = 0; index < script->count; index++)
	{
		real from = (real)script->steps[index].from * frame;
		real to = (real)script->steps[index].to * frame;
		real apart = seconds < from ? from - seconds : seconds > to ? seconds - to : 0.0f;

		if (nearest == NONE || apart < best)
		{
			nearest = index;
			best = apart;
		}
	}
	return nearest;
}

/* the pieces of a script of `clacks`, by the power of its blocks */
static void vr_reload_sound_clacks(
	real const *power,
	long blocks,
	real loudest,
	real block_seconds,
	long block_size,
	struct vr_reload_script const *script,
	struct vr_reload_piece *pieces)
{
	real frame = vr_reload_frame_seconds(script);
	long rise = (long)(VR_RELOAD_SOUND_RISE / block_seconds), lull = (long)(VR_RELOAD_SOUND_LULL / block_seconds) + 1;
	long after = (long)(VR_RELOAD_SOUND_AFTER / block_seconds) + 1, end = blocks;
	short index;

	while (end > 0 && power[end - 1] < loudest * VR_RELOAD_SOUND_QUIET)
		end--;
	end = MIN(end + after, blocks);
	/* (the last first: one ends where the next begins) */
	for (index = (short)(script->count - 1); index >= 0; index--)
	{
		long from = index == 0 ? 0 : (long)((real)(script->steps[index - 1].to + script->steps[index].to) * 0.5f *
			frame / block_seconds);
		long block, peak = NONE, start, at;
		real least = 0.0f;

		for (block = from; block < end; block++)
		{
			if (power[block] >= loudest * VR_RELOAD_SOUND_QUIET && (peak == NONE || power[block] > power[peak]))
				peak = block;
		}
		if (peak == NONE)
			continue;
		start = peak;
		for (block = peak; block >= 0 && block >= peak - rise; block--)
		{
			real sum = 0.0f;

			for (at = block; at < block + lull && at < blocks; at++)
				sum += power[at];
			if (block == peak || sum < least)
			{
				least = sum;
				start = block;
			}
		}
		pieces[index].from = start * block_size;
		pieces[index].to = end * block_size;
		end = start;
	}
}

/* the weapon's own part (the pistol's slide) goes home at the block `at`: if
the piece of the step before it goes on till then with a burst after a lull,
that is the part's */
static void vr_reload_sound_snap(
	real const *power,
	long block_size,
	real at,
	real before,
	struct vr_reload_piece *last,
	struct vr_reload_piece *piece)
{
	long from = MAX((long)(at - before), last->from / block_size + 1), to = last->to / block_size, block, lull = NONE;
	real most = 0.0f;

	/* (the quietest that a burst still follows) */
	for (block = to - 1; last->to != 0 && block >= from; block--)
	{
		if (most > power[block] * VR_RELOAD_SOUND_OVER && (lull == NONE || power[block] < power[lull]))
			lull = block;
		most = MAX(most, power[block]);
	}
	if (lull == NONE)
		return;
	piece->from = lull * block_size;
	piece->to = last->to;
	last->to = piece->from;
}

void vr_reload_sound_cut(
	void const *samples,
	long size,
	short channels,
	long rate,
	struct vr_reload_script const *script,
	struct vr_reload_piece *pieces)
{
	static real power[VR_RELOAD_SOUND_BLOCKS];
	struct
	{
		long from, to;
	} bursts[VR_RELOAD_SOUND_PIECES];
	long block_size = XBOX_ADPCM_BLOCK_BYTES * channels, blocks, block, gap, before, after;
	real loudest = 0.0f;
	short count = 0, index;

	for (index = 0; index < VR_RELOAD_STEPS; index++)
		pieces[index].from = pieces[index].to = 0;
	if (channels < 1 || channels > 2 || rate <= 0 || size <= 0 || (blocks = size / block_size) > VR_RELOAD_SOUND_BLOCKS)
		return;
	for (block = 0; block < blocks; block++)
	{
		short decoded[XBOX_ADPCM_BLOCK_SAMPLES * 2];
		short sample;

		xbox_adpcm_decode_block((unsigned char const *)samples + block * block_size, (unsigned long)channels, decoded, 0);
		power[block] = 0.0f;
		for (sample = 0; sample < XBOX_ADPCM_BLOCK_SAMPLES * channels; sample++)
			power[block] += (real)decoded[sample] * (real)decoded[sample];
		loudest = MAX(loudest, power[block]);
	}
	if (loudest <= 0.0f)
		return;
	if (script->clacks)
	{
		vr_reload_sound_clacks(power, blocks, loudest, XBOX_ADPCM_BLOCK_SAMPLES / (real)rate, block_size, script, pieces);
		return;
	}
	gap = (long)(VR_RELOAD_SOUND_GAP * (real)rate / XBOX_ADPCM_BLOCK_SAMPLES) + 1;
	before = (long)(VR_RELOAD_SOUND_BEFORE * (real)rate / XBOX_ADPCM_BLOCK_SAMPLES) + 1;
	after = (long)(VR_RELOAD_SOUND_AFTER * (real)rate / XBOX_ADPCM_BLOCK_SAMPLES) + 1;
	for (block = 0; block < blocks; block++)
	{
		if (power[block] < loudest * VR_RELOAD_SOUND_QUIET)
			continue;
		if (count == 0 || (block - bursts[count - 1].to > gap && count < VR_RELOAD_SOUND_PIECES))
		{
			bursts[count].from = block;
			count++;
		}
		bursts[count - 1].to = block + 1;
	}
	for (index = 0; index < count; index++)
	{
		short step = vr_reload_sound_step(script, (real)bursts[index].from * XBOX_ADPCM_BLOCK_SAMPLES / (real)rate);
		long to = MIN(bursts[index].to + after, index + 1 < count ? bursts[index + 1].from : blocks);

		if (step == NONE)
			continue;
		/* (two of one stroke: with the silence between them) */
		if (pieces[step].to == 0 || (script->steps[step].kind == _vr_reload_in && (real)pieces[step].to / (real)block_size <
			((real)script->steps[step].to * vr_reload_frame_seconds(script) - VR_RELOAD_SOUND_EARLY) * (real)rate /
			XBOX_ADPCM_BLOCK_SAMPLES))
			pieces[step].from = MAX(bursts[index].from - before, 0) * block_size;
		pieces[step].to = to * block_size;
	}
	for (index = 1; index < script->count; index++)
	{
		if (script->steps[index].kind == _vr_reload_own && pieces[index].to == 0)
			vr_reload_sound_snap(power, block_size, (real)script->steps[index].from * vr_reload_frame_seconds(script) *
				(real)rate / XBOX_ADPCM_BLOCK_SAMPLES, VR_RELOAD_SOUND_SNAPS * (real)rate / XBOX_ADPCM_BLOCK_SAMPLES,
				&pieces[index - 1], &pieces[index]);
	}
}

void vr_reload_sound_play(
	long weapon_index,
	long definition_index,
	struct vr_reload_script const *script,
	short step)
{
	long sound_index;
	short index;

	if (definition_index == NONE || step < 0 || step >= script->count)
		return;
	/* (one that has none, if that is known by now) */
	for (index = 0; index < VR_RELOAD_SOUND_KNOWN; index++)
	{
		if (vr_reload_sound.known[index].permutation && vr_reload_sound.known[index].definition_index == definition_index &&
			vr_reload_sound.known[index].frames == script->frames &&
			vr_reload_sound.known[index].count == script->count &&
			vr_reload_sound.known[index].from == script->steps[0].from &&
			vr_reload_sound.known[index].pieces[step].to == 0)
		{
			return;
		}
	}
	/* (where the part is on the gun: a magazine at its well, vr_sound.c) */
	sound_index = object_impulse_sound_new(weapon_index, definition_index,
		(short)(VR_SOUND_FIRST_PERSON_NODE | script->gun),
		script->steps[step].kind == _vr_reload_in ? &script->steps[step].place_to : &script->steps[step].place,
		global_forward3d, 1.0f);
	if (sound_index == NONE)
		return;
	if (!vr_reload_sound.used)
	{
		for (index = 0; index < VR_RELOAD_SOUND_PENDING; index++)
			vr_reload_sound.pending[index].sound_index = NONE;
		vr_reload_sound.used = TRUE;
	}
	index = vr_reload_sound.next_pending;
	vr_reload_sound.next_pending = (short)((index + 1) % VR_RELOAD_SOUND_PENDING);
	vr_reload_sound.pending[index].sound_index = sound_index;
	vr_reload_sound.pending[index].script = *script;
	vr_reload_sound.pending[index].step = step;
}

int vr_reload_sound_piece(
	long sound_index)
{
	short index;

	for (index = 0; vr_reload_sound.used && index < VR_RELOAD_SOUND_PENDING; index++)
	{
		if (vr_reload_sound.pending[index].sound_index == sound_index)
			return TRUE;
	}
	return FALSE;
}

void vr_reload_sound_take(
	long sound_index,
	long definition_index,
	struct sound_permutation const *permutation,
	long *from,
	long *to)
{
	struct sound_definition const *definition;
	struct vr_reload_script const *script = NULL;
	short index, step = NONE, known;

	if (!vr_reload_sound.used || sound_index == NONE)
		return;
	for (index = 0; index < VR_RELOAD_SOUND_PENDING && !script; index++)
	{
		if (vr_reload_sound.pending[index].sound_index == sound_index)
		{
			vr_reload_sound.pending[index].sound_index = NONE;
			script = &vr_reload_sound.pending[index].script;
			step = vr_reload_sound.pending[index].step;
		}
	}
	if (!script)
		return;
	definition = sound_definition_get(definition_index);
	/* (samples of another kind are heard whole, with the first step alone) */
	if (definition->compression != VR_RELOAD_SOUND_XBOX_ADPCM || !permutation->unknown1)
	{
		if (step > 0)
		{
			*from = 0;
			*to = 1;
		}
		return;
	}
	for (known = 0; known < VR_RELOAD_SOUND_KNOWN; known++)
	{
		if (vr_reload_sound.known[known].permutation == permutation &&
			vr_reload_sound.known[known].definition_index == definition_index &&
			vr_reload_sound.known[known].size == permutation->samples.size &&
			vr_reload_sound.known[known].frames == script->frames && vr_reload_sound.known[known].count == script->count &&
			vr_reload_sound.known[known].from == script->steps[0].from)
		{
			break;
		}
	}
	if (known == VR_RELOAD_SOUND_KNOWN)
	{
		known = vr_reload_sound.next_known;
		vr_reload_sound.next_known = (short)((known + 1) % VR_RELOAD_SOUND_KNOWN);
		vr_reload_sound.known[known].permutation = permutation;
		vr_reload_sound.known[known].definition_index = definition_index;
		vr_reload_sound.known[known].size = permutation->samples.size;
		vr_reload_sound.known[known].frames = script->frames;
		vr_reload_sound.known[known].count = script->count;
		vr_reload_sound.known[known].from = script->steps[0].from;
		vr_reload_sound_cut((void const *)permutation->unknown1, permutation->samples.size,
			(short)(definition->encoding == VR_RELOAD_SOUND_STEREO ? 2 : 1),
			definition->sample_rate == VR_RELOAD_SOUND_22K ? 22050 : 44100, script, vr_reload_sound.known[known].pieces);
	}
	*from = vr_reload_sound.known[known].pieces[step].from;
	/* (none of its own: as good as nothing) */
	*to = MAX(vr_reload_sound.known[known].pieces[step].to, 1);
	platform_log("vr: the reload's sound: step %d, bytes %ld to %ld of %ld", step, *from, *to, permutation->samples.size);
}

#endif
