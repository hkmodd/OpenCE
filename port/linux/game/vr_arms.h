/*
VR_ARMS.H

The first-person arms in the headset (vr_arms.c).
*/

#ifndef VR_ARMS_H
#define VR_ARMS_H

#include "math/real_math.h"
#include "halo_vr.h"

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
	open to closed, the index pointing to closed, the thumb up to closed; the
	index off the trigger, and the shares of the thumb's places
	(VR_THUMB_STICK and the rest, halo_vr.h) */
	real squeeze, index, thumb, index_off, thumb_over[VR_THUMB_PLACES];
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
	/* the other hand holds a magazine: its nodes from its wrist, closed about
	it (vr_magazine_hold), or NULL */
	real_matrix4x3 const *hold;
	boolean off_holds;
	/* the other arm is not drawn (vr_arms_hide_other: the other hand holds a
	weapon of its own, dual_wield.c): it is left as it is */
	boolean off_hidden;
	/* no weapon in the hand that holds it: that hand is its controller's too */
	boolean main_bare;
	/* ... having let go of the weapon, which the other hand keeps where it
	is: it does not go with that hand */
	boolean weapon_stays;
	/* on the controls of a seat: the arms are drawn whole, however near the
	eyes */
	boolean seated;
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
/* ... and an arm of the hands' own model, the right one or the left
(vr_arms_neutral) */
void vr_arms_hide_hand(real_matrix4x3 *matrices, short count, struct model *hands, boolean left);
/* the hands' model's own pose, the arms ahead from the world's origin, for
hands that hold nothing: how many matrices (0: the model has no such arms) */
short vr_arms_neutral(real_matrix4x3 *matrices, struct model *hands);
/* that model has such arms */
boolean vr_arms_known(struct model *hands);
/* one hand of it alone, the rest too small to see: its wrist there, so
large, turned and its fingers bent as `hand` has them (network_vr_hands.c);
FALSE with no such hand */
boolean vr_arms_hand_alone(real_matrix4x3 *matrices, struct model *hands, boolean left,
	struct vr_arms_hand const *hand, real_point3d const *wrist_place, real size);
/* where the game holds the weapon: the middles of its hand's closed palm and
of the other hand's on it, as those matrices have them before vr_arms_pose
(and before they are mirrored); FALSE with no such arms in the graph */
boolean vr_arms_model_palms(real_matrix4x3 const *matrices, short count, struct animation_graph *graph,
	struct model *hands, real_point3d *weapon, real_point3d *off);
/* the body's forward (the world's, level) this frame, for the head's: it
follows the head once that has turned more than VR_ARMS_BODY_TURN from it
(vr_view.c, once a frame: the arms and the legs face it) */
void vr_arms_body(real_vector3d const *head_forward, real heading, real seconds, float forward[3]);
/* the graph's hand that does not hold the weapon: its wrist (NONE: the graph
has no such arms), which nodes are of it (the wrist and all under it), and
each node's parent, always before it (vr_magazine.c) */
short vr_arms_off_hand(struct animation_graph *graph, struct model *hands, short count, boolean *of_hand,
	short *parents);
/* the graph's hand that holds the weapon: its wrist (NONE: as above), and
each node's parent (vr_melee.c) */
short vr_arms_weapon_hand(struct animation_graph *graph, struct model *hands, short count, short *parents);
/* a hand's forearm as vr_arms_pose left it, the weapon's arm or (`off`) the
other: its axes ahead to the hand and up to the thumb, at the wrist; FALSE
with no such arms (vr_hook_draw.c) */
boolean vr_arms_forearm(real_matrix4x3 const *matrices, short count, struct animation_graph *graph,
	struct model *hands, boolean off, real_matrix4x3 *forearm);
/* the graph's nodes as an animation has them in a frame, from the camera
(vr_magazine.c, vr_melee.c) */
void vr_arms_animated(struct animation *animation, short frame, short const *parents, short count,
	real_matrix4x3 *matrices);
/* ... and as so many of its nodes' orientations have them (vr_rest.c) */
void vr_arms_from_orientations(real_orientation const *orientations, short const *parents, short count,
	real_matrix4x3 *matrices);
char const *vr_arms_graph_node_name(struct animation_graph *graph, short index);
/* each of the graph's nodes' parent, before it (NONE: a root, or not so) */
void vr_arms_graph_parents(struct animation_graph *graph, short count, short *parents);
/* `local`, a matrix from `parent`'s, in the world; and the other way (the
parent's axes square) */
void vr_arms_attach(real_matrix4x3 const *parent, real_matrix4x3 const *local, real_matrix4x3 *out);
void vr_arms_detach(real_matrix4x3 const *parent, real_matrix4x3 const *matrix, real_matrix4x3 *local);
/* the matrix's axes from its forward and an up off it (FALSE: they are
along one another), and its winding: -1 for a mirrored arm's */
boolean vr_arms_set_axes(real_matrix4x3 *matrix, float const forward[3], float const up[3], float winding);
float vr_arms_winding(real_matrix4x3 const *matrix);
/* a new map, a new view: the body faces the head again */
void vr_arms_reset(void);
/* the first-person weapon's other arm (the one not holding the weapon) not
drawn: each hand holds a weapon of its own (dual_wield.c), drawn as its
weapon's arms are (vr_view.c) */
void vr_arms_hide_other(real_matrix4x3 *matrices, short count, struct animation_graph *graph, struct model *hands);

#endif
