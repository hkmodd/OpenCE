/*
VR_SHIELD_FELT.H

The shield felt in both hands (vr.shield_felt; port/linux/src/vr_shield_felt.c,
called by vr_view.c): it breaks, it is down, it comes back, it is whole.
*/

#ifndef __VR_SHIELD_FELT_H
#define __VR_SHIELD_FELT_H

struct vr_shield_felt
{
	/* whose it is, and how much of it there was (0: none; 1: whole; to 3, the
	overshield's) */
	long unit_index;
	float shield;
	/* it was down, or less than whole, since it was whole */
	int broken, less;
	/* since it last rose, and to the next pulse (seconds) */
	float still, next;
};

/* what the hands feel of it now */
struct vr_shield_pulse
{
	float amplitude, seconds;
	int low;
};

/* no unit's yet */
void vr_shield_felt_reset(struct vr_shield_felt *felt);
/* once a frame: the unit's shield (none of it to feel: `unit_index` -1), and
the seconds since the last frame; TRUE with a pulse for both hands */
int vr_shield_felt_update(struct vr_shield_felt *felt, long unit_index, float shield, float seconds,
	struct vr_shield_pulse *pulse);

#endif
