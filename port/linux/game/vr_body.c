/*
VR_BODY.C

A headset's player's body, posed from the player's: the head where the
headset is and turned as it is, both hands where the controllers are, holding
what they hold as it points, the back leaning and the knees bent as the head's
place asks, the feet where the game's animation puts them. The player's own
body, which casts their shadow, is drawn so (vr_view.c gives this frame's head
and hands), and so are the other headsets' players' (network_vr_body.c, from
the poses they send). Only the drawing changes.

The game knows where one hand aims and how the legs go; the rest is the
player's, so only the hips, the legs and their gait are taken from the game's
pose, and the back, the head and the arms are the model's own at rest, put
where they are:

- The head goes under the eyes (VR_BODY_EYES_*), with the headset's axes.
- The neck is at the head's base, the back straight between it and the hips,
  the chest facing the way the body faces.
- The hips are the pose's, moved as a person's are: half as far to a side as
  the neck, and, as the neck comes down, back (VR_BODY_SQUAT_BACK) and down
  until the back reaches from them to it. So a nod bends nothing, a bow bends
  the back at the hips, a crouch the knees.
- Each foot stays where the pose has it, its knee bent the way the pose bends
  it; a leg too short for it (a hop, on tiptoe) takes its foot up.
- Each arm reaches from its shoulder, which gives a little
  (VR_BODY_SHOULDER_GIVE), to its wrist, the elbow bent down, out and back;
  half of the wrist's turn about the forearm is the forearm's. A hand beyond
  the arm's reach is reached for. A hand that is not known hangs.
- Any other node (a toe, a finger) keeps its place on the one it hangs from.

The bones are named as the game's characters name them ("bip01 l upperarm");
a model without all of them has no such pose.
*/
#include "cseries.h"
#include "math/real_math.h"
#include "models/model_definitions.h"
#include "vr_body.h"
#include <math.h>
#include <string.h>

/* ---------- constants */

/* the models whose bones are kept */
#define VR_BODY_MODELS 4
/* the head's node from the eyes, down and back along the head's axes (world
units: 11 and 8 cm) */
#define VR_BODY_EYES_DOWN 0.036f
#define VR_BODY_EYES_BACK 0.026f
/* the hips' part of the neck's way to a side; how far back they go as the neck
comes down (of how far), and at most (world units: 33 cm) */
#define VR_BODY_HIPS_SHARE 0.5f
#define VR_BODY_SQUAT_BACK 0.6f
#define VR_BODY_SQUAT_MOST 0.11f
/* ... past this much, which is a nod's (3 cm) */
#define VR_BODY_SQUAT_FROM 0.01f
/* the lowest the hips are over the body's place (world units: 30 cm), and the
furthest the back leans (of its length, level) */
#define VR_BODY_HIPS_LEAST 0.1f
#define VR_BODY_LEAN_MOST 0.95f
/* a limb straight: of its bones' lengths */
#define VR_BODY_STRAIGHT 0.998f
/* the furthest a shoulder goes after its hand (world units: 9 cm) */
#define VR_BODY_SHOULDER_GIVE 0.03f
/* a hand that is not known, from its shoulder: down, ahead and out (world
units) */
#define VR_BODY_HANG_DOWN 0.21f
#define VR_BODY_HANG_AHEAD 0.03f
#define VR_BODY_HANG_OUT 0.02f
/* the forearm's part of the wrist's turn, and the most of that turn (radians)
*/
#define VR_BODY_TWIST_SHARE 0.5f
#define VR_BODY_TWIST_MOST 2.6f
/* the ball of a foot from its ankle, along the foot's axes: down and ahead (the
model's "left foot" and "right foot" markers; world units) */
#define VR_BODY_BALL_DOWN 0.065f
#define VR_BODY_BALL_AHEAD 0.054f
/* ... and the heel, behind it */
#define VR_BODY_HEEL_BEHIND 0.03f
/* a stance is this far from square at most (radians) */
#define VR_BODY_STANCE_MOST 1.0f

/* ---------- globals */

static struct vr_body_model vr_body_models[VR_BODY_MODELS];
static short vr_body_model_count = 0;
static short vr_body_model_next = 0;

/* ---------- the bones */

/* whether a node's name has part in it, whatever its case */
static boolean vr_body_name_has(
	char const *name,
	char const *part)
{
	char lower[TAG_STRING_LENGTH + 1];
	short index;

	for (index = 0; index < TAG_STRING_LENGTH && name[index]; index++)
		lower[index] = (char)(name[index] >= 'A' && name[index] <= 'Z' ? name[index] - 'A' + 'a' : name[index]);
	lower[index] = 0;
	return strstr(lower, part) != NULL;
}

