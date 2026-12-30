/*
VR_SHIELD_FELT.C

A headset's player looks where they aim, not at the shield's bar, and hears
its alarm among all the rest. So the armour tells the hands: one long low blow
as the shield breaks; while it is down a faint beat, as slow as a calm
heart's; as it comes back a shiver that grows with it; and one tick when it is
whole. The overshield shivers on, stronger, to its own tick.

All of it is weaker than a shot or a hit, but for the break: the strongest of
what a hand is asked to feel is what plays (vr_haptic_mix_next).
*/

#include "vr_shield_felt.h"

#ifndef HALO_GLES

#include <string.h>

/* the break */
#define VR_SHIELD_BREAKS 0.9f
#define VR_SHIELD_BREAKS_SECONDS 0.22f
/* down: a beat this often, the first a while after the break (seconds) */
#define VR_SHIELD_BEAT 0.15f
#define VR_SHIELD_BEAT_SECONDS 0.05f
#define VR_SHIELD_BEAT_APART 1.0f
/* coming back: a shiver, from the first of it to the whole, and to the whole
overshield */
#define VR_SHIELD_SHIVER_LEAST 0.06f
#define VR_SHIELD_SHIVER_WHOLE 0.22f
#define VR_SHIELD_SHIVER_MOST 0.40f
#define VR_SHIELD_SHIVER_SECONDS 0.03f
#define VR_SHIELD_SHIVER_APART 0.10f
/* whole */
#define VR_SHIELD_TICK 0.5f
#define VR_SHIELD_TICK_SECONDS 0.03f
/* it no longer rises when it has not for this long (seconds: the game's
ticks are fewer than the headset's frames) */
#define VR_SHIELD_STILL 0.12f
/* less than this is no rise */
#define VR_SHIELD_RISES 0.0005f
#define VR_SHIELD_OVER 3.0f

void vr_shield_felt_reset(struct vr_shield_felt *felt)
{
	memset(felt, 0, sizeof(*felt));
	felt->unit_index = -1;
	felt->still = VR_SHIELD_STILL;
}

static int vr_shield_pulse(struct vr_shield_pulse *pulse, float amplitude, float seconds, int low)
{
	pulse->amplitude = amplitude;
	pulse->seconds = seconds;
	pulse->low = low;
	return 1;
}

int vr_shield_felt_update(struct vr_shield_felt *felt, long unit_index, float shield, float seconds,
	struct vr_shield_pulse *pulse)
{
	float was = felt->shield;

	if (unit_index != felt->unit_index)
	{
		/* (another's, or one just seen: as it is, with nothing to tell) */
		vr_shield_felt_reset(felt);
		felt->unit_index = unit_index;
		felt->shield = shield;
		return 0;
	}
	if (unit_index == -1)
		return 0;
	felt->shield = shield;
	felt->next -= seconds;
	felt->still = shield > was + VR_SHIELD_RISES ? 0.0f : felt->still + seconds;
	if (was > 0.0f && !(shield > 0.0f))
	{
		felt->broken = felt->less = 1;
		felt->next = VR_SHIELD_BEAT_APART;
		return vr_shield_pulse(pulse, VR_SHIELD_BREAKS, VR_SHIELD_BREAKS_SECONDS, 1);
	}
	if (shield < was)
	{
		/* (hit: the hit is felt; the overshield's own ebb is not) */
		if (shield < 1.0f)
			felt->less = 1;
		return 0;
	}
	if (shield > was && ((was < 1.0f && shield >= 1.0f && felt->less) || (was < VR_SHIELD_OVER && shield >= VR_SHIELD_OVER)))
	{
		felt->broken = felt->less = 0;
		felt->still = VR_SHIELD_STILL;
		return vr_shield_pulse(pulse, VR_SHIELD_TICK, VR_SHIELD_TICK_SECONDS, 0);
	}
	if (felt->still < VR_SHIELD_STILL && shield < VR_SHIELD_OVER)
	{
		/* (the first shiver at once, whatever beat was to come) */
		felt->broken = 0;
		if (felt->next > VR_SHIELD_SHIVER_APART)
			felt->next = 0.0f;
		if (felt->next > 0.0f)
			return 0;
		felt->next = VR_SHIELD_SHIVER_APART;
		return vr_shield_pulse(pulse, shield <= 1.0f ?
			VR_SHIELD_SHIVER_LEAST + (VR_SHIELD_SHIVER_WHOLE - VR_SHIELD_SHIVER_LEAST) * shield :
			VR_SHIELD_SHIVER_WHOLE + (VR_SHIELD_SHIVER_MOST - VR_SHIELD_SHIVER_WHOLE) * (shield - 1.0f) /
				(VR_SHIELD_OVER - 1.0f), VR_SHIELD_SHIVER_SECONDS, 0);
	}
	if (felt->broken && felt->next <= 0.0f)
	{
		felt->next = VR_SHIELD_BEAT_APART;
		return vr_shield_pulse(pulse, VR_SHIELD_BEAT, VR_SHIELD_BEAT_SECONDS, 1);
	}
	return 0;
}

#endif
