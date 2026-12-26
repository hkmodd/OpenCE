/*
VR_ARMS.H

The first-person arms in the headset (vr_arms.c).
*/

#ifndef VR_ARMS_H
#define VR_ARMS_H

#include "math/real_math.h"

struct animation_graph;
struct model;

/* a hand of the player's this frame (world space) */
struct vr_arms_hand
{
	boolean valid;
	/* its controller's grip (OpenXR's grip pose): the middle of the closed
	palm, `forward` along the handle from the little finger to the thumb, `up`
	back over the hand, toward the wrist */
	real_point3d grip;
	real_vector3d forward, up;
	/* the fingers, 0 to 1: the grip's (the middle finger to the little one)
	open to closed, the index pointing to closed, the thumb up to closed */
	real squeeze, index, thumb;
};

/* what the arms are posed to this frame: the world's places and axes */
struct vr_arms_pose
{
	/* the head between the eyes */
	real_point3d head;
	real_vector3d head_forward, head_up;
	/* the body's forward (the world's, level: vr_arms_body) */
	real_vector3d body_forward;
	/* the weapon is in the player's left hand: the model's arms are
	mirrored, its right arm the left */
	boolean main_left;
	/* the hand that holds the weapon (the model's right arm), and the other */
	struct vr_arms_hand main, off;
	/* the other hand belongs on the weapon: held there with both hands, or
	while it is reloaded */
	boolean off_on_weapon;
	/* the other hand cups a pistol held with both hands: at the weapon's
	hand, beside it, not at its controller */
	boolean off_supports;
	/* the other arm is not drawn (vr_arms_hide_other: the other hand holds a
	weapon of its own, dual_wield.c): it is left as it is */
	boolean off_hidden;
	/* no weapon in the hand that holds it: that hand is its controller's too */
	boolean main_bare;
	/* since the last frame */
	real seconds;
};

/* the first-person weapon's node matrices (world space, posed by the game
from the weapon's camera): each arm from its shoulder, the weapon's hand
where the game holds the weapon, a free hand at its controller. `hands` is
the hands' model, whose own pose a free hand has; with no `graph` the
matrices are that model's nodes' (vr_arms_neutral) */
void vr_arms_pose(real_matrix4x3 *matrices, short count, struct animation_graph *graph, struct model *hands,
	struct vr_arms_pose const *pose);
/* the hands' model's own pose, the arms ahead from the world's origin, for
hands that hold nothing: how many matrices (0: the model has no such arms) */
short vr_arms_neutral(real_matrix4x3 *matrices, struct model *hands);
/* where the game holds the weapon: the middle of its hand's closed palm, as
those matrices have it before vr_arms_pose (and before they are mirrored);
FALSE with no such arm in the graph */
boolean vr_arms_weapon_palm(real_matrix4x3 const *matrices, short count, struct animation_graph *graph,
	struct model *hands, real_point3d *position);
/* the body's forward (the world's, level) this frame, for the head's: it
follows the head once that has turned more than VR_ARMS_BODY_TURN from it
(vr_view.c, once a frame: the arms and the legs face it) */
void vr_arms_body(real_vector3d const *head_forward, real heading, real seconds, float forward[3]);
/* a new map, a new view: the body faces the head again */
void vr_arms_reset(void);
/* the first-person weapon's other arm (the one not holding the weapon) not
drawn: each hand holds a weapon of its own (dual_wield.c), drawn as its
weapon's arms are (vr_view.c) */
void vr_arms_hide_other(real_matrix4x3 *matrices, short count, struct animation_graph *graph, struct model *hands);

#endif
