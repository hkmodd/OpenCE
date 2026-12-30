/*
VR_WRIST.C

When a headset's player looks at their wrist (vr.wrist): the palm of
the left hand turned to the eyes, near, and the gaze on it, for a moment, as
one who reads the time. An arm that swings past is none of that, and one that
is read may turn some way before the display goes.
*/

#include "vr_wrist.h"

#ifndef HALO_GLES

#include <time.h>

/* the palm to the eyes and the gaze to it, to come on and to stay (cosines) */
#define VR_WRIST_TURNED 0.72f
#define VR_WRIST_TURNED_STAYS 0.45f
#define VR_WRIST_GAZE 0.86f
#define VR_WRIST_GAZE_STAYS 0.72f
/* no further than this (metres) */
#define VR_WRIST_FAR 0.75f
/* so long before it comes on; how long it takes to come, and to go */
#define VR_WRIST_WAITS 0.12f
#define VR_WRIST_COMES 0.22f
#define VR_WRIST_GOES 0.15f

int vr_wrist_update(struct vr_wrist *wrist, const struct vr_wrist_now *now, float seconds)
{
	int was = wrist->looked;
	int at = now->on && now->distance < VR_WRIST_FAR &&
		now->turned > (was ? VR_WRIST_TURNED_STAYS : VR_WRIST_TURNED) &&
		now->gaze > (was ? VR_WRIST_GAZE_STAYS : VR_WRIST_GAZE);

	wrist->held = at ? wrist->held + seconds : 0.0f;
	wrist->looked = at && (was || wrist->held >= VR_WRIST_WAITS);
	wrist->lit += wrist->looked ? seconds / VR_WRIST_COMES : -seconds / VR_WRIST_GOES;
	wrist->lit = !now->on || wrist->lit < 0.0f ? 0.0f : wrist->lit > 1.0f ? 1.0f : wrist->lit;
	return wrist->looked && !was;
}

void vr_wrist_clock(int clock[2])
{
	time_t now = time(NULL);
	struct tm local;

	clock[0] = clock[1] = 0;
#ifdef _WIN32
	if (localtime_s(&local, &now))
		return;
#else
	if (!localtime_r(&now, &local))
		return;
#endif
	clock[0] = local.tm_hour;
	clock[1] = local.tm_min;
}

#endif
