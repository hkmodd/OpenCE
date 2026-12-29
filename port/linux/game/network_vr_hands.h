/*
NETWORK_VR_HANDS.H

The other headsets' players' fingers (network_vr_hands.c).
*/

#ifndef NETWORK_VR_HANDS_H
#define NETWORK_VR_HANDS_H

#include "cseries.h"
#include "math/real_math.h"

struct model;
struct network_vr_pose;
struct render_lighting;
struct render_model_effect;

/* a hand's fingers, as vr_arms.h has them: 0 to 1, open to closed, the
index's pointing to closed and the thumb's up to closed; the place the thumb
is on (VR_THUMB_STICK and the rest, NONE: none). Those of a hand that holds no
weapon (`free`) alone are drawn */
struct network_vr_fingers
{
	boolean free;
	real squeeze, index, index_off, thumb;
	short thumb_place;
};

/* the thumb's places, as many as VR_THUMB_PLACES */
#define NETWORK_VR_THUMB_PLACES 4

/* on the wire: a hand's in 16 bits (the squeeze and the index 4 each, the
index off the trigger 2, the thumb 2, its place 3: 0 for none, and whether
the hand is free) */
word network_vr_fingers_pack(struct network_vr_fingers const *fingers);
/* FALSE for a word no machine writes */
boolean network_vr_fingers_unpack(word packed, struct network_vr_fingers *fingers);

#ifndef HALO_GLES
/* another headset's player's hand is drawn with its fingers, by the
first-person hands' model, in the stead of its body's own (a fist with no
bones); near enough to be told apart from it */
boolean network_vr_hand_shown(struct network_vr_pose const *pose, short side, real_point3d const *place);
/* (render_objects.c, the unit's body drawn) those hands */
void network_vr_hands_render(long unit_index, struct render_lighting const *lighting,
	struct render_model_effect const *effect);
#else
#define network_vr_hand_shown(pose, side, place) ((void)(place), FALSE)
#define network_vr_hands_render(unit_index, lighting, effect) ((void)0)
#endif

#endif
