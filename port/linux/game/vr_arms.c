/*
VR_ARMS.C

The first-person arms in the headset (display.vr, vr.arms "free"). The game
poses its first-person model (both arms, the hands and the weapon, one
animation graph) from a camera, which the headset puts behind the hand
that aims (vr_view.c): the whole model then moves with that hand, the
other arm included, so that the weapon is always held with both. Here the
model's node matrices, once posed, are posed again, arm by arm:

- The shoulders are the player's: under and behind the head, either side
  of a body that faces where the head does (it follows the head once that
  has turned more than VR_ARMS_BODY_TURN from it, and a turn of the stick
  turns it with the view).
- A free hand is the player's own: the middle of its closed palm is
  OpenXR's grip pose, which is defined as that place, and its axes are the
  grip pose's (vr_arms_free_wrist), so that the wrist turns about the
  forearm where the player's does. Nothing of a weapon's animation is in
  it: its shape is the hands' model's own (the pose its skin was made in),
  its fingers bent from there as the controller's grip, trigger and thumb
  say.
- The weapon's hand stays where the game holds the weapon in it, with the
  weapon and the fingers as they are animated (a reload's, a shot's). The
  weapon is held so that this hand's palm is the grip pose's too
  (vr_arms_model_palms, which vr_view.c's fit learns): only how the hand is
  turned about the weapon is the animation's.
- The other hand goes to the weapon, as animated, while the weapon is held
  with both hands (vr_input.c's vr_two_hands: under a plasma pistol, round a
  rifle's fore-end, as each weapon's own have it) and while it is reloaded
  (first_person_weapon_off_hand_busy), blended there and back over
  VR_ARMS_BLEND seconds. So is the weapon's hand as the weapon is put away.
- A hand that holds a magazine (vr_magazine.c) is at its controller, its
  fingers closed about it as the weapon's reload has them.
- Each arm reaches from its shoulder to its wrist with its own bones'
  lengths (vr_arm_elbow). The headset does not know the elbow: it hangs
  down and out, drawn to where the hand is least bent at the wrist and
  least wrung (vr_arms_reach). A wrist beyond the arm's reach moves the
  shoulder after it. The forearm takes half of the hand's turn about it, as
  a forearm does, counted on through a half turn so that it never flips.
  The node both arms hang from (the graph's root) goes between the
  shoulders: the skin it holds with the upper arms would otherwise stretch
  from them to the weapon's camera.

The bones are the "upperarm", "forearm" and "wriste" (or "hand") of each
side, " l " and " r ", and the fingers under the wrists ("index",
"middle", "ring", "pinky", "thumb"), as every first-person animation graph
of the game and the hands' model name them. Their own axes are the hands'
model's: forward along the bone, up on the thumb's side, the palm to the
left of a right hand. Arms without them are drawn as the game poses them.
Only the drawn pose changes: markers on the weapon (its muzzle, its
flashlight) are the weapon's hand's, which keeps its place.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_arms.h"
#include "vr_math.h"
#include "math/real_math.h"
#include "models/model_animation_definitions.h"
#include "models/model_definitions.h"
#include "tag_files/tag_groups.h"

#include <math.h>
#include <string.h>

/* ---------- constants */

/* from the eyes to the neck's pivot, back and down along the head's axes
(metres; an adult's, 1.75 m tall) */
#define VR_ARMS_NECK_BACK 0.08f
#define VR_ARMS_NECK_DOWN 0.12f
/* from the neck to each shoulder: down, back and to the side */
#define VR_ARMS_SHOULDER_DOWN 0.10f
#define VR_ARMS_SHOULDER_BACK 0.03f
#define VR_ARMS_SHOULDER_SIDE 0.18f
/* the head turns this far from the body before the body follows (radians,
35 degrees) */
#define VR_ARMS_BODY_TURN 0.61f
/* ... and within that follows it in about this long (seconds), below this
much of the head's forward up or down */
#define VR_ARMS_BODY_EASE 2.0f
#define VR_ARMS_BODY_STEEP 0.75f
/* a hand goes to the weapon, or back to its controller, in this long
(seconds) */
#define VR_ARMS_BLEND 0.15f
/* the middle of the closed palm (OpenXR's grip pose) from the wrist: this
much of the way to the middle finger's base, and this far off the palm
(metres: about a handle's half width) */
#define VR_ARMS_PALM_ALONG 0.75f
#define VR_ARMS_PALM_OFF 0.022f
/* a handle in a fist leans from square across the hand, its thumb's end
ahead (radians: 20 degrees) */
#define VR_ARMS_HANDLE_LEAN 0.349f
/* a free hand's fingers: how far closed at rest (of their whole curl), and
how far a closed one bends at its knuckle, its middle joint and its last
(radians: 70, 100 and 50 degrees) */
#define VR_ARMS_CURL_RELAXED 0.22f
#define VR_ARMS_CURL_KNUCKLE 1.22f
#define VR_ARMS_CURL_JOINT 1.75f
#define VR_ARMS_CURL_TIP 0.87f
/* ... which they come to in about this long (seconds): a finger's touch is
only on or off */
#define VR_ARMS_FINGER_EASE 0.05f
/* ... the share of their rest that a hand quite open still bends, the index
finger's curl that is open, and a thumb's that is off the controller */
#define VR_ARMS_OPEN_BENDS 0.25f
#define VR_ARMS_INDEX_OPEN 0.1f
#define VR_ARMS_INDEX_RESTS 0.3f
#define VR_ARMS_THUMB_RESTS 0.4f
/* the finger off the trigger of the weapon in hand lies along it, bent so
much */
#define VR_ARMS_INDEX_ALONG 0.06f
/* ... and the thumb off the controller turns off its side (along the hand,
off its palm, up) */
#define VR_ARMS_THUMB_LIFTS { 0.0f, 0.45f, 0.35f }
/* the elbow: how much it is drawn to where the hand is not bent at the
wrist, and not wrung, against its hanging (1), and how long it takes
(seconds) */
#define VR_ARMS_ELBOW_BENT 0.6f
#define VR_ARMS_ELBOW_WRUNG 0.35f
#define VR_ARMS_ELBOW_EASE 0.06f
/* the forearm's part of the hand's turn about it, how long it takes, and
the turn past which it was not a turn but a jump (radians: 225 degrees) */
#define VR_ARMS_TWIST_SHARE 0.5f
#define VR_ARMS_TWIST_EASE 0.03f
#define VR_ARMS_TWIST_MOST 3.93f
/* ... and the fastest the forearm turns (radians a second: a wrist flicked
round is slower), so that such a jump unwinds and does not show as one */
#define VR_ARMS_TWIST_SPEED 12.0f
/* from an eye to the middle of the arm (metres): an arm is not drawn nearer
than the first, a forearm of the armour's being 7 cm to its side, and is drawn
as far as it goes from the first and the second on */
#define VR_ARMS_EYE_NEAR 0.17f
#define VR_ARMS_EYE_CLEAR 0.07f
/* half the way from one eye to the other (metres) */
#define VR_ARMS_EYE_HALF 0.032f
/* the arm above the elbow is gone when this much of the forearm is left */
#define VR_ARMS_UPPER_GONE 0.75f

enum
{
	_vr_arm_upper,
	_vr_arm_lower,
	_vr_arm_wrist,
	NUMBER_OF_VR_ARM_BONES
};

enum
{
	_vr_finger_index,
	_vr_finger_middle,
	_vr_finger_ring,
	_vr_finger_pinky,
	_vr_finger_thumb,
	NUMBER_OF_VR_FINGERS
};

enum
{
	NUMBER_OF_VR_FINGER_JOINTS = 3
};