static short vr_body_find(
	struct model const *model,
	short node_count,
	char const *part)
{
	short index;

	for (index = 0; index < node_count; index++)
	{
		if (vr_body_name_has(TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node)->name, part))
			return index;
	}
	return NONE;
}

/* what a hand holds, from the hand: its marker's place and axes; without one,
a little along the hand (world units) */
static void vr_body_find_palm(
	struct model const *model,
	short hand,
	char const *name,
	real_matrix4x3 *palm)
{
	long index, instance_index;

	matrix4x3_identity(palm);
	palm->position.x = 0.045f;
	for (index = 0; index < model->markers.count; index++)
	{
		struct model_marker const *marker = TAG_BLOCK_GET_ELEMENT(&model->markers, index, struct model_marker);

		if (!vr_body_name_has(marker->name, name))
			continue;
		for (instance_index = 0; instance_index < marker->instances.count; instance_index++)
		{
			struct model_marker_instance const *instance =
				TAG_BLOCK_GET_ELEMENT(&marker->instances, instance_index, struct model_marker_instance);

			if (instance->node_index == hand)
			{
				matrix4x3_from_point_and_quaternion(palm, &instance->translation, &instance->rotation);
				return;
			}
		}
	}
}

static boolean vr_body_find_bones(
	struct vr_body_model *bones,
	struct model const *model)
{
	static char const *const arms[NUMBER_OF_VR_BODY_SIDES][NUMBER_OF_VR_BODY_BONES] = {
		{ " l upperarm", " l forearm", " l hand" }, { " r upperarm", " r forearm", " r hand" } };
	static char const *const legs[NUMBER_OF_VR_BODY_SIDES][NUMBER_OF_VR_BODY_BONES] = {
		{ " l thigh", " l calf", " l foot" }, { " r thigh", " r calf", " r foot" } };
	static char const *const clavicles[NUMBER_OF_VR_BODY_SIDES] = { " l clavicle", " r clavicle" };
	static char const *const hands[NUMBER_OF_VR_BODY_SIDES] = { "left hand", "right hand" };
	short index, side, bone;

	if (!model || model->nodes.count < bones->node_count || bones->node_count <= 0 || bones->node_count > VR_BODY_NODES)
		return FALSE;
	for (index = 0; index < bones->node_count; index++)
	{
		struct model_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, index, struct model_node);
		real_orientation orientation;

		/* (a parent before its nodes: a pose is made down the model in order) */
		bones->parents[index] = node->parent_node_index;
		if (node->parent_node_index >= index || node->parent_node_index < NONE)
			return FALSE;
		orientation.rotation = node->default_rotation;
		orientation.translation = node->default_translation;
		orientation.scale = 1.0f;
		matrix4x3_from_orientation(&bones->rest[index], &orientation);
		if (node->parent_node_index != NONE)
		{
			real_matrix4x3 local = bones->rest[index];

			matrix4x3_multiply(&bones->rest[node->parent_node_index], &local, &bones->rest[index]);
		}
	}
	bones->head = vr_body_find(model, bones->node_count, " head");
	bones->neck = vr_body_find(model, bones->node_count, " neck");
	bones->pelvis = vr_body_find(model, bones->node_count, " pelvis");
	bones->spine = vr_body_find(model, bones->node_count, " spine");
	if (bones->head == NONE || bones->neck == NONE || bones->pelvis == NONE || bones->spine == NONE ||
		bones->parents[bones->neck] == NONE || bones->parents[bones->neck] <= bones->pelvis)
	{
		return FALSE;
	}
	bones->chest = bones->parents[bones->neck];
	for (side = 0; side < NUMBER_OF_VR_BODY_SIDES; side++)
	{
		for (bone = 0; bone < NUMBER_OF_VR_BODY_BONES; bone++)
		{
			bones->arms[side][bone] = vr_body_find(model, bones->node_count, arms[side][bone]);
			bones->legs[side][bone] = vr_body_find(model, bones->node_count, legs[side][bone]);
			/* (each the one before's child: a limb, not three names) */
			if (bones->arms[side][bone] == NONE || bones->legs[side][bone] == NONE ||
				(bone > 0 && (bones->parents[bones->arms[side][bone]] != bones->arms[side][bone - 1] ||
				bones->parents[bones->legs[side][bone]] != bones->legs[side][bone - 1])))
			{
				return FALSE;
			}
		}
		bones->clavicles[side] = vr_body_find(model, bones->node_count, clavicles[side]);
		if (bones->clavicles[side] == NONE)
			return FALSE;
		vr_body_find_palm(model, bones->arms[side][_vr_body_end], hands[side], &bones->palms[side]);
	}
	return TRUE;
}

