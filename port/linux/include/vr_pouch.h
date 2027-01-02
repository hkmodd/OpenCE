/*
VR_POUCH.H

The grenades on a headset's player's chest, and the hands that take them
(port/linux/src/vr_pouch.c, called by vr_input.c).
*/

#ifndef VR_POUCH_H
#define VR_POUCH_H

#include "halo_vr.h"

/* the kinds a hand can hold (the game's: fragmentation, plasma) */
#define VR_GRENADE_KINDS 2

/* what holds the grenade in a hand */
enum
{
	VR_GRENADE_NONE = 0,
	/* its button, held (vr_input.c) */
	VR_GRENADE_BUTTON,
	/* its grip, closed on one at the chest or in the other hand */
	VR_GRENADE_GRIP
};

struct vr_pouch_hand
{
	/* the kind the hand holds, or held last, and for how long (seconds) */
	int type;
	float seconds;
	/* its trigger was pulled: let go with no swing, it falls live */
	int live;
	/* this frame the grip that holds it opened */
	int opened;
	/* the grenade left a hand still closed: that grip is for nothing else
	till it opens */
	int spent;
	/* the hand is at the grenades, with one there to take */
	int touching;
	/* the one it holds came from the other hand */
	int passed;
};

/* all zero before the first frame */
struct vr_pouch
{
	struct vr_pouch_hand hand[VR_HAND_COUNT];
	/* how often a hand touched the grenades, and the last that did; how often
	one went to the other hand, and to which; how often one was made live or
	safe again, and by which hand */
	unsigned long touches, passes, triggers;
	int touch_hand, pass_hand, trigger_hand;
};

/* a frame, as vr_input.c knows it */
struct vr_pouch_now
{
	/* the hand could take a grenade: it holds nothing and is at nothing else */
	int free[VR_HAND_COUNT];
	/* the grip as it is and as it just closed, the trigger as just pulled */
	int closed[VR_HAND_COUNT], pressed[VR_HAND_COUNT], pulled[VR_HAND_COUNT];
	/* how fast each hand moves (metres a second) */
	float speed[VR_HAND_COUNT];
	/* the grips are toggled */
	int toggle;
	/* the grenades left of each kind, the ones held among them, and the kind
	chosen */
	int left[VR_GRENADE_KINDS], chosen;
	/* another's rules: the game throws, one at a time and the kind chosen */
	int game;
};

/* the hand's grip is at the grenades: the chest, on the hand's own side */
int vr_pouch_at(struct vr_frame const *frame, int hand);
/* it is turned to them, or across or up: a fist points ahead */
int vr_pouch_turned(struct vr_frame const *frame, int hand);
/* it is raised beside the face, to throw: there its trigger has a grenade */
int vr_pouch_raised(struct vr_frame const *frame, int hand);
/* the kind the hand would take: the one chosen, else the other, of those left
that no hand holds; NONE (-1): none */
int vr_pouch_kind(struct vr_pouch const *pouch, struct vr_pouch_now const *now, int const held[VR_HAND_COUNT]);
/* once a frame, before the grips do anything else: takes, passes and lets go
of grenades by the grips (`held`, by hand, one of VR_GRENADE_*: vr_input's),
and drops from the hands what is no more the player's. A bit a hand whose grip
just took one */
int vr_pouch_update(struct vr_pouch *pouch, struct vr_frame const *frame, struct vr_pouch_now const *now,
	int held[VR_HAND_COUNT], float seconds);

#endif