/* the places along a bone looked at (vr_arms_clear) */
enum
{
	VR_ARMS_CLEAR_STEPS = 16
};

/* the model's arms: its right holds the weapon (the left hand's model is
the right's mirrored) */
enum
{
	_vr_arm_weapon,
	_vr_arm_off,
	NUMBER_OF_VR_ARMS
};

/* the player's hands */
enum
{
	_vr_side_right,
	_vr_side_left,
	NUMBER_OF_VR_SIDES
};

/* the weapon in hand's, the other hand's (dual_wield.c), and the hands alone
(network_vr_hands.c) */
#define NUMBER_OF_VR_SKELETONS 3

/* ---------- structures */

/* a node of an animation graph (model_animations.c's) */
struct vr_arms_node
{
	char name[TAG_STRING_LENGTH+1];
	short next_sibling_node_index;
	short first_child_node_index;
	short parent_node_index;
	word pad;
	unsigned long flags;
	real_vector3d base_vector;
	real range;
	long pad1;
};

typedef char verify_vr_arms_node_size[sizeof(struct vr_arms_node) == 0x40 ? 1 : -1];

/* the arms' bones among a graph's nodes (or the hands' model's own) */
struct vr_arms_skeleton
{
	struct animation_graph *graph;
	struct model *hands;
	short count;
	/* it has them all */
	boolean found;
	short bones[NUMBER_OF_VR_ARMS][NUMBER_OF_VR_ARM_BONES];
	short fingers[NUMBER_OF_VR_ARMS][NUMBER_OF_VR_FINGERS][NUMBER_OF_VR_FINGER_JOINTS];
	/* the node both upper arms hang from, or NONE */
	short shoulders;
	/* each node's parent; the arm whose hand it is of (the wrist and all
	under it), or NONE; its finger and the joint of it, or NONE */
	short parents[MAXIMUM_NODES_PER_ANIMATION];
	short hand_of[MAXIMUM_NODES_PER_ANIMATION];
	short finger_of[MAXIMUM_NODES_PER_ANIMATION];
	short joint_of[MAXIMUM_NODES_PER_ANIMATION];
	/* the hands' model has the node: where that has it, from its parent */
	boolean bound[MAXIMUM_NODES_PER_ANIMATION];
	real_matrix4x3 bind[MAXIMUM_NODES_PER_ANIMATION];
};

/* a hand of the player's from frame to frame */
struct vr_arms_side
{
	boolean fingers_valid, elbow_valid, twist_valid;
	real squeeze, index, thumb, index_off, thumb_over[VR_THUMB_PLACES];
	/* the elbow's way from the line of the arm: the body's forward, its
	right, and up */
	float elbow[3];
	/* the hand's turn about the forearm (radians, counted on past a half
	turn), and what the forearm has taken of it */
	real twist, taken;
};

/* a hand drawn alone: how large the rest of the model is */
#define VR_ARMS_ALONE_HIDDEN 0.001f

/* ---------- globals */

static struct
{
	struct vr_arms_skeleton skeletons[NUMBER_OF_VR_SKELETONS];
	short next_skeleton;
	struct vr_arms_side sides[NUMBER_OF_VR_SIDES];

	/* the body's yaw from the heading (LOCAL's) */
	boolean body_valid;
	real body_yaw;
	/* how far the other hand is on the weapon: 0 at its controller, 1 on
	the weapon as animated; and how far the weapon's hand is its
	controller's (0 on the weapon) */
	real off_on_weapon;
	real main_free;
	/* how far it is closed about a magazine (0 as the controller's fingers) */
	real off_holds;
} vr_arms;

/* ---------- private code */

static struct vr_arms_node const *vr_arms_node_get(
	struct animation_graph *graph,
	short index)
{
	return TAG_BLOCK_GET_ELEMENT(&graph->nodes, index, struct vr_arms_node);
}

static struct model_node *vr_arms_model_node_get(
	struct model *hands,
	short index)
{
	return TAG_BLOCK_GET_ELEMENT(&hands->nodes, index, struct model_node);
}

static char const *vr_arms_node_name(
	struct vr_arms_skeleton const *skeleton,
	short index)
{
	return skeleton->graph ? vr_arms_node_get(skeleton->graph, index)->name :
		vr_arms_model_node_get(skeleton->hands, index)->name;
}

/* the first node named with both `side` and `bone` (under `parent`, unless
NONE), or NONE */
static short vr_arms_find(
	struct vr_arms_skeleton const *skeleton,
	char const *side,
	char const *bone,
	short parent)
{
	short index;

	for (index = 0; index < skeleton->count; index++)
	{
		char const *name = vr_arms_node_name(skeleton, index);

		if ((parent == NONE || skeleton->parents[index] == parent) && strstr(name, side) && strstr(name, bone))
			return index;
	}
	return NONE;
}

/* where the hands' model has each node, from its parent */
static void vr_arms_find_bind(
	struct vr_arms_skeleton *skeleton)
{
	short index, other;

	for (index = 0; index < skeleton->count; index++)
	{
		char const *name = vr_arms_node_name(skeleton, index);

		skeleton->bound[index] = FALSE;
		for (other = 0; other < skeleton->hands->nodes.count; other++)
		{
			struct model_node const *node = vr_arms_model_node_get(skeleton->hands, other);
			real_orientation orientation;

			if (strcmp(node->name, name))
				continue;
			orientation.rotation = node->default_rotation;
			orientation.translation = node->default_translation;
			orientation.scale = 1.0f;
			matrix4x3_from_orientation(&skeleton->bind[index], &orientation);
			skeleton->bound[index] = TRUE;
			break;
		}
	}
}

static boolean vr_arms_find_arm(
	struct vr_arms_skeleton *skeleton,
	short arm)
{
	static char const *const sides[NUMBER_OF_VR_ARMS] = { " r ", " l " };
	static char const *const bones[NUMBER_OF_VR_ARM_BONES] = { "upperarm", "forearm", "wriste" };
	static char const *const names[NUMBER_OF_VR_FINGERS] = { "index", "middle", "ring", "pinky", "thumb" };
	short *chain = skeleton->bones[arm], index, finger, joint;

	for (index = 0; index < NUMBER_OF_VR_ARM_BONES; index++)
		chain[index] = vr_arms_find(skeleton, sides[arm], bones[index], NONE);
	if (chain[_vr_arm_wrist] == NONE)
		chain[_vr_arm_wrist] = vr_arms_find(skeleton, sides[arm], "hand", NONE);
	for (index = 0; index < NUMBER_OF_VR_ARM_BONES; index++)
	{
		if (chain[index] == NONE || !skeleton->bound[chain[index]])
			return FALSE;
	}
	/* (each bone the one before's child: an arm, not three names) */
	if (skeleton->parents[chain[_vr_arm_lower]] != chain[_vr_arm_upper] ||
		skeleton->parents[chain[_vr_arm_wrist]] != chain[_vr_arm_lower])
	{
		return FALSE;
	}
	/* (the parents come before their children: vr_arms_find_bones) */
	for (index = 0; index < skeleton->count; index++)
	{
		short parent = skeleton->parents[index];

		if (index == chain[_vr_arm_wrist] || (parent != NONE && skeleton->hand_of[parent] == arm))
			skeleton->hand_of[index] = arm;
	}
	for (finger = 0; finger < NUMBER_OF_VR_FINGERS; finger++)
	{
		short parent = chain[_vr_arm_wrist];

		for (joint = 0; joint < NUMBER_OF_VR_FINGER_JOINTS; joint++)
		{
			short node = vr_arms_find(skeleton, sides[arm], names[finger], parent);

			if (node == NONE || !skeleton->bound[node])
				return FALSE;
			skeleton->fingers[arm][finger][joint] = node;
			skeleton->finger_of[node] = finger;
			skeleton->joint_of[node] = joint;
			parent = node;
		}
	}
	/* (the hand's axes as the game's hands have them: the fingers ahead, the
	index on the up side of the little one) */
	return skeleton->bind[skeleton->fingers[arm][_vr_finger_middle][0]].position.x > 0.0f &&
		skeleton->bind[skeleton->fingers[arm][_vr_finger_index][0]].position.z >
		skeleton->bind[skeleton->fingers[arm][_vr_finger_pinky][0]].position.z;
}