struct vr_body_model const *vr_body_model_get(
	long model_index,
	short node_count)
{
	struct vr_body_model *bones;
	short index;

	if (model_index == NONE)
		return NULL;
	for (index = 0; index < vr_body_model_count; index++)
	{
		bones = &vr_body_models[index];
		if (bones->model_index == model_index && bones->node_count == node_count)
			return bones->valid ? bones : NULL;
	}
	bones = &vr_body_models[vr_body_model_next];
	vr_body_model_next = (short)((vr_body_model_next + 1) % VR_BODY_MODELS);
	if (vr_body_model_count < VR_BODY_MODELS)
		vr_body_model_count++;
	bones->model_index = model_index;
	bones->node_count = node_count;
	bones->valid = vr_body_find_bones(bones, model_definition_get(model_index));
	return bones->valid ? bones : NULL;
}

void vr_body_reset(
	void)
{
	vr_body_model_count = vr_body_model_next = 0;
}

/* ---------- turns */

real vr_body_angle(
	real angle)
{
	return (real)atan2(sin(angle), cos(angle));
}

/* the axes with a forward, and an up as near as may be to the one given: FALSE
for none (one along the other) */
static boolean vr_body_axes(
	real_vector3d const *forward,
	real_vector3d const *up,
	real_matrix4x3 *axes)
{
	axes->scale = 1.0f;
	axes->position.x = axes->position.y = axes->position.z = 0.0f;
	axes->forward = *forward;
	if (normalize3d(&axes->forward) <= 0.0f)
		return FALSE;
	cross_product3d(up, &axes->forward, &axes->left);
	if (normalize3d(&axes->left) <= 0.0f)
		return FALSE;
	cross_product3d(&axes->forward, &axes->left, &axes->up);
	return TRUE;
}

/* a vector turned as from some axes to others */
static void vr_body_carry(
	real_matrix4x3 const *from,
	real_matrix4x3 const *to,
	real_vector3d const *vector,
	real_vector3d *result)
{
	real forward = dot_product3d(vector, &from->forward);
	real left = dot_product3d(vector, &from->left);
	real up = dot_product3d(vector, &from->up);

	result->i = to->forward.i * forward + to->left.i * left + to->up.i * up;
	result->j = to->forward.j * forward + to->left.j * left + to->up.j * up;
	result->k = to->forward.k * forward + to->left.k * left + to->up.k * up;
}

/* a node's axes turned so, its place kept */
static void vr_body_carry_node(
	real_matrix4x3 const *from,
	real_matrix4x3 const *to,
	real_matrix4x3 const *node,
	real_matrix4x3 *result)
{
	real_vector3d forward, left, up;

	vr_body_carry(from, to, &node->forward, &forward);
	vr_body_carry(from, to, &node->left, &left);
	vr_body_carry(from, to, &node->up, &up);
	result->forward = forward;
	result->left = left;
	result->up = up;
	result->scale = node->scale;
}

/* a point moved as from one to another, turned as from some axes to others */
static void vr_body_carry_point(
	real_matrix4x3 const *from,
	real_matrix4x3 const *to,
	real_point3d const *about,
	real_point3d const *about_now,
	real_point3d const *point,
	real_point3d *result)
{
	real_vector3d offset, turned;

	vector_from_points3d(about, point, &offset);
	vr_body_carry(from, to, &offset, &turned);
	result->x = about_now->x + turned.i;
	result->y = about_now->y + turned.j;
	result->z = about_now->z + turned.k;
}

/* the least turn that takes one way to another (of length 1), as axes to turn
from and to: none for the same way, or the opposite */
static void vr_body_least_turn(
	real_vector3d const *from_way,
	real_vector3d const *to_way,
	real_matrix4x3 *from,
	real_matrix4x3 *to)
{
	real_vector3d axis;

	cross_product3d(from_way, to_way, &axis);
	if (normalize3d(&axis) <= 0.0f || !vr_body_axes(from_way, &axis, from) || !vr_body_axes(to_way, &axis, to))
	{
		matrix4x3_identity(from);
		matrix4x3_identity(to);
	}
}

/* ---------- limbs */

