/*
VR_FINGERS.C

A hand's fingers as its controller feels them.

A Touch controller feels the index finger on its trigger and the thumb on its
stick, each of its buttons and its rest, and, with
XR_FB_touch_controller_proximity, either of them near those (a CV1's too).
Touch Plus and Touch Pro also tell how curled the index finger lies on the
trigger. An Index controller feels the same places and the whole hand closing
(its squeeze). A Vive wand feels its trackpad, a Windows controller its own;
of the trigger these feel the pull alone. The other three fingers are the
squeeze's, a number on all but the last two.

A finger that lies on the trigger of an open hand is felt there: a CV1's
trigger is under it however the hand is held. With the thumb felt off
everything, the grip let go and the trigger not pulled, the hand is open, and
the finger is posed nearly straight with the others.
*/

#ifndef HALO_GLES

#include <string.h>

#include "vr_fingers.h"

/* the index finger's curl: on the trigger, lying along it (as one near it,
and an open hand's), and what drawing it back adds */
#define VR_INDEX_RESTS 0.3f
#define VR_INDEX_ALONG 0.1f
#define VR_INDEX_DRAWN 0.1f
/* the thumb's: near its places, on one, and at rest where it is not felt */
#define VR_THUMB_NEAR 0.2f
#define VR_THUMB_TOUCHES 0.75f
#define VR_THUMB_RESTS 0.4f
/* a grip let go, and a stick pushed by a thumb */
#define VR_GRIP_OPEN 0.05f
#define VR_STICK_PUSHED 0.2f

void vr_fingers_unfelt(
	struct vr_fingers_felt *felt)
{
	int place;

	felt->index_touch = felt->index_near = felt->thumb_near = -1;
	felt->index_curl = felt->index_slide = -1.0f;
	for (place = 0; place < VR_THUMB_PLACES; place++)
		felt->thumb_touch[place] = -1;
}

void vr_fingers_pose(
	struct vr_hand *hand,
	struct vr_fingers_felt const *felt)
{
	int place, places = 0, thumb_felt = felt->thumb_near >= 0, on[VR_THUMB_PLACES];
	int index_on = felt->index_touch > 0 || hand->trigger > 0.0f;
	float rests = VR_INDEX_RESTS;

	/* the thumb (what it presses it is on, felt or not) */
	for (place = 0; place < VR_THUMB_PLACES; place++)
	{
		on[place] = felt->thumb_touch[place] > 0;
		thumb_felt |= felt->thumb_touch[place] >= 0;
	}
	on[VR_THUMB_STICK] |= (hand->buttons & VR_BUTTON_STICK) != 0 ||
		hand->stick[0] * hand->stick[0] + hand->stick[1] * hand->stick[1] > VR_STICK_PUSHED * VR_STICK_PUSHED;
	on[VR_THUMB_LOWER] |= (hand->buttons & VR_BUTTON_LOWER) != 0;
	on[VR_THUMB_UPPER] |= (hand->buttons & VR_BUTTON_UPPER) != 0;
	for (place = 0; place < VR_THUMB_PLACES; place++)
		places += on[place];
	for (place = 0; place < VR_THUMB_PLACES; place++)
		hand->thumb_over[place] = on[place] ? 1.0f / (float)places : 0.0f;
	if (places)
		hand->thumb = VR_THUMB_TOUCHES;
	else if (thumb_felt)
		hand->thumb = felt->thumb_near > 0 ? VR_THUMB_NEAR : 0.0f;
	else
		hand->thumb = VR_THUMB_RESTS + (1.0f - VR_THUMB_RESTS) * hand->squeeze;

	/* the index finger */
	if (!index_on && (felt->index_touch == 0 || felt->index_near == 0))
	{
		hand->index = felt->index_near > 0 ? VR_INDEX_ALONG : 0.0f;
		hand->index_off = felt->index_near > 0 ? 0.5f : 1.0f;
		return;
	}
	hand->index_off = 0.0f;
	if (felt->index_curl >= 0.0f)
	{
		rests = VR_INDEX_ALONG + (VR_INDEX_RESTS - VR_INDEX_ALONG) * felt->index_curl;
		if (felt->index_slide > 0.0f)
			rests += VR_INDEX_DRAWN * felt->index_slide;
	}
	else if (thumb_felt && !places && hand->squeeze < VR_GRIP_OPEN && hand->trigger <= 0.0f)
	{
		rests = VR_INDEX_ALONG;
	}
	hand->index = rests + (1.0f - rests) * hand->trigger;
}

#endif /* !HALO_GLES */