static void vr_arms_find_bones(
	struct vr_arms_skeleton *skeleton)
{
	short index, parent;

	skeleton->found = FALSE;
	skeleton->shoulders = NONE;
	for (index = 0; index < skeleton->count; index++)
	{
		parent = skeleton->graph ? vr_arms_node_get(skeleton->graph, index)->parent_node_index :
			vr_arms_model_node_get(skeleton->hands, index)->parent_node_index;
		/* (a root is its own parent in some of the game's graphs, the plasma
		pistol's; else a parent before its children, as the game's nodes are
		in order: one pass poses them) */
		if (parent == index)
			parent = NONE;
		if (parent < NONE || parent >= index)
			return;
		skeleton->parents[index] = parent;
		skeleton->hand_of[index] = skeleton->finger_of[index] = skeleton->joint_of[index] = NONE;
	}
	vr_arms_find_bind(skeleton);
	if (!vr_arms_find_arm(skeleton, _vr_arm_weapon) || !vr_arms_find_arm(skeleton, _vr_arm_off))
		return;
	parent = skeleton->parents[skeleton->bones[_vr_arm_weapon][_vr_arm_upper]];
	if (parent == skeleton->parents[skeleton->bones[_vr_arm_off][_vr_arm_upper]])
		skeleton->shoulders = parent;
	skeleton->found = TRUE;
}

/* the bones among the graph's nodes (none: the hands' model's), or NULL */
static struct vr_arms_skeleton const *vr_arms_skeleton_get(
	struct animation_graph *graph,
	struct model *hands,
	short count)
{
	struct vr_arms_skeleton *skeleton;
	short index;

	if (!hands || count <= 0 || count > MAXIMUM_NODES_PER_ANIMATION ||
		count > (graph ? graph->nodes.count : hands->nodes.count))
	{
		return NULL;
	}
	for (index = 0; index < NUMBER_OF_VR_SKELETONS; index++)
	{
		skeleton = &vr_arms.skeletons[index];
		if (skeleton->hands == hands && skeleton->graph == graph && skeleton->count == count)
			return skeleton->found ? skeleton : NULL;
	}
	skeleton = &vr_arms.skeletons[vr_arms.next_skeleton];
	vr_arms.next_skeleton = (short)((vr_arms.next_skeleton + 1) % NUMBER_OF_VR_SKELETONS);
	skeleton->graph = graph;
	skeleton->hands = hands;
	skeleton->count = count;
	vr_arms_find_bones(skeleton);
	return skeleton->found ? skeleton : NULL;
}