/* a limb of the model's own bones from `root` to `end` (moved within its
reach), bent toward `pole` (which its bones' own bend at rest is as): its two
bones' nodes */
static boolean vr_body_limb(
	struct vr_body_model const *model,
	short const *bones,
	real_point3d const *root,
	real_vector3d const *pole,
	real_point3d *end,
	real_matrix4x3 *nodes)
{
	real_point3d const *rest_root = &model->rest[bones[_vr_body_upper]].position;
	real_point3d const *rest_middle = &model->rest[bones[_vr_body_lower]].position;
	real_point3d const *rest_end = &model->rest[bones[_vr_body_end]].position;
	real_vector3d rest_upper, rest_lower, rest_hinge, reach, bend, hinge, way;
	real_matrix4x3 from, to;
	real_point3d middle;
	real upper, lower, distance, along, height;

	vector_from_points3d(rest_root, rest_middle, &rest_upper);
	vector_from_points3d(rest_middle, rest_end, &rest_lower);
	cross_product3d(&rest_upper, &rest_lower, &rest_hinge);
	upper = normalize3d(&rest_upper);
	lower = normalize3d(&rest_lower);
	vector_from_points3d(root, end, &reach);
	distance = normalize3d(&reach);
	if (upper <= 0.0f || lower <= 0.0f || distance <= 0.0f || normalize3d(&rest_hinge) <= 0.0f)
		return FALSE;
	/* (an end beyond its reach reached for, one nearer than its bones fold
	to as near as they do) */
	distance = PIN(distance, (real)fabs(upper - lower) + 0.01f, (upper + lower) * VR_BODY_STRAIGHT);
	point_from_line3d(root, &reach, distance, end);
	along = dot_product3d(pole, &reach);
	bend.i = pole->i - reach.i * along;
	bend.j = pole->j - reach.j * along;
	bend.k = pole->k - reach.k * along;
	if (normalize3d(&bend) <= 0.0f)
		perpendicular3d(&reach, &bend), normalize3d(&bend);
	along = (upper * upper + distance * distance - lower * lower) / (2.0f * distance);
	height = upper * upper - along * along;
	height = height > 0.0f ? square_root(height) : 0.0f;
	point_from_line3d(root, &reach, along, &middle);
	point_from_line3d(&middle, &bend, height, &middle);
	cross_product3d(&bend, &reach, &hinge);

	vector_from_points3d(root, &middle, &way);
	if (!vr_body_axes(&rest_upper, &rest_hinge, &from) || !vr_body_axes(&way, &hinge, &to))
		return FALSE;
	vr_body_carry_node(&from, &to, &model->rest[bones[_vr_body_upper]], &nodes[bones[_vr_body_upper]]);
	nodes[bones[_vr_body_upper]].position = *root;
	vector_from_points3d(&middle, end, &way);
	if (!vr_body_axes(&rest_lower, &rest_hinge, &from) || !vr_body_axes(&way, &hinge, &to))
		return FALSE;
	vr_body_carry_node(&from, &to, &model->rest[bones[_vr_body_lower]], &nodes[bones[_vr_body_lower]]);
	nodes[bones[_vr_body_lower]].position = middle;
	return TRUE;
}

/* the forearm's part of its hand's turn about it: how far the hand's up is
round the forearm from where it is at rest */
static void vr_body_twist(
	struct vr_body_model const *model,
	short const *bones,
	real_matrix4x3 *nodes)
{
	real_matrix4x3 const *hand = &nodes[bones[_vr_body_end]];
	real_matrix4x3 *lower = &nodes[bones[_vr_body_lower]];
	real_vector3d about, at_rest, across;
	real turn;

	vector_from_points3d(&lower->position, &hand->position, &about);
	if (normalize3d(&about) <= 0.0f)
		return;
	vr_body_carry(&model->rest[bones[_vr_body_lower]], lower, &model->rest[bones[_vr_body_end]].up, &at_rest);
	cross_product3d(&about, &at_rest, &across);
	turn = (real)atan2(dot_product3d(&hand->up, &across), dot_product3d(&hand->up, &at_rest) -
		dot_product3d(&hand->up, &about) * dot_product3d(&at_rest, &about));
	turn = PIN(turn, -VR_BODY_TWIST_MOST, VR_BODY_TWIST_MOST) * VR_BODY_TWIST_SHARE;
	rotate_vector_about_axis(&lower->forward, &about, (real)sin(turn), (real)cos(turn));
	rotate_vector_about_axis(&lower->left, &about, (real)sin(turn), (real)cos(turn));
	rotate_vector_about_axis(&lower->up, &about, (real)sin(turn), (real)cos(turn));
}

/* ---------- the body */

