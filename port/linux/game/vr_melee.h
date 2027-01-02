/*
VR_MELEE.H

What a headset's player's hands touch, and which way each weapon strikes
(vr_melee.c).
*/

#ifndef VR_MELEE_H
#define VR_MELEE_H

#include "math/real_math.h"
#include "vr_input.h"

struct animation;
struct animation_graph;
struct model;

/* a hand and what it holds, in the world */
struct vr_melee_hand
{
	/* the hand's grip */
	real_point3d grip;
	/* it holds a weapon: the barrel's end, and where the barrel points */
	boolean armed;
	real_point3d muzzle;
	real_vector3d barrel;
	/* an empty fist's: how it goes (metres a second) */
	real_vector3d thrust;
};

/* what a hand touches (VR_TOUCH_NONE, the rest unset, _ANY or _FOE) */
struct vr_melee_touch
{
	short kind;
	/* the object (NONE: a surface that breaks), and the place touched: in
	the world as it was, and from the object's origin */
	long object_index;
	real_point3d point;
	real_vector3d place;
	/* where along the weapon it is touched (metres from the grip, toward the
	muzzle) */
	real along;
};

/* what the unit's hand touches, or its weapon, seen from its `eyes`, that
a blow from its body's `head` lands on (`metre`: world units) */
void vr_melee_touch(long unit_index, real_point3d const *eyes, real_point3d const *head,
	struct vr_melee_hand const *hand, real metre, struct vr_melee_touch *touch);
/* the place touched, now: the object may have moved since (gone: where it
was) */
void vr_melee_place(struct vr_melee_touch const *touch, real_point3d *point);
/* the way the weapon of the main hand (`other` 0) or of the other (1)
strikes in its melee's animation (NULL, or with no such arm: ahead), from
the head: LOCAL's axes, as if the head faced along them; `left`: a left
hand's, mirrored */
void vr_melee_way(short other, struct animation_graph *graph, struct model *hands, struct animation *melee,
	boolean left, float way[3]);
/* a new map, a new view */
void vr_melee_reset(void);

#endif