static float vr_arms_dot(
	float const a[3],
	float const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static boolean vr_arms_normalize(
	float v[3])
{
	float length = (float)sqrt(vr_arms_dot(v, v));

	if (!(length > 1e-6f))
		return FALSE;
	v[0] /= length;
	v[1] /= length;
	v[2] /= length;
	return TRUE;
}

static void vr_arms_cross(
	float const a[3],
	float const b[3],
	float out[3])
{
	out[0] = a[1] * b[2] - a[2] * b[1];
	out[1] = a[2] * b[0] - a[0] * b[2];
	out[2] = a[0] * b[1] - a[1] * b[0];
}

/* `v` less what of it is along `axis` (a unit's), as a unit */
static boolean vr_arms_square_to(
	float v[3],
	float const axis[3])
{
	float along = vr_arms_dot(v, axis);
	int k;

	for (k = 0; k < 3; k++)
		v[k] -= axis[k] * along;
	return vr_arms_normalize(v);
}

/* the share of the way to go in `seconds` to come there in about `ease` */
static float vr_arms_share(
	float seconds,
	float ease)
{
	return seconds > 0.0f ? 1.0f - (float)exp(-seconds / ease) : 0.0f;
}

/* the matrix's axes: a mirrored arm's are a left hand's (its winding), which
its left says */
float vr_arms_winding(
	real_matrix4x3 const *matrix)
{
	float left[3];

	vr_arms_cross(matrix->up.n, matrix->forward.n, left);
	return vr_arms_dot(left, matrix->left.n) < 0.0f ? -1.0f : 1.0f;
}

/* the matrix's axes from its forward and an up off it */
boolean vr_arms_set_axes(
	real_matrix4x3 *matrix,
	float const forward[3],
	float const up[3],
	float winding)
{
	float x[3], y[3], z[3];
	int k;

	memcpy(x, forward, sizeof(x));
	memcpy(z, up, sizeof(z));
	if (!vr_arms_normalize(x) || !vr_arms_square_to(z, x))
		return FALSE;
	vr_arms_cross(z, x, y);
	for (k = 0; k < 3; k++)
	{
		matrix->forward.n[k] = x[k];
		matrix->left.n[k] = y[k] * winding;
		matrix->up.n[k] = z[k];
	}
	return TRUE;
}

static void vr_arms_vector_out(
	real_matrix4x3 const *parent,
	float const local[3],
	float out[3])
{
	int k;

	for (k = 0; k < 3; k++)
		out[k] = parent->forward.n[k] * local[0] + parent->left.n[k] * local[1] + parent->up.n[k] * local[2];
}

/* `local`, a matrix from `parent`'s, in the world */
void vr_arms_graph_parents(
	struct animation_graph *graph,
	short count,
	short *parents)
{
	short index;

	for (index = 0; index < count; index++)
	{
		short parent = vr_arms_node_get(graph, index)->parent_node_index;

		parents[index] = parent >= 0 && parent < index ? parent : NONE;
	}
}

void vr_arms_attach(
	real_matrix4x3 const *parent,
	real_matrix4x3 const *local,
	real_matrix4x3 *out)
{
	float offset[3];
	int k;

	vr_arms_vector_out(parent, local->forward.n, out->forward.n);
	vr_arms_vector_out(parent, local->left.n, out->left.n);
	vr_arms_vector_out(parent, local->up.n, out->up.n);
	vr_arms_vector_out(parent, local->position.n, offset);
	for (k = 0; k < 3; k++)
		out->position.n[k] = parent->position.n[k] + offset[k] * parent->scale;
	out->scale = parent->scale * local->scale;
}

/* a world's matrix from `parent`'s (its axes square) */
void vr_arms_detach(
	real_matrix4x3 const *parent,
	real_matrix4x3 const *matrix,
	real_matrix4x3 *local)
{
	float const *axes[3], *in[3];
	float *out[3], offset[3], scale = parent->scale > 0.0f ? parent->scale : 1.0f;
	int axis, k;

	axes[0] = parent->forward.n;
	axes[1] = parent->left.n;
	axes[2] = parent->up.n;
	in[0] = matrix->forward.n;
	in[1] = matrix->left.n;
	in[2] = matrix->up.n;
	out[0] = local->forward.n;
	out[1] = local->left.n;
	out[2] = local->up.n;
	for (k = 0; k < 3; k++)
		offset[k] = matrix->position.n[k] - parent->position.n[k];
	for (axis = 0; axis < 3; axis++)
	{
		for (k = 0; k < 3; k++)
			out[axis][k] = vr_arms_dot(in[axis], axes[k]);
		local->position.n[axis] = vr_arms_dot(offset, axes[axis]) / scale;
	}
	local->scale = matrix->scale / scale;
}

/* the middle of the arm's closed palm from its wrist, along the wrist's own
axes (the model's right hand's palm to its left, its left hand's to its
right) */
static void vr_arms_palm(
	struct vr_arms_skeleton const *skeleton,
	short arm,
	float palm[3])
{
	palm[0] = skeleton->bind[skeleton->fingers[arm][_vr_finger_middle][0]].position.x * VR_ARMS_PALM_ALONG;
	palm[1] = (arm == _vr_arm_weapon ? 1.0f : -1.0f) * VR_ARMS_PALM_OFF * VR_UNITS_PER_METRE;
	palm[2] = 0.0f;
}

/* the wrist of a hand about its controller: the grip pose's place in its
palm, its fingers across the handle, the thumb's side the handle's forward
(FALSE when the grip has no axes) */
static boolean vr_arms_free_wrist(
	struct vr_arms_skeleton const *skeleton,
	short arm,
	struct vr_arms_hand const *hand,
	real_matrix4x3 *wrist)
{
	float along[3], thumb[3], palm[3], offset[3];
	float lean = (float)sin(VR_ARMS_HANDLE_LEAN), square = (float)cos(VR_ARMS_HANDLE_LEAN);
	real_matrix4x3 grip;
	int k;

	if (!vr_finite(hand->grip.n, 3) || !vr_finite(hand->forward.n, 3) || !vr_finite(hand->up.n, 3) ||
		!vr_arms_set_axes(&grip, hand->forward.n, hand->up.n, 1.0f))
	{
		return FALSE;
	}
	for (k = 0; k < 3; k++)
	{
		along[k] = grip.forward.n[k] * lean - grip.up.n[k] * square;
		thumb[k] = grip.forward.n[k] * square + grip.up.n[k] * lean;
	}
	if (!vr_arms_set_axes(wrist, along, thumb, vr_arms_winding(wrist)))
		return FALSE;
	vr_arms_palm(skeleton, arm, palm);
	vr_arms_vector_out(wrist, palm, offset);
	for (k = 0; k < 3; k++)
		wrist->position.n[k] = hand->grip.n[k] - offset[k] * wrist->scale;
	return TRUE;
}

/* a finger's node from its parent, closed `closed` (0 straight, 1 in a
fist): bent toward the palm about its own up, the spread the hand is made
with folded in as it closes */
static void vr_arms_bend_finger(
	real_matrix4x3 const *bind,
	short joint,
	float palm,
	float closed,
	real_matrix4x3 *local)
{
	static float const bends[NUMBER_OF_VR_FINGER_JOINTS] = { VR_ARMS_CURL_KNUCKLE, VR_ARMS_CURL_JOINT,
		VR_ARMS_CURL_TIP };
	float angle = bends[joint] * closed, cosine = (float)cos(angle), sine = (float)sin(angle) * palm;
	float forward[3], up[3];
	real_matrix4x3 straight = *bind;
	int k;

	for (k = 0; k < 3; k++)
	{
		forward[k] = bind->forward.n[k] * (1.0f - closed) + (k == 0 ? closed : 0.0f);
		up[k] = bind->up.n[k] * (1.0f - closed) + (k == 2 ? closed : 0.0f);
	}
	vr_arms_set_axes(&straight, forward, up, 1.0f);
	*local = straight;
	for (k = 0; k < 3; k++)
	{
		local->forward.n[k] = straight.forward.n[k] * cosine + straight.left.n[k] * sine;
		local->left.n[k] = straight.left.n[k] * cosine - straight.forward.n[k] * sine;
	}
}

/* the thumb's node turned, in the hand, from as the hand is made to its way:
`closed` of the way from up (aside, by `open`, with the other fingers let go)
to across the closed fingers, or over the controller's places by `over` */
static void vr_arms_bend_thumb(
	real_matrix4x3 const *wrist,
	short joint,
	float palm,
	float closed,
	float open,
	real const *over,
	real_matrix4x3 *matrix)
{
	/* (along the hand, off its palm, and to the thumb's side) */
	static float const raised[NUMBER_OF_VR_FINGER_JOINTS][3] = { { 0.62f, 0.20f, 0.76f }, { 0.50f, 0.10f, 0.86f },
		{ 0.38f, 0.02f, 0.92f } };
	static float const across[NUMBER_OF_VR_FINGER_JOINTS][3] = { { 0.72f, 0.58f, 0.38f }, { 0.76f, 0.62f, -0.20f },
		{ 0.62f, 0.35f, -0.70f } };
	static float const aside[NUMBER_OF_VR_FINGER_JOINTS][3] = { { 0.66f, 0.30f, 0.69f }, { 0.74f, 0.28f, 0.61f },
		{ 0.80f, 0.24f, 0.55f } };
	/* (the controller's face above the fist: the stick on the palm's side,
	the buttons ahead of the thumb, its rest beside it) */
	static float const places[VR_THUMB_PLACES][NUMBER_OF_VR_FINGER_JOINTS][3] = {
		{ { 0.62f, 0.60f, 0.50f }, { 0.62f, 0.72f, 0.10f }, { 0.55f, 0.62f, -0.40f } },
		{ { 0.76f, 0.38f, 0.52f }, { 0.80f, 0.44f, 0.02f }, { 0.68f, 0.36f, -0.50f } },
		{ { 0.80f, 0.38f, 0.54f }, { 0.88f, 0.44f, 0.16f }, { 0.84f, 0.42f, -0.18f } },
		{ { 0.80f, 0.14f, 0.58f }, { 0.90f, 0.16f, 0.12f }, { 0.80f, 0.12f, -0.36f } } };
	float way[3], was[3], now[3], turn[4], turned[3], winding = vr_arms_winding(matrix);
	int k, place;

	for (k = 0; k < 3; k++)
	{
		float lifted = raised[joint][k] + (aside[joint][k] - raised[joint][k]) * open, on = 0.0f, held = 0.0f;

		for (place = 0; place < VR_THUMB_PLACES; place++)
		{
			on += over[place];
			held += places[place][joint][k] * over[place];
		}
		way[k] = (lifted + (across[joint][k] - lifted) * closed) * (1.0f - on) + held;
	}
	way[1] *= palm;
	vr_arms_vector_out(wrist, way, now);
	memcpy(was, matrix->forward.n, sizeof(was));
	if (!vr_arms_normalize(now))
		return;
	vr_quaternion_between(was, now, turn);
	vr_rotate(turn, matrix->up.n, turned);
	vr_arms_set_axes(matrix, now, turned, winding);
}

/* the arm's hand, all of it, at `wrist`: its fingers the player's */
static void vr_arms_free_hand(
	struct vr_arms_skeleton const *skeleton,
	real_matrix4x3 const *animated,
	short arm,
	real_matrix4x3 const *wrist,
	struct vr_arms_side const *side,
	boolean stays,
	real_matrix4x3 *out)
{
	short root = skeleton->bones[arm][_vr_arm_wrist], index;
	float palm = arm == _vr_arm_weapon ? 1.0f : -1.0f;
	/* (let go of altogether: every finger straightens) */
	float let_go = 1.0f - side->squeeze, lifted = 1.0f - MIN(side->thumb / VR_ARMS_THUMB_RESTS, 1.0f);
	float open = let_go * lifted * (1.0f - PIN((side->index - VR_ARMS_INDEX_OPEN) /
		(VR_ARMS_INDEX_RESTS - VR_ARMS_INDEX_OPEN), 0.0f, 1.0f));
	/* (a fist: the thumb across it, whatever it lies on) */
	float fist = side->squeeze * PIN((side->index - VR_ARMS_INDEX_RESTS) / (1.0f - VR_ARMS_INDEX_RESTS), 0.0f, 1.0f);
	real over[VR_THUMB_PLACES], thumb = side->thumb + (1.0f - side->thumb) * fist * (1.0f - lifted);

	for (index = 0; index < VR_THUMB_PLACES; index++)
		over[index] = side->thumb_over[index] * (1.0f - fist);
	for (index = root; index < skeleton->count; index++)
	{
		short finger = skeleton->finger_of[index], joint = skeleton->joint_of[index];
		real_matrix4x3 local;

		if (skeleton->hand_of[index] != arm)
			continue;
		if (index == root)
		{
			out[index] = *wrist;
		}
		else if (finger == NONE)
		{
			/* (what an animation holds in the hand: as it holds it, or where
			it is) */
			if (stays)
			{
				out[index] = animated[index];
				continue;
			}
			vr_arms_detach(&animated[root], &animated[index], &local);
			vr_arms_attach(&out[root], &local, &out[index]);
		}
		else if (finger == _vr_finger_thumb)
		{
			vr_arms_attach(&out[skeleton->parents[index]], &skeleton->bind[index], &out[index]);
			vr_arms_bend_thumb(&out[root], joint, palm, thumb, let_go, over, &out[index]);
		}
		else
		{
			/* (the little finger rests more closed than the index) */
			float closed = finger == _vr_finger_index ? side->index : side->squeeze;
			float relaxed = finger == _vr_finger_index ? 0.0f : VR_ARMS_CURL_RELAXED * (0.8f + 0.2f * finger) *
				(1.0f - (1.0f - VR_ARMS_OPEN_BENDS) * open);

			vr_arms_bend_finger(&skeleton->bind[index], joint, palm, relaxed + (1.0f - relaxed) * closed, &local);
			vr_arms_attach(&out[skeleton->parents[index]], &local, &out[index]);
		}
	}
}

/* a node `t` of the way from as it is to `to` */
static void vr_arms_blend_node(
	real_matrix4x3 *matrix,
	real_matrix4x3 const *to,
	float t)
{
	float forward[3], up[3];
	int k;

	if (t >= 1.0f)
	{
		*matrix = *to;
		return;
	}
	for (k = 0; k < 3; k++)
	{
		forward[k] = matrix->forward.n[k] + (to->forward.n[k] - matrix->forward.n[k]) * t;
		up[k] = matrix->up.n[k] + (to->up.n[k] - matrix->up.n[k]) * t;
		matrix->position.n[k] += (to->position.n[k] - matrix->position.n[k]) * t;
	}
	/* (halfway between opposite ways: as it was) */
	vr_arms_set_axes(matrix, forward, up, vr_arms_winding(matrix));
}

/* the arm's hand `t` of the way from as it is to `to` */
static void vr_arms_blend_hand(
	struct vr_arms_skeleton const *skeleton,
	short arm,
	real_matrix4x3 *matrices,
	real_matrix4x3 const *to,
	float t)
{
	short index;

	for (index = skeleton->bones[arm][_vr_arm_wrist]; index < skeleton->count; index++)
	{
		if (skeleton->hand_of[index] == arm)
			vr_arms_blend_node(&matrices[index], &to[index], t);
	}
}

/* the hand on a weapon's handle, as an animation has it: its index finger off
the trigger, along the weapon, and its thumb off the weapon's side, as far as
the player's are */
static void vr_arms_lift_fingers(
	struct vr_arms_skeleton const *skeleton,
	real_matrix4x3 *matrices,
	short arm,
	struct vr_arms_side const *side)
{
	/* (off the palm's side and up: VR_ARMS_THUMB_LIFTS) */
	static float const off[3] = VR_ARMS_THUMB_LIFTS;
	real_matrix4x3 const *wrist = &matrices[skeleton->bones[arm][_vr_arm_wrist]];
	short const *nodes = skeleton->fingers[arm][_vr_finger_index];
	float palm = arm == _vr_arm_weapon ? 1.0f : -1.0f, lift = 1.0f - MIN(side->thumb / VR_ARMS_THUMB_RESTS, 1.0f);
	real_matrix4x3 lifted[NUMBER_OF_VR_FINGER_JOINTS];
	short joint;
	int k;

	if (side->index_off > 0.001f)
	{
		for (joint = 0; joint < NUMBER_OF_VR_FINGER_JOINTS; joint++)
		{
			real_matrix4x3 local;

			vr_arms_bend_finger(&skeleton->bind[nodes[joint]], joint, palm, VR_ARMS_INDEX_ALONG, &local);
			vr_arms_attach(joint ? &lifted[joint - 1] : wrist, &local, &lifted[joint]);
		}
		for (joint = 0; joint < NUMBER_OF_VR_FINGER_JOINTS; joint++)
			vr_arms_blend_node(&matrices[nodes[joint]], &lifted[joint], side->index_off);
	}
	nodes = skeleton->fingers[arm][_vr_finger_thumb];
	if (lift > 0.001f)
	{
		float base[3], way[3], aside[3], turn[4];

		/* (all of it turned about its root) */
		for (k = 0; k < 3; k++)
		{
			base[k] = matrices[nodes[0]].position.n[k];
			aside[k] = off[k] * lift;
		}
		aside[1] *= palm;
		vr_arms_vector_out(wrist, aside, way);
		for (k = 0; k < 3; k++)
			way[k] += matrices[nodes[0]].forward.n[k];
		if (!vr_arms_normalize(way))
			return;
		vr_quaternion_between(matrices[nodes[0]].forward.n, way, turn);
		for (joint = 0; joint < NUMBER_OF_VR_FINGER_JOINTS; joint++)
		{
			real_matrix4x3 *node = &matrices[nodes[joint]];
			float from[3], forward[3], up[3], winding = vr_arms_winding(node);

			for (k = 0; k < 3; k++)
				from[k] = node->position.n[k] - base[k];
			vr_rotate(turn, from, node->position.n);
			for (k = 0; k < 3; k++)
				node->position.n[k] += base[k];
			vr_rotate(turn, node->forward.n, forward);
			vr_rotate(turn, node->up.n, up);
			vr_arms_set_axes(node, forward, up, winding);
		}
	}
}

/* the hand's fingers this frame, on their way to its controller's */
static void vr_arms_fingers_update(
	struct vr_arms_side *side,
	struct vr_arms_hand const *hand,
	real seconds)
{
	short place;
	real share = side->fingers_valid ? vr_arms_share((float)seconds, VR_ARMS_FINGER_EASE) : 1.0f;

	side->squeeze += (PIN(hand->squeeze, 0.0f, 1.0f) - side->squeeze) * share;
	side->index += (PIN(hand->index, 0.0f, 1.0f) - side->index) * share;
	side->thumb += (PIN(hand->thumb, 0.0f, 1.0f) - side->thumb) * share;
	side->index_off += (PIN(hand->index_off, 0.0f, 1.0f) - side->index_off) * share;
	for (place = 0; place < VR_THUMB_PLACES; place++)
		side->thumb_over[place] += (PIN(hand->thumb_over[place], 0.0f, 1.0f) - side->thumb_over[place]) * share;
	side->fingers_valid = TRUE;
}

/* one arm from `shoulder` to where its wrist now is. `hanging` is the
elbow's way at rest, `body` the body's forward, right and up */
static void vr_arms_reach(
	struct vr_arms_skeleton const *skeleton,
	real_matrix4x3 *matrices,
	short arm,
	struct vr_arms_side *side,
	float shoulder[3],
	float const hanging[3],
	float const body[3][3],
	real seconds)
{
	short const *chain = skeleton->bones[arm];
	real_matrix4x3 *upper = &matrices[chain[_vr_arm_upper]], *lower = &matrices[chain[_vr_arm_lower]];
	real_matrix4x3 const *hand = &matrices[chain[_vr_arm_wrist]];
	float upper_length = (float)fabs(skeleton->bind[chain[_vr_arm_lower]].position.x) * hand->scale;
	float lower_length = (float)fabs(skeleton->bind[chain[_vr_arm_wrist]].position.x) * hand->scale;
	float winding = vr_arms_winding(hand), share, bend[3], wrist[3], elbow[3], line[3], out[3], along[3], inside[3];
	float thumb[3], turned[3], across[3], turn[4], angle, step;
	int axis, k;

	/* the elbow's way: down and out as it hangs, back from where the hand
	points (the wrist then less bent), and away from the thumb's side (the
	forearm then less wrung) */
	for (axis = 0; axis < 3; axis++)
	{
		bend[axis] = 0.0f;
		for (k = 0; k < 3; k++)
		{
			bend[axis] += body[axis][k] * (hanging[k] - hand->forward.n[k] * VR_ARMS_ELBOW_BENT -
				hand->up.n[k] * VR_ARMS_ELBOW_WRUNG);
		}
	}
	share = side->elbow_valid ? vr_arms_share((float)seconds, VR_ARMS_ELBOW_EASE) : 1.0f;
	for (axis = 0; axis < 3; axis++)
		side->elbow[axis] += (bend[axis] - side->elbow[axis]) * share;
	side->elbow_valid = TRUE;
	for (k = 0; k < 3; k++)
		bend[k] = body[0][k] * side->elbow[0] + body[1][k] * side->elbow[1] + body[2][k] * side->elbow[2];
	memcpy(wrist, hand->position.n, sizeof(wrist));
	if (vr_arm_elbow(shoulder, wrist, upper_length, lower_length, bend, elbow) < 0)
	{
		side->elbow_valid = side->twist_valid = FALSE;
		return;
	}
	/* (the elbow's way off the line of the arm: the crook's is the other) */
	for (k = 0; k < 3; k++)
	{
		line[k] = wrist[k] - shoulder[k];
		out[k] = elbow[k] - shoulder[k];
	}
	if (!vr_arms_normalize(line) || !vr_arms_square_to(out, line))
		return;

	/* the upper arm: from the shoulder to the elbow, its up in the crook */
	for (k = 0; k < 3; k++)
	{
		along[k] = elbow[k] - shoulder[k];
		inside[k] = -out[k];
	}
	if (!vr_arms_set_axes(upper, along, inside, winding))
		return;
	memcpy(upper->position.n, shoulder, sizeof(shoulder[0]) * 3);
	upper->scale = hand->scale;

	/* the forearm: from the elbow to the wrist. The hand, taken without its
	bend at the wrist, is turned about it by so much from the crook */
	for (k = 0; k < 3; k++)
		along[k] = wrist[k] - elbow[k];
	if (!vr_arms_normalize(along) || !vr_arms_square_to(inside, along))
		return;
	vr_quaternion_between(hand->forward.n, along, turn);
	vr_rotate(turn, hand->up.n, thumb);
	vr_arms_cross(along, inside, across);
	angle = (float)atan2(vr_arms_dot(thumb, across), vr_arms_dot(thumb, inside));
	if (side->twist_valid)
	{
		angle = (float)side->twist + vr_wrap_angle(angle - (float)side->twist);
		/* (no arm turns so far: it came from elsewhere) */
		if (fabs(angle) > VR_ARMS_TWIST_MOST)
			angle = vr_wrap_angle(angle);
	}
	side->twist = angle;
	share = side->twist_valid ? vr_arms_share((float)seconds, VR_ARMS_TWIST_EASE) : 1.0f;
	step = (angle * VR_ARMS_TWIST_SHARE - (float)side->taken) * share;
	if (side->twist_valid)
	{
		float most = seconds > 0.0f ? VR_ARMS_TWIST_SPEED * (float)seconds : 0.0f;

		step = PIN(step, -most, most);
	}
	side->taken += step;
	side->twist_valid = TRUE;
	for (k = 0; k < 3; k++)
		turned[k] = inside[k] * (float)cos(side->taken) + across[k] * (float)sin(side->taken);
	if (!vr_arms_set_axes(lower, along, turned, winding))
		return;
	memcpy(lower->position.n, elbow, sizeof(elbow));
	lower->scale = hand->scale;
}

/* how much of a bone, from its end `from` toward `to`, is drawn: to where it
comes too near an eye. It is a little shorter already where it only nears
one, so that it is never there and then gone */
static float vr_arms_clear(
	float const from[3],
	float const to[3],
	float const eyes[2][3])
{
	float way[3], length, drawn = 1.0f;
	int eye, k;

	for (k = 0; k < 3; k++)
		way[k] = to[k] - from[k];
	length = (float)sqrt(vr_arms_dot(way, way));
	if (!(length > 1e-6f))
		return 1.0f;
	for (eye = 0; eye < 2; eye++)
	{
		int step;

		for (step = 0; step <= VR_ARMS_CLEAR_STEPS; step++)
		{
			float along = (float)step / VR_ARMS_CLEAR_STEPS, off[3], apart, left;

			for (k = 0; k < 3; k++)
				off[k] = from[k] + way[k] * along - eyes[eye][k];
			apart = (float)sqrt(vr_arms_dot(off, off)) / VR_UNITS_PER_METRE;
			left = along + (apart - VR_ARMS_EYE_NEAR) / VR_ARMS_EYE_CLEAR;
			drawn = MIN(drawn, MAX(left, along));
		}
	}
	return drawn;
}

/* a bone's node drawn short: what is left of it, `drawn`, ends at `end`, and
is as much slighter (its plates, drawn as wide on a bone cut short, are discs
across the view) */
static void vr_arms_shorten(
	real_matrix4x3 *bone,
	float const end[3],
	float drawn)
{
	int k;

	for (k = 0; k < 3; k++)
		bone->position.n[k] = end[k] + (bone->position.n[k] - end[k]) * drawn;
	bone->scale *= drawn;
}

/* an arm whose hand is at the face (a scope at the eye, a hand over a
shoulder) ends before the eyes: from the wrist, whose hand is whole and where
it is, the forearm goes as far as it is clear of them, closed there, the arm
above it gathered to that end */
static void vr_arms_clear_eyes(
	struct vr_arms_skeleton const *skeleton,
	real_matrix4x3 *matrices,
	short arm,
	float const eyes[2][3])
{
	short const *chain = skeleton->bones[arm];
	real_matrix4x3 *upper = &matrices[chain[_vr_arm_upper]], *lower = &matrices[chain[_vr_arm_lower]];
	real_matrix4x3 const *hand = &matrices[chain[_vr_arm_wrist]];
	float forearm, above;
	int k;

	forearm = vr_arms_clear(hand->position.n, lower->position.n, eyes);
	above = MIN(vr_arms_clear(lower->position.n, upper->position.n, eyes),
		MAX((forearm - VR_ARMS_UPPER_GONE) / (1.0f - VR_ARMS_UPPER_GONE), 0.0f));
	if (above < 1.0f)
	{
		vr_arms_shorten(upper, lower->position.n, above);
		for (k = 0; k < 3; k++)
			upper->position.n[k] += (hand->position.n[k] - lower->position.n[k]) * (1.0f - forearm);
	}
	if (forearm < 1.0f)
		vr_arms_shorten(lower, hand->position.n, forearm);
}

/* `value` on its way to `target` (0 or 1), there in VR_ARMS_BLEND seconds */
static real vr_arms_toward(
	real value,
	boolean target,
	real seconds)
{
	real step = (seconds > 0.0f && seconds < 0.1f ? seconds : 0.1f) / VR_ARMS_BLEND;

	return target ? MIN(1.0f, value + step) : MAX(0.0f, value - step);
}

/* a turn's start and end eased (the way between the hand's two places) */
static float vr_arms_smooth(
	real t)
{
	return (float)(t * t * (3.0f - 2.0f * t));
}

/* ---------- public code */

void vr_arms_reset(
	void)
{
	memset(vr_arms.sides, 0, sizeof(vr_arms.sides));
	/* (another map's tags may lie where the last one's did) */
	memset(vr_arms.skeletons, 0, sizeof(vr_arms.skeletons));
	vr_arms.body_valid = FALSE;
	vr_arms.off_on_weapon = 1.0f;
	vr_arms.main_free = 0.0f;
	vr_arms.off_holds = 0.0f;
}

void vr_arms_body(
	real_vector3d const *head_forward,
	real heading,
	real seconds,
	float forward[3])
{
	real head_yaw = vr_yaw_of(head_forward->n, vr_arms.body_valid ? vr_arms.body_yaw + heading : heading);
	real local = vr_wrap_angle(head_yaw - heading), turned;

	if (!vr_arms.body_valid)
	{
		vr_arms.body_yaw = local;
		vr_arms.body_valid = TRUE;
	}
	turned = vr_wrap_angle(local - vr_arms.body_yaw);
	if (turned > VR_ARMS_BODY_TURN)
		vr_arms.body_yaw = vr_wrap_angle(vr_arms.body_yaw + turned - VR_ARMS_BODY_TURN);
	else if (turned < -VR_ARMS_BODY_TURN)
		vr_arms.body_yaw = vr_wrap_angle(vr_arms.body_yaw + turned + VR_ARMS_BODY_TURN);
	/* (within that it comes round after the head slowly, as a body does; not
	to a head looking steeply down or up, whose yaw says little: a player
	looking at the feet has the body as it was) */
	else if (fabs(head_forward->k) < VR_ARMS_BODY_STEEP && seconds > 0.0f)
		vr_arms.body_yaw = vr_wrap_angle(vr_arms.body_yaw + turned * MIN(seconds / VR_ARMS_BODY_EASE, 1.0f));
	forward[0] = (float)cos(vr_arms.body_yaw + heading);
	forward[1] = (float)sin(vr_arms.body_yaw + heading);
	forward[2] = 0.0f;
}

boolean vr_arms_model_palms(
	real_matrix4x3 const *matrices,
	short count,
	struct animation_graph *graph,
	struct model *hands,
	real_point3d *weapon,
	real_point3d *off)
{
	struct vr_arms_skeleton const *skeleton = graph ? vr_arms_skeleton_get(graph, hands, count) : NULL;
	short arm;
	int k;

	if (!skeleton)
		return FALSE;
	for (arm = 0; arm < NUMBER_OF_VR_ARMS; arm++)
	{
		real_matrix4x3 const *wrist = &matrices[skeleton->bones[arm][_vr_arm_wrist]];
		real_point3d *position = arm == _vr_arm_weapon ? weapon : off;
		float palm[3], offset[3];

		vr_arms_palm(skeleton, arm, palm);
		vr_arms_vector_out(wrist, palm, offset);
		for (k = 0; k < 3; k++)
			position->n[k] = wrist->position.n[k] + offset[k] * wrist->scale;
	}
	return TRUE;
}

short vr_arms_neutral(
	real_matrix4x3 *matrices,
	struct model *hands)
{
	struct vr_arms_skeleton const *skeleton = hands ? vr_arms_skeleton_get(NULL, hands, (short)hands->nodes.count) :
		NULL;
	short index;

	if (!skeleton)
		return 0;
	for (index = 0; index < skeleton->count; index++)
	{
		vr_arms_attach(skeleton->parents[index] == NONE ? global_identity4x3 : &matrices[skeleton->parents[index]],
			&skeleton->bind[index], &matrices[index]);
	}
	return skeleton->count;
}

boolean vr_arms_known(
	struct model *hands)
{
	return hands && vr_arms_skeleton_get(NULL, hands, (short)hands->nodes.count) != NULL;
}

boolean vr_arms_hand_alone(
	real_matrix4x3 *matrices,
	struct model *hands,
	boolean left,
	struct vr_arms_hand const *hand,
	real_point3d const *wrist_place,
	real size)
{
	struct vr_arms_skeleton const *skeleton = hands ? vr_arms_skeleton_get(NULL, hands, (short)hands->nodes.count) :
		NULL;
	short arm = left ? _vr_arm_off : _vr_arm_weapon, index;
	struct vr_arms_side side;
	real_matrix4x3 wrist = *global_identity4x3;
	real_vector3d away;

	if (!skeleton || !vr_arms_free_wrist(skeleton, arm, hand, &wrist))
		return FALSE;
	wrist.position = *wrist_place;
	csmemset(&side, 0, sizeof(side));
	side.squeeze = hand->squeeze;
	side.index = hand->index;
	side.thumb = hand->thumb;
	side.index_off = hand->index_off;
	csmemcpy(side.thumb_over, hand->thumb_over, sizeof(side.thumb_over));
	for (index = 0; index < skeleton->count; index++)
	{
		matrices[index] = wrist;
		matrices[index].scale = VR_ARMS_ALONE_HIDDEN;
	}
	vr_arms_free_hand(skeleton, matrices, arm, &wrist, &side, FALSE, matrices);
	/* (larger or smaller, about the wrist) */
	for (index = 0; index < skeleton->count; index++)
	{
		if (skeleton->hand_of[index] == arm)
		{
			vector_from_points3d(wrist_place, &matrices[index].position, &away);
			point_from_line3d(wrist_place, &away, size, &matrices[index].position);
			matrices[index].scale *= size;
		}
	}
	return TRUE;
}

void vr_arms_pose(
	real_matrix4x3 *matrices,
	short count,
	struct animation_graph *graph,
	struct model *hands,
	struct vr_arms_pose const *pose)
{
	struct vr_arms_skeleton const *skeleton = vr_arms_skeleton_get(graph, hands, count);
	real_matrix4x3 free_hand[MAXIMUM_NODES_PER_ANIMATION], wrist;
	float body[3][3], neck[3], shoulder[3], between[3], hanging[3], eyes[2][3], across[3];
	short arm;
	int axis;

	if (!skeleton)
		return;
	/* the other hand: on the weapon, at its controller, or between (none
	while that arm is not drawn: as it was) */
	if (!pose->off_hidden)
	{
		vr_arms.off_on_weapon = vr_arms_toward(vr_arms.off_on_weapon, pose->off_on_weapon || !pose->off.valid,
			pose->seconds);
		vr_arms.off_holds = pose->hold ? vr_arms_toward(vr_arms.off_holds, pose->off_holds, pose->seconds) : 0.0f;
	}
	/* (each hand holds a weapon: the two weapons' arms are posed one after
	the other, neither hand bare) */
	if (graph)
		vr_arms.main_free = vr_arms_toward(vr_arms.main_free, pose->main_bare, pose->seconds);

	/* the shoulders, either side of the neck */
	for (axis = 0; axis < 3; axis++)
		body[0][axis] = pose->body_forward.n[axis];
	body[1][0] = body[0][1];
	body[1][1] = -body[0][0];
	body[1][2] = 0.0f;
	body[2][0] = body[2][1] = 0.0f;
	body[2][2] = 1.0f;
	for (axis = 0; axis < 3; axis++)
	{
		neck[axis] = pose->head.n[axis] - (pose->head_forward.n[axis] * VR_ARMS_NECK_BACK +
			pose->head_up.n[axis] * VR_ARMS_NECK_DOWN) * VR_UNITS_PER_METRE;
		between[axis] = neck[axis] - (body[0][axis] * VR_ARMS_SHOULDER_BACK + body[2][axis] * VR_ARMS_SHOULDER_DOWN) *
			VR_UNITS_PER_METRE;
	}
	vr_arms_cross(pose->head_forward.n, pose->head_up.n, across);
	for (axis = 0; axis < 3; axis++)
	{
		eyes[0][axis] = pose->head.n[axis] + across[axis] * VR_ARMS_EYE_HALF * VR_UNITS_PER_METRE;
		eyes[1][axis] = pose->head.n[axis] - across[axis] * VR_ARMS_EYE_HALF * VR_UNITS_PER_METRE;
	}
	if (skeleton->shoulders != NONE)
		memcpy(matrices[skeleton->shoulders].position.n, between, sizeof(between));

	for (arm = 0; arm < NUMBER_OF_VR_ARMS; arm++)
	{
		/* (the weapon's arm on the weapon's hand's side) */
		boolean right = (arm == _vr_arm_weapon) != (pose->main_left != FALSE);
		struct vr_arms_side *side = &vr_arms.sides[right ? _vr_side_right : _vr_side_left];
		float outward = right ? 1.0f : -1.0f, on_weapon;
		struct vr_arms_hand hand;

		if (arm == _vr_arm_off && pose->off_hidden)
			continue;
		if (arm == _vr_arm_off)
		{
			on_weapon = graph ? vr_arms_smooth(vr_arms.off_on_weapon) : 0.0f;
			hand = pose->off;
		}
		else
		{
			on_weapon = graph ? 1.0f - vr_arms_smooth(vr_arms.main_free) : 0.0f;
			hand = pose->main;
		}
		vr_arms_fingers_update(side, &hand, pose->seconds);
		if (arm == _vr_arm_weapon && on_weapon > 0.0f)
			vr_arms_lift_fingers(skeleton, matrices, arm, side);
		wrist = matrices[skeleton->bones[arm][_vr_arm_wrist]];
		if (on_weapon < 1.0f && hand.valid && vr_arms_free_wrist(skeleton, arm, &hand, &wrist))
		{
			vr_arms_free_hand(skeleton, matrices, arm, &wrist, side,
				arm == _vr_arm_weapon && pose->weapon_stays, free_hand);
			if (arm == _vr_arm_off && vr_arms.off_holds > 0.0f)
			{
				real_matrix4x3 closed[MAXIMUM_NODES_PER_ANIMATION];
				short index;

				for (index = 0; index < skeleton->count; index++)
				{
					if (skeleton->hand_of[index] == arm)
						vr_arms_attach(&wrist, &pose->hold[index], &closed[index]);
				}
				vr_arms_blend_hand(skeleton, arm, free_hand, closed, vr_arms_smooth(vr_arms.off_holds));
			}
			vr_arms_blend_hand(skeleton, arm, matrices, free_hand, 1.0f - on_weapon);
		}
		for (axis = 0; axis < 3; axis++)
		{
			shoulder[axis] = between[axis] + body[1][axis] * outward * VR_ARMS_SHOULDER_SIDE * VR_UNITS_PER_METRE;
			/* (the elbow down, out to the side and a little back) */
			hanging[axis] = body[1][axis] * outward * 0.56f - body[0][axis] * 0.16f - body[2][axis] * 0.81f;
		}
		vr_arms_reach(skeleton, matrices, arm, side, shoulder, hanging, body, pose->seconds);
		if (!pose->seated)
			vr_arms_clear_eyes(skeleton, matrices, arm, (float const (*)[3])eyes);
	}
}

short vr_arms_off_hand(
	struct animation_graph *graph,
	struct model *hands,
	short count,
	boolean *of_hand,
	short *parents)
{
	struct vr_arms_skeleton const *skeleton = graph ? vr_arms_skeleton_get(graph, hands, count) : NULL;
	short index;

	if (!skeleton)
		return NONE;
	for (index = 0; index < count; index++)
	{
		of_hand[index] = skeleton->hand_of[index] == _vr_arm_off;
		parents[index] = skeleton->parents[index];
	}
	return skeleton->bones[_vr_arm_off][_vr_arm_wrist];
}

boolean vr_arms_forearm(
	real_matrix4x3 const *matrices,
	short count,
	struct animation_graph *graph,
	struct model *hands,
	boolean off,
	real_matrix4x3 *forearm)
{
	struct vr_arms_skeleton const *skeleton = vr_arms_skeleton_get(graph, hands, count);
	short const *chain;

	if (!skeleton)
		return FALSE;
	chain = skeleton->bones[off ? _vr_arm_off : _vr_arm_weapon];
	*forearm = matrices[chain[_vr_arm_lower]];
	forearm->position = matrices[chain[_vr_arm_wrist]].position;
	/* (as large as the hand, one drawn short too) */
	forearm->scale = matrices[chain[_vr_arm_wrist]].scale;
	return TRUE;
}

short vr_arms_weapon_hand(
	struct animation_graph *graph,
	struct model *hands,
	short count,
	short *parents)
{
	struct vr_arms_skeleton const *skeleton = vr_arms_skeleton_get(graph, hands, count);
	short index;

	if (!skeleton)
		return NONE;
	for (index = 0; index < count; index++)
		parents[index] = skeleton->parents[index];
	return skeleton->bones[_vr_arm_weapon][_vr_arm_wrist];
}

void vr_arms_from_orientations(
	real_orientation const *orientations,
	short const *parents,
	short count,
	real_matrix4x3 *matrices)
{
	short index;

	for (index = 0; index < count; index++)
	{
		real_matrix4x3 local;

		matrix4x3_from_orientation(&local, &orientations[index]);
		vr_arms_attach(parents[index] == NONE ? global_identity4x3 : &matrices[parents[index]], &local,
			&matrices[index]);
	}
}

void vr_arms_animated(
	struct animation *animation,
	short frame,
	short const *parents,
	short count,
	real_matrix4x3 *matrices)
{
	real_orientation orientations[MAXIMUM_NODES_PER_ANIMATION];

	animation_get_node_orientations(NULL, animation, frame, orientations);
	vr_arms_from_orientations(orientations, parents, count, matrices);
}

char const *vr_arms_graph_node_name(
	struct animation_graph *graph,
	short index)
{
	return vr_arms_node_get(graph, index)->name;
}

static void vr_arms_hide(
	real_matrix4x3 *matrices,
	short count,
	struct vr_arms_skeleton const *skeleton,
	short arm)
{
	real_point3d at;
	short upper, index;
	boolean under[MAXIMUM_NODES_PER_ANIMATION];

	if (!skeleton)
		return;
	/* (every node of it gathered to a point at its shoulder, of no size:
	its triangles have none) */
	upper = skeleton->bones[arm][_vr_arm_upper];
	at = matrices[upper].position;
	for (index = 0; index < count; index++)
	{
		short parent = skeleton->parents[index];

		under[index] = index == upper || (parent != NONE && under[parent]);
		if (under[index])
		{
			matrices[index].scale = 0.0f;
			matrices[index].position = at;
		}
	}
}

void vr_arms_hide_other(
	real_matrix4x3 *matrices,
	short count,
	struct animation_graph *graph,
	struct model *hands)
{
	vr_arms_hide(matrices, count, graph ? vr_arms_skeleton_get(graph, hands, count) : NULL, _vr_arm_off);
}

void vr_arms_hide_hand(
	real_matrix4x3 *matrices,
	short count,
	struct model *hands,
	boolean left)
{
	vr_arms_hide(matrices, count, vr_arms_skeleton_get(NULL, hands, count), left ? _vr_arm_off : _vr_arm_weapon);
}

#endif