/* a node of the pose's, turned level about the body's place */
static void vr_body_turned(
	real_matrix4x3 const *game,
	real_point3d const *origin,
	real sine,
	real cosine,
	real_matrix4x3 *turned)
{
	real x = game->position.x - origin->x, y = game->position.y - origin->y;
	short axis;

	*turned = *game;
	turned->position.x = origin->x + x * cosine - y * sine;
	turned->position.y = origin->y + x * sine + y * cosine;
	for (axis = 0; axis < 3; axis++)
	{
		turned->n[axis][0] = game->n[axis][0] * cosine - game->n[axis][1] * sine;
		turned->n[axis][1] = game->n[axis][0] * sine + game->n[axis][1] * cosine;
	}
}

/* the hips' place: from where the pose has them to where a back of `length`
reaches from them to the neck */
static void vr_body_hips(
	struct vr_body_target const *target,
	real_point3d const *posed,
	real_point3d const *neck,
	real length,
	real_point3d *hips)
{
	real down = posed->z + length - neck->z - VR_BODY_SQUAT_FROM;
	real back = PIN(down * VR_BODY_SQUAT_BACK, 0.0f, VR_BODY_SQUAT_MOST);
	/* (under a neck given, wholly: a chest set back from the eyes, upright) */
	real share = target->neck_given ? 1.0f : VR_BODY_HIPS_SHARE;
	real across, across_x, across_y, up;

	/* (astride, they stay where they sit, and the back leans) */
	if (target->astride)
		share = back = 0.0f;
	hips->x = posed->x + (neck->x - posed->x) * share - target->forward.i * back;
	hips->y = posed->y + (neck->y - posed->y) * share - target->forward.j * back;
	across_x = neck->x - hips->x;
	across_y = neck->y - hips->y;
	across = square_root(across_x * across_x + across_y * across_y);
	if (across > length * VR_BODY_LEAN_MOST)
	{
		hips->x = neck->x - across_x * (length * VR_BODY_LEAN_MOST / across);
		hips->y = neck->y - across_y * (length * VR_BODY_LEAN_MOST / across);
		across = length * VR_BODY_LEAN_MOST;
	}
	hips->z = neck->z - square_root(length * length - across * across);
	/* (a back that leans further rather than hips in the ground) */
	if (hips->z < target->origin.z + VR_BODY_HIPS_LEAST)
	{
		up = neck->z - (target->origin.z + VR_BODY_HIPS_LEAST);
		up = PIN(up, -length * VR_BODY_LEAN_MOST, length);
		across = square_root(length * length - up * up);
		hips->x = neck->x - target->forward.i * across;
		hips->y = neck->y - target->forward.j * across;
		hips->z = neck->z - up;
	}
}

/* (the model's own size) */
/* a foot of a shorter step: its ball as much nearer the body's place, along
the way the body goes, and the ground, the foot turned as it was. A foot that
bears so stays on the ground's place at a pace as much slower, as the ankle's
could not, which goes about the ball as the heel rises */
static void vr_body_shorten(
	struct vr_body_target const *target,
	real_matrix4x3 *foot)
{
	real_point3d ball;
	real_vector3d from;
	real rise;

	if (target->step_less == 0.0f)
		return;
	point_from_line3d(&foot->position, &foot->forward, VR_BODY_BALL_DOWN, &ball);
	point_from_line3d(&ball, &foot->left, VR_BODY_BALL_AHEAD, &ball);
	vector_from_points3d(&target->origin, &ball, &from);
	rise = MAX(from.k, 0.0f);
	point_from_line3d(&foot->position, &target->step_way,
		-dot_product3d(&from, &target->step_way) * target->step_less, &foot->position);
	foot->position.z -= rise * target->step_less;
}

