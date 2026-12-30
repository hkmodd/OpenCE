#ifndef VR_BODY_H
#define VR_BODY_H
#include "cseries.h"
#include "math/real_math.h"
/* a headset's player's body posed from the head and the hands (vr_body.c) */

#define VR_BODY_NODES 64

enum
{
	_vr_body_left,
	_vr_body_right,
	NUMBER_OF_VR_BODY_SIDES
};

/* a limb's three bones, each under the one before */
enum
{
	_vr_body_upper,
	_vr_body_lower,
	_vr_body_end,
	NUMBER_OF_VR_BODY_BONES
};

/* a model's bones (NONE: none), its nodes' parents and where its own pose has
each, standing at the origin and facing along +x */
struct vr_body_model
{
	long model_index;
	short node_count;
	boolean valid;
	short head;
	short neck;
	short pelvis;
	short spine;
	/* the node the neck hangs from: the chest */
	short chest;
	short clavicles[NUMBER_OF_VR_BODY_SIDES];
	short arms[NUMBER_OF_VR_BODY_SIDES][NUMBER_OF_VR_BODY_BONES];
	short legs[NUMBER_OF_VR_BODY_SIDES][NUMBER_OF_VR_BODY_BONES];
	short parents[VR_BODY_NODES];
	real_matrix4x3 rest[VR_BODY_NODES];
	/* what each hand holds, from the hand (the model's "left hand" and "right
	hand" markers): a weapon's grip, its barrel along the forward */
	real_matrix4x3 palms[NUMBER_OF_VR_BODY_SIDES];
};

/* the player this frame (the world's) */
struct vr_body_target
{
	/* the eyes, and the head's axes */
	real_point3d eyes;
	real_vector3d head_forward, head_up;
	/* the neck's base, in the stead of the one under the eyes */
	boolean neck_given;
	real_point3d neck;
	/* the way the body faces and the way its hips and legs do (level, of
	length 1), and how far the pose's legs are turned about the body's place to
	face there (radians) */
	real_vector3d forward;
	real_vector3d legs_forward;
	real legs_turn;
	/* the way the body goes (level, of length 1), and how much shorter than
	the pose's its steps are along it, and lower (0: as they are, 1: none) */
	real_vector3d step_way;
	real step_less;
	/* how far each foot is held from where its step has it (vr_feet.c) */
	real_vector3d foot_shift[NUMBER_OF_VR_BODY_SIDES];
	/* astride something (vr_board.c), in the stead of the pose's: where the hips
	and each foot are, and which way each knee is */
	boolean astride;
	real_point3d hips;
	real_point3d feet[NUMBER_OF_VR_BODY_SIDES];
	real_vector3d knees[NUMBER_OF_VR_BODY_SIDES];
	/* the body's place, on the ground, and how large it is (of the model) */
	real_point3d origin;
	real size;
	/* each hand: where it holds, and along what (a weapon's barrel) and which
	way up */
	boolean hands[NUMBER_OF_VR_BODY_SIDES];
	real_point3d grips[NUMBER_OF_VR_BODY_SIDES];
	real_vector3d grip_forwards[NUMBER_OF_VR_BODY_SIDES];
	real_vector3d grip_ups[NUMBER_OF_VR_BODY_SIDES];
};

/* the bones of a model, found once; NULL for a model without a person's */
struct vr_body_model const *vr_body_model_get(long model_index, short node_count);
/* a new map: the models found forgotten */
void vr_body_reset(void);
/* the body as the game poses it (`game`, the world's) posed as the player is,
into `nodes`; FALSE (nodes untouched) if the target has no way to be posed */
boolean vr_body_pose(struct vr_body_model const *model, struct vr_body_target const *target,
	real_matrix4x3 const *game, real_matrix4x3 *nodes);
/* where the pose's step has each foot's heel and ball, without the feet's
shift (vr_feet.c) */
void vr_body_soles(struct vr_body_model const *model, struct vr_body_target const *target,
	real_matrix4x3 const *game, real_point3d soles[NUMBER_OF_VR_BODY_SIDES][2]);
/* where a hand of a posed body holds */
void vr_body_palm(struct vr_body_model const *model, short side, real_matrix4x3 const *nodes, real_matrix4x3 *palm);
/* how far a pose's hips are from square to the way it faces (radians, to the
left): a stance's; 0 for none, or further than a stance */
real vr_body_stance(struct vr_body_model const *model, real_matrix4x3 const *nodes, real_vector3d const *facing);
/* an angle within half a turn */
real vr_body_angle(real angle);
#endif
