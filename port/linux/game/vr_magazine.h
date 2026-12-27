/*
VR_MAGAZINE.H

The magazine in the free hand, and the weapon as it is reloaded by hand
(vr_magazine.c).
*/

#ifndef VR_MAGAZINE_H
#define VR_MAGAZINE_H

#include "math/real_math.h"

struct animation;
struct animation_graph;
struct model;

/* the weapon in hand this frame, for vr_magazine_weapon */
struct vr_magazine_frame
{
	/* the weapon (an object's index), its first-person animations, and the
	hands' model */
	long weapon_index;
	struct animation_graph *graph;
	struct model *hands;
	/* its reloads, empty and not (NULL: it has none) */
	struct animation *animations[2];
	/* the camera it was posed from */
	real_matrix4x3 camera;
	/* it is loaded a round at a time (the shotgun): the hand has a round */
	boolean one_round;
	/* it is idle; the game reloads it */
	boolean idle, reloading;
	/* the free hand holds a magazine, and how many it has brought to a
	weapon so far (vr_input.c) */
	boolean held;
	unsigned long reloads;
	/* since the last frame */
	real seconds;
};

/* the weapon's node matrices as the game posed them, before the arms are
posed (and mirrored): while it is reloaded by hand, as it rests in the hand */
void vr_magazine_weapon(real_matrix4x3 *matrices, short count, struct vr_magazine_frame const *frame);
/* the weapon is reloaded by hand: the free hand stays the player's */
boolean vr_magazine_by_hand(void);
/* the free hand's nodes from its wrist (as many as the graph's, the others'
not set), closed about the weapon's magazine; NULL if its animations show no
such hold */
real_matrix4x3 const *vr_magazine_hold(void);
/* the arms posed: the magazine in the free hand and not in the weapon, or on
its way from the one into the other */
void vr_magazine_place(real_matrix4x3 *matrices, short count);
/* the weapon's nodes with nothing of it but the magazine in the free hand,
to be drawn too; NULL with none there */
real_matrix4x3 const *vr_magazine_drawn(void);
/* no weapon in hand this frame */
void vr_magazine_none(void);
/* a new map, a new view */
void vr_magazine_reset(void);

#endif