static boolean vr_body_solve(
	struct vr_body_model const *model,
	struct vr_body_target const *target,
	real_matrix4x3 const *game,
	real_matrix4x3 *nodes)
{
	static real_vector3d const world_up = { 0.0f, 0.0f, 1.0f };
	static real_vector3d const rest_forward = { 1.0f, 0.0f, 0.0f };
	real_matrix4x3 const *rest = model->rest;
	real_matrix4x3 posed[VR_BODY_NODES];
	real_matrix4x3 rest_back, back, rest_head, head, from, to, rest_neck;
	boolean done[VR_BODY_NODES];
	real_point3d neck, hips, place;
	real_vector3d way, hint, left;
	real length, neck_length, sine = (real)sin(target->legs_turn), cosine = (real)cos(target->legs_turn);
	short index, side, pass;

	csmemset(done, 0, sizeof(done));
	/* the head under the eyes */
	if (!vr_body_axes(&target->head_forward, &target->head_up, &head) ||
		!vr_body_axes(&rest_forward, &world_up, &rest_head))
	{
		return FALSE;
	}
	vr_body_carry_node(&rest_head, &head, &rest[model->head], &posed[model->head]);
	point_from_line3d(&target->eyes, &head.up, -VR_BODY_EYES_DOWN, &posed[model->head].position);
	point_from_line3d(&posed[model->head].position, &head.forward, -VR_BODY_EYES_BACK, &posed[model->head].position);
	done[model->head] = TRUE;

	/* the hips and the back up to the neck, which is under the head's base
	along the back: twice over, the back's way being the hips' */
	vector_from_points3d(&rest[model->pelvis].position, &rest[model->neck].position, &way);
	if (!vr_body_axes(&way, &rest_forward, &rest_back))
		return FALSE;
	length = magnitude3d(&way);
	neck_length = (real)sqrt(distance_squared3d(&rest[model->neck].position, &rest[model->head].position));
	vr_body_turned(&game[model->pelvis], &target->origin, sine, cosine, &posed[model->pelvis]);
	if (target->astride)
		posed[model->pelvis].position = target->hips;
	back.forward = world_up;
	for (pass = 0; pass < 2; pass++)
	{
		if (target->neck_given)
			neck = target->neck;
		else
			point_from_line3d(&posed[model->head].position, &back.forward, -neck_length, &neck);
		vr_body_hips(target, &posed[model->pelvis].position, &neck, length, &hips);
		vector_from_points3d(&hips, &neck, &way);
		if (!vr_body_axes(&way, &target->forward, &back))
			return FALSE;
	}
	/* (the hips lean half as far as the back) */
	way.i = back.forward.i;
	way.j = back.forward.j;
	way.k = back.forward.k + 1.0f;
	if (normalize3d(&way) <= 0.0f)
		return FALSE;
	vr_body_least_turn(&world_up, &way, &from, &to);
	{
		real_matrix4x3 level = posed[model->pelvis];

		vr_body_carry_node(&from, &to, &level, &posed[model->pelvis]);
		posed[model->pelvis].position = hips;
		done[model->pelvis] = TRUE;
	}
	/* the back's nodes and what hangs from it, but the arms and the head: as
	the model has them, the chest facing the body's way, the back's foot
	between that and the legs' */
	for (index = 0; index < model->node_count; index++)
	{
		short parent = model->parents[index];

		if (index != model->spine && (parent == NONE || !done[parent] || parent == model->pelvis))
			continue;
		if (done[index])
			continue;
		if (index == model->arms[_vr_body_left][_vr_body_upper] || index == model->arms[_vr_body_right][_vr_body_upper])
			continue;
		if (index == model->spine)
		{
			add_vectors3d(&target->forward, &target->legs_forward, &hint);
			if (!vr_body_axes(&back.forward, &hint, &to))
				to = back;
			vr_body_carry_node(&rest_back, &to, &rest[index], &posed[index]);
		}
		else
		{
			vr_body_carry_node(&rest_back, &back, &rest[index], &posed[index]);
		}
		vr_body_carry_point(&rest_back, &back, &rest[model->pelvis].position, &hips, &rest[index].position,
			&posed[index].position);
		done[index] = TRUE;
	}
	/* (the neck between the chest and the head) */
	add_vectors3d(&back.forward, &head.up, &way);
	add_vectors3d(&target->forward, &head.forward, &hint);
	if (vr_body_axes(&world_up, &rest_forward, &rest_neck) && vr_body_axes(&way, &hint, &to))
		vr_body_carry_node(&rest_neck, &to, &rest[model->neck], &posed[model->neck]);

	for (side = 0; side < NUMBER_OF_VR_BODY_SIDES; side++)
	{
		short const *leg = model->legs[side];
		short const *arm = model->arms[side];
		real outward = side == _vr_body_left ? 1.0f : -1.0f;
		real_matrix4x3 thigh, calf;
		real_point3d root, end;
		real_vector3d pole, reach;
		real excess, along;

		/* the leg from the hips to the pose's foot, the knee where the pose
		bends it */
		vr_body_turned(&game[leg[_vr_body_upper]], &target->origin, sine, cosine, &thigh);
		vr_body_turned(&game[leg[_vr_body_lower]], &target->origin, sine, cosine, &calf);
		vr_body_turned(&game[leg[_vr_body_end]], &target->origin, sine, cosine, &posed[leg[_vr_body_end]]);
		vr_body_shorten(target, &posed[leg[_vr_body_end]]);
		point_from_line3d(&posed[leg[_vr_body_end]].position, &target->foot_shift[side], 1.0f,
			&posed[leg[_vr_body_end]].position);
		end = posed[leg[_vr_body_end]].position;
		vector_from_points3d(&thigh.position, &end, &reach);
		normalize3d(&reach);
		vector_from_points3d(&thigh.position, &calf.position, &pole);
		along = dot_product3d(&pole, &reach);
		pole.i = (pole.i - reach.i * along) * 20.0f + target->legs_forward.i;
		pole.j = (pole.j - reach.j * along) * 20.0f + target->legs_forward.j;
		pole.k = (pole.k - reach.k * along) * 20.0f;
		if (target->astride)
		{
			end = target->feet[side];
			pole = target->knees[side];
		}
		{
			real_matrix4x3 level;

			vr_body_turned(&game[model->pelvis], &target->origin, sine, cosine, &level);
			vr_body_carry_point(&level, &posed[model->pelvis], &level.position, &hips, &thigh.position, &root);
		}
		if (!vr_body_limb(model, leg, &root, &pole, &end, posed))
			return FALSE;
		posed[leg[_vr_body_end]].position = end;
		done[leg[_vr_body_upper]] = done[leg[_vr_body_lower]] = done[leg[_vr_body_end]] = TRUE;

		/* the arm from the shoulder, which goes a little after its hand, to
		the wrist of a hand that holds as the player's does */
		cross_product3d(&back.forward, &target->forward, &left);
		normalize3d(&left);
		vr_body_carry_point(&rest_back, &back, &rest[model->pelvis].position, &hips, &rest[arm[_vr_body_upper]].position,
			&root);
		if (target->hands[side] && vr_body_axes(&target->grip_forwards[side], &target->grip_ups[side], &to))
		{
			real_matrix4x3 inverse;

			to.position = target->grips[side];
			matrix4x3_inverse(&model->palms[side], &inverse);
			matrix4x3_multiply(&to, &inverse, &posed[arm[_vr_body_end]]);
		}
		else
		{
			vr_body_carry_node(&rest_back, &back, &rest[arm[_vr_body_end]], &posed[arm[_vr_body_end]]);
			for (index = 0; index < 3; index++)
			{
				posed[arm[_vr_body_end]].position.n[index] = root.n[index] +
					back.forward.n[index] * -VR_BODY_HANG_DOWN + target->forward.n[index] * VR_BODY_HANG_AHEAD +
					left.n[index] * outward * VR_BODY_HANG_OUT;
			}
		}
		end = posed[arm[_vr_body_end]].position;
		vector_from_points3d(&root, &end, &reach);
		excess = normalize3d(&reach) - VR_BODY_STRAIGHT * (
			(real)sqrt(distance_squared3d(&rest[arm[_vr_body_upper]].position, &rest[arm[_vr_body_lower]].position)) +
			(real)sqrt(distance_squared3d(&rest[arm[_vr_body_lower]].position, &rest[arm[_vr_body_end]].position)));
		if (excess > 0.0f)
		{
			real_matrix4x3 *clavicle = &posed[model->clavicles[side]];
			real_vector3d was, now;

			place = root;
			point_from_line3d(&root, &reach, MIN(excess, VR_BODY_SHOULDER_GIVE), &root);
			vector_from_points3d(&clavicle->position, &place, &was);
			vector_from_points3d(&clavicle->position, &root, &now);
			if (normalize3d(&was) > 0.0f && normalize3d(&now) > 0.0f)
			{
				real_matrix4x3 still = *clavicle;

				vr_body_least_turn(&was, &now, &from, &to);
				vr_body_carry_node(&from, &to, &still, clavicle);
			}
		}
		for (index = 0; index < 3; index++)
		{
			pole.n[index] = left.n[index] * outward * 0.5f - target->forward.n[index] * 0.3f - back.forward.n[index] * 0.5f -
				world_up.n[index] * 0.5f;
		}
		if (!vr_body_limb(model, arm, &root, &pole, &end, posed))
			return FALSE;
		posed[arm[_vr_body_end]].position = end;
		vr_body_twist(model, arm, posed);
		done[arm[_vr_body_upper]] = done[arm[_vr_body_lower]] = done[arm[_vr_body_end]] = TRUE;
	}
	/* the nodes under one posed, with it as the game has them; any other
	(none, in the game's models) as the game poses it */
	for (index = 0; index < model->node_count; index++)
	{
		short parent = model->parents[index];
		real_matrix4x3 inverse, local;

		if (done[index])
			continue;
		if (parent == NONE)
		{
			posed[index] = game[index];
			continue;
		}
		matrix4x3_inverse(&game[parent], &inverse);
		matrix4x3_multiply(&inverse, &game[index], &local);
		matrix4x3_multiply(&posed[parent], &local, &posed[index]);
	}
	csmemcpy(nodes, posed, model->node_count * sizeof(real_matrix4x3));
	return TRUE;
}

/* a point as far from the body's place as it is, by so much */
static void vr_body_scale_point(
	real_point3d const *origin,
	real scale,
	real_point3d *point)
{
	point->x = origin->x + (point->x - origin->x) * scale;
	point->y = origin->y + (point->y - origin->y) * scale;
	point->z = origin->z + (point->z - origin->z) * scale;
}

/* a body grown or shrunk about its place on the ground is the model's own
that reaches for places as much nearer or further, then drawn so large */
boolean vr_body_pose(
	struct vr_body_model const *model,
	struct vr_body_target const *target,
	real_matrix4x3 const *game,
	real_matrix4x3 *nodes)
{
	struct vr_body_target scaled = *target;
	real scale;
	short index;

	if (!(target->size > 0.0f))
		return FALSE;
	scale = 1.0f / target->size;
	vr_body_scale_point(&target->origin, scale, &scaled.eyes);
	vr_body_scale_point(&target->origin, scale, &scaled.neck);
	vr_body_scale_point(&target->origin, scale, &scaled.hips);
	for (index = 0; index < NUMBER_OF_VR_BODY_SIDES; index++)
	{
		vr_body_scale_point(&target->origin, scale, &scaled.grips[index]);
		vr_body_scale_point(&target->origin, scale, &scaled.feet[index]);
		scaled.foot_shift[index].i *= scale;
		scaled.foot_shift[index].j *= scale;
		scaled.foot_shift[index].k *= scale;
	}
	if (!vr_body_solve(model, &scaled, game, nodes))
		return FALSE;
	for (index = 0; index < model->node_count; index++)
	{
		vr_body_scale_point(&target->origin, target->size, &nodes[index].position);
		nodes[index].scale *= target->size;
	}
	return TRUE;
}

void vr_body_soles(
	struct vr_body_model const *model,
	struct vr_body_target const *target,
	real_matrix4x3 const *game,
	real_point3d soles[NUMBER_OF_VR_BODY_SIDES][2])
{
	real sine = (real)sin(target->legs_turn), cosine = (real)cos(target->legs_turn);
	short side, end;

	for (side = 0; side < NUMBER_OF_VR_BODY_SIDES; side++)
	{
		real_matrix4x3 foot;

		vr_body_turned(&game[model->legs[side][_vr_body_end]], &target->origin, sine, cosine, &foot);
		vr_body_shorten(target, &foot);
		for (end = 0; end < 2; end++)
		{
			point_from_line3d(&foot.position, &foot.forward, VR_BODY_BALL_DOWN, &soles[side][end]);
			point_from_line3d(&soles[side][end], &foot.left, end ? VR_BODY_BALL_AHEAD : -VR_BODY_HEEL_BEHIND,
				&soles[side][end]);
			vr_body_scale_point(&target->origin, target->size, &soles[side][end]);
		}
	}
}

void vr_body_palm(
	struct vr_body_model const *model,
	short side,
	real_matrix4x3 const *nodes,
	real_matrix4x3 *palm)
{
	real_matrix4x3 wrist = nodes[model->arms[side][_vr_body_end]];

	/* (a hand made too small to see, its fingers drawn in its place, has its
	palm where it was) */
	wrist.scale = nodes[model->arms[side][_vr_body_lower]].scale;
	matrix4x3_multiply(&wrist, &model->palms[side], palm);
}

real vr_body_stance(
	struct vr_body_model const *model,
	real_matrix4x3 const *nodes,
	real_vector3d const *facing)
{
	real_point3d const *left = &nodes[model->legs[_vr_body_left][_vr_body_upper]].position;
	real_point3d const *right = &nodes[model->legs[_vr_body_right][_vr_body_upper]].position;
	real across_x = left->x - right->x, across_y = left->y - right->y;
	real turn;

	if (across_x * across_x + across_y * across_y < 1e-6f)
		return 0.0f;
	/* (square, from the right side to the left is the facing turned a quarter
	to the left) */
	turn = vr_body_angle((real)atan2(facing->i, -facing->j) - (real)atan2(across_y, across_x));
	return fabs(turn) <= VR_BODY_STANCE_MOST ? turn : 0.0f;
}
