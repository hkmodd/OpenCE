/* The headsets' players' bodies, drawn as their players stand (vr_body.c
poses them): this machine's own player's, which casts their shadow and shows
in a mirror, from the headset's and the hands' places this very frame
(vr_view.c); and in a VR server's game the others', as their machines send
theirs (network_vr.c keeps each player's latest). Only the drawing changes:
as a frame is drawn, a copy of the body's pose (blended between the ticks,
render_interpolation.c) is posed again, and the body's hit boxes, markers and
shots stay the game's.

- What a body holds is moved from the game's hand to the hand that holds it,
  the left one of a left-handed player: a weapon lies along the way its
  player points it.
- Hands bare (every weapon put away at the shoulders) hold nothing: the
  weapon the game still has in them is not drawn.
- The body is as tall as its player: their own standing height for this
  machine's (network_vr_body_own), the height another's head settles at.
- Its feet are where the game's animation puts them, this machine's player's
  turned the way their body faces (network_vr_body_own_turn).

In a vehicle or a turret, dead, or without a pose, the body is as the game
poses it. */
#include "cseries.h"
#include "math/real_math.h"
#include "game/game.h"
#include "game/players.h"
#include "models/model_definitions.h"
#include "objects/objects.h"
#include "units/biped_definitions.h"
#include "units/bipeds.h"
#include "units/units.h"
#include "network_distributed.h"
#include "network_vr.h"
#include "network_vr_body.h"
#include "dual_wield.h"
#include "vr_body.h"
#include "vr_gait.h"
#include "vr_feet.h"
#include "halo_vr.h"
#include <math.h>

/* port/linux/game/render_interpolation.c */
real_matrix4x3 *render_interpolation_object_node_matrices(long object_index);
real render_interpolation_fraction(void);

/* the bodies and what they hold posed in one frame, and their nodes */
#define NETWORK_VR_BODY_OBJECTS 32
#define NETWORK_VR_BODY_NODES VR_BODY_NODES
/* the most a body is turned from its head (radians: 35 degrees, as this
machine's own, vr_arms.c) */
#define NETWORK_VR_BODY_NECK_TURN 0.61f
/* a body's size: the least and the most (of the model's) */
#define NETWORK_VR_BODY_SIZE_LEAST 0.7f
#define NETWORK_VR_BODY_SIZE_MOST 1.3f
/* another player's standing eyes: lower than this part of them is a crouch,
not their height, which rises to the head in a third of a second and comes
down to it in ten (a share a tick) */
#define NETWORK_VR_BODY_CROUCHED 0.85f
#define NETWORK_VR_BODY_RISES 0.1f
#define NETWORK_VR_BODY_SETTLES 0.0033f
/* a stance is found over this long (seconds): a stride's sway of the hips is
none */
#define NETWORK_VR_BODY_STANCE_TIME 0.4f
/* what bare hands do not hold, drawn so small */
#define NETWORK_VR_BODY_HIDDEN 0.001f

/* an object posed in a frame: its nodes as the game posed them (a body's:
what it holds moves by them) and as drawn */
struct network_vr_body_object
{
	long object_index;
	long frame;
	short node_count;
	boolean body;
	real_matrix4x3 game[NETWORK_VR_BODY_NODES];
	real_matrix4x3 nodes[NETWORK_VR_BODY_NODES];
};

/* this machine's player's body this frame */
struct network_vr_body_own
{
	long unit_index;
	struct network_vr_pose pose;
	real_vector3d forward;
	real eyes_height;
	real seconds;
	/* the way the game has the unit face at the last tick and the one before
	(radians), the tick (NONE: none yet), and the pose's stance */
	real facing[2];
	long tick;
	real stance;
	/* the pose found, for the legs */
	struct vr_body_target target;
	boolean target_valid;
	real_matrix4x3 legs[NETWORK_VR_BODY_NODES];
};

/* how high another player's eyes stand */
struct network_vr_body_height
{
	long unit_index;
	long tick;
	real eyes;
};

static struct network_vr_body_object network_vr_body_objects[NETWORK_VR_BODY_OBJECTS];
static struct network_vr_body_own network_vr_body_own = { NONE };
static struct network_vr_body_height network_vr_body_heights[MAXIMUM_TRACKED_PLAYERS];
/* how large each player was drawn last (0: not yet) */
static real network_vr_body_sizes[MAXIMUM_TRACKED_PLAYERS];

/* the pose a unit's body is drawn by (NULL: the game's) */
static struct network_vr_pose const *network_vr_body_pose_get(
	long unit_index,
	struct unit_datum const *unit)
{
	if (unit_index == network_vr_body_own.unit_index)
		return &network_vr_body_own.pose;
	return unit->unit.player_index == NONE ? NULL : network_vr_pose_get(unit->unit.player_index);
}

/* the way a head faces, level: its forward's, or, looking far up or down, the
way its top leans; FALSE for none */
static boolean network_vr_body_head_way(
	struct network_vr_pose const *pose,
	real_vector3d *way)
{
	real top = (real)-pose->head_forward.k;

	way->i = pose->head_forward.i + pose->head_up.i * top;
	way->j = pose->head_forward.j + pose->head_up.j * top;
	way->k = 0.0f;
	return normalize3d(way) > 0.0f;
}

/* another player's body's way: as the game has it, within a neck's turn of
the head's */
static void network_vr_body_turned(
	struct network_vr_pose const *pose,
	real_vector3d const *facing,
	real_vector3d *way)
{
	real_vector3d head;
	real turn, yaw;

	way->i = facing->i;
	way->j = facing->j;
	way->k = 0.0f;
	if (normalize3d(way) <= 0.0f)
		vector3d_from_angle(way, 0.0f);
	if (!network_vr_body_head_way(pose, &head))
		return;
	yaw = (real)atan2(head.j, head.i);
	turn = vr_body_angle((real)atan2(way->j, way->i) - yaw);
	if (fabs(turn) > NETWORK_VR_BODY_NECK_TURN)
		vector3d_from_angle(way, yaw + (turn > 0.0f ? NETWORK_VR_BODY_NECK_TURN : -NETWORK_VR_BODY_NECK_TURN));
}

/* how high another player's eyes stand (world units), learnt from their
head's height while neither they nor their unit crouches */
static real network_vr_body_eyes_height(
	long unit_index,
	struct unit_datum const *unit,
	real head,
	real standing)
{
	struct network_vr_body_height *height =
		&network_vr_body_heights[DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) % MAXIMUM_TRACKED_PLAYERS];
	long tick = game_time_get();

	if (height->unit_index != unit_index || tick < height->tick || !(height->eyes > 0.0f))
	{
		/* (a new body: the player's height is kept, if there was one) */
		if (!(height->eyes > 0.0f) || tick < height->tick)
			height->eyes = standing;
		height->unit_index = unit_index;
		height->tick = tick;
	}
	for (; height->tick < tick; height->tick++)
	{
		if (tick - height->tick > 300)
			height->tick = tick - 300;
		if (head > height->eyes)
			height->eyes += (head - height->eyes) * NETWORK_VR_BODY_RISES;
		else if (head > height->eyes * NETWORK_VR_BODY_CROUCHED)
			height->eyes += (head - height->eyes) * NETWORK_VR_BODY_SETTLES;
		height->eyes = PIN(height->eyes, standing * NETWORK_VR_BODY_SIZE_LEAST, standing * NETWORK_VR_BODY_SIZE_MOST);
	}
	return height->eyes;
}

/* how far this machine's player's legs are turned from where the game's
animation has them to square with the way the body faces (radians, to the
left): the game's facing blended between its ticks as the pose is, and, as
far as they stand, the pose's stance (a rifle's has the left foot ahead) taken
off, found over a while */
static real network_vr_body_own_turn(
	struct vr_body_model const *bones,
	struct unit_datum const *unit,
	real_matrix4x3 const *game,
	real moving)
{
	struct network_vr_body_own *own = &network_vr_body_own;
	real yaw = (real)atan2(unit->object.forward.j, unit->object.forward.i);
	real_vector3d facing;
	real stance, share;
	long tick = game_time_get();
	boolean first = own->tick == NONE;

	if (tick != own->tick)
	{
		own->facing[0] = first ? yaw : own->facing[1];
		own->facing[1] = yaw;
		own->tick = tick;
	}
	yaw = own->facing[0] + vr_body_angle(own->facing[1] - own->facing[0]) * render_interpolation_fraction();
	vector3d_from_angle(&facing, yaw);
	stance = vr_body_stance(bones, game, &facing);
	share = own->seconds / NETWORK_VR_BODY_STANCE_TIME;
	own->stance = first ? stance : own->stance + (stance - own->stance) * PIN(share, 0.0f, 1.0f);
	return vr_body_angle((real)atan2(own->forward.j, own->forward.i) - yaw + own->stance * (1.0f - moving));
}

/* a body posed again by its player's pose (nodes as the game posed them,
in the copy); FALSE: as the game poses it */
static boolean network_vr_body_pose(
	long unit_index,
	struct unit_datum const *unit,
	struct network_vr_pose const *pose,
	real_matrix4x3 const *own_nodes,
	struct network_vr_body_object *posed)
{
	struct biped_definition const *definition = biped_definition_get(((struct object_datum const *)unit)->definition_index);
	boolean own = unit_index == network_vr_body_own.unit_index;
	struct vr_body_model const *bones;
	struct vr_body_target target;
	real_point3d places;
	struct vr_gait_steps steps;
	real_point3d soles[NUMBER_OF_VR_BODY_SIDES][NUMBER_OF_VR_SOLE_ENDS];
	real standing, eyes;
	short side;

	if (!definition || definition->object.model.index == NONE ||
		!(bones = vr_body_model_get(definition->object.model.index, posed->node_count)))
	{
		return FALSE;
	}
	csmemset(&target, 0, sizeof(target));
	/* (the body where it is drawn; the pose's places are from the unit's:
	another's from where it is drawn, this machine's from where it was as they
	were taken, this frame) */
	target.origin.x = unit->object.position.x + posed->game[0].position.x - own_nodes[0].position.x;
	target.origin.y = unit->object.position.y + posed->game[0].position.y - own_nodes[0].position.y;
	target.origin.z = unit->object.position.z + posed->game[0].position.z - own_nodes[0].position.z;
	places = own ? unit->object.position : target.origin;
	point_from_line3d(&places, &pose->head, 1.0f, &target.eyes);
	target.head_forward = pose->head_forward;
	target.head_up = pose->head_up;
	standing = definition->biped.standing_camera_height;
	eyes = own ? network_vr_body_own.eyes_height :
		network_vr_body_eyes_height(unit_index, unit, pose->head.k, standing);
	target.size = standing > 0.0f && eyes > 0.0f ?
		PIN(eyes / standing, NETWORK_VR_BODY_SIZE_LEAST, NETWORK_VR_BODY_SIZE_MOST) : 1.0f;
	network_vr_body_sizes[DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) % MAXIMUM_TRACKED_PLAYERS] = target.size;
	/* (the legs go the way the unit goes, under a body that faces its own:
	vr_gait.c) */
	vr_gait_drawn(unit_index, &steps);
	target.step_way = steps.way;
	target.step_less = steps.less;
	if (own)
	{
		target.forward = network_vr_body_own.forward;
		target.legs_turn = network_vr_body_own_turn(bones, unit, posed->game, steps.moving) + steps.turn;
		vector3d_from_angle(&target.legs_forward, (real)atan2(target.forward.j, target.forward.i) + steps.turn);
	}
	else
	{
		network_vr_body_turned(pose, &unit->object.forward, &target.forward);
		vector3d_from_angle(&target.legs_forward, (real)atan2(unit->object.forward.j, unit->object.forward.i) -
			vr_body_stance(bones, posed->game, &unit->object.forward) + steps.turn);
		target.legs_turn = steps.turn;
	}
	for (side = 0; side < NUMBER_OF_VR_BODY_SIDES; side++)
	{
		target.hands[side] = TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + side) != 0;
		point_from_line3d(&places, &pose->hands[side], 1.0f, &target.grips[side]);
		target.grip_forwards[side] = pose->hand_forwards[side];
		target.grip_ups[side] = pose->hand_ups[side];
	}
	/* (a foot that bears stays where it came down) */
	vr_body_soles(bones, &target, posed->game, soles);
	vr_feet_hold((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index), unit_index, game_time_get(),
		render_interpolation_fraction(), &target.origin, soles, steps.moving > 0.5f && !steps.rides, target.foot_shift);
	/* (on a foe's vehicle: vr_board.c) */
	if (own && vr_board_legs(unit_index, &target.hips.x, (float (*)[3])target.feet, (float (*)[3])target.knees,
		&target.legs_forward.i))
	{
		target.astride = TRUE;
		target.legs_forward.k = 0.0f;
		normalize3d(&target.legs_forward);
		target.legs_turn = (real)atan2(target.legs_forward.j, target.legs_forward.i) -
			(real)atan2(unit->object.forward.j, unit->object.forward.i) +
			vr_body_stance(bones, posed->game, &unit->object.forward);
		target.step_less = 0.0f;
	}
	if (!vr_body_pose(bones, &target, posed->game, posed->nodes))
		return FALSE;
	if (own)
	{
		vr_helmet_bare(unit_index, bones->head, posed->nodes);
		network_vr_body_own.target = target;
		network_vr_body_own.target_valid = TRUE;
	}
	return TRUE;
}

/* what a posed body holds, moved with the node it is held at; with a hand,
to the hand that holds it, its size its own; hidden, too small to see */
static boolean network_vr_body_held(
	struct unit_datum const *unit,
	struct network_vr_pose const *pose,
	struct network_vr_body_object const *body,
	short node_index,
	boolean hidden,
	struct network_vr_body_object *posed)
{
	struct object_definition *definition =
		object_definition_get(((struct object_datum const *)unit)->definition_index);
	struct vr_body_model const *bones = vr_body_model_get(definition->object.model.index, body->node_count);
	real_matrix4x3 from, to, inverse, moved;
	short index, side;

	if (!bones || node_index < 0 || node_index >= body->node_count)
		return FALSE;
	/* (the weapon in hand, and the one in the other: dual_wield.c) */
	side = node_index == bones->arms[_vr_body_right][_vr_body_end] ? _vr_body_right :
		node_index == bones->arms[_vr_body_left][_vr_body_end] ? _vr_body_left : NONE;
	if (side != NONE)
	{
		if (side == _vr_body_left)
			dual_wield_origin(posed->object_index, &posed->game[0], &from);
		else
			vr_body_palm(bones, side, body->game, &from);
		vr_body_palm(bones, (short)(TEST_FLAG(pose->flags, _network_vr_pose_left_handed_bit) ?
			_vr_body_left + _vr_body_right - side : side), body->nodes, &to);
	}
	else
	{
		from = body->game[node_index];
		to = body->nodes[node_index];
	}
	from.scale = to.scale = 1.0f;
	matrix4x3_inverse(&from, &inverse);
	matrix4x3_multiply(&to, &inverse, &moved);
	for (index = 0; index < posed->node_count; index++)
	{
		matrix4x3_multiply(&moved, &posed->game[index], &posed->nodes[index]);
		if (hidden)
		{
			posed->nodes[index].position = to.position;
			posed->nodes[index].scale = NETWORK_VR_BODY_HIDDEN;
		}
	}
	return TRUE;
}

/* this frame's copy of an object (NULL: none free) */
static struct network_vr_body_object *network_vr_body_object_get(
	long object_index,
	long frame,
	boolean *found)
{
	short index, free_index = NONE;

	for (index = 0; index < NETWORK_VR_BODY_OBJECTS; index++)
	{
		struct network_vr_body_object *posed = &network_vr_body_objects[index];

		if (posed->frame == frame && posed->object_index == object_index)
		{
			*found = TRUE;
			return posed;
		}
		if (free_index == NONE && posed->frame != frame)
			free_index = index;
	}
	*found = FALSE;
	return free_index != NONE ? &network_vr_body_objects[free_index] : NULL;
}

/* another's hands drawn with their fingers: the body's own are not */
static void network_vr_body_hands_hidden(
	struct unit_datum const *unit,
	struct network_vr_pose const *pose,
	struct network_vr_body_object *posed)
{
	struct vr_body_model const *bones = vr_body_model_get(
		object_definition_get(((struct object_datum const *)unit)->definition_index)->object.model.index, posed->node_count);
	short side;

	for (side = 0; bones && side < NUMBER_OF_VR_BODY_SIDES; side++)
	{
		if (network_vr_hand_shown(pose, side, &unit->object.position))
			posed->nodes[bones->arms[side][_vr_body_end]].scale = NETWORK_VR_BODY_HIDDEN;
	}
}

boolean network_vr_bodies(void)
{
	return network_vr_body_own.unit_index != NONE || network_vr_poses_kept();
}

/* the unit on foot and alive of a headset's player: their pose; NULL for any
other */
static struct network_vr_pose const *network_vr_body_on_foot(
	long unit_index,
	struct unit_datum const *unit)
{
	return unit && unit->object.type == _object_type_biped && unit->object.parent_object_index == NONE &&
		!TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ? network_vr_body_pose_get(unit_index, unit) : NULL;
}

boolean network_vr_body_bare(
	long unit_index)
{
	struct network_vr_pose const *pose = network_vr_bodies() ? network_vr_body_on_foot(unit_index,
		(struct unit_datum const *)object_try_and_get(unit_index)) : NULL;

	return pose && TEST_FLAG(pose->flags, _network_vr_pose_bare_bit) != 0;
}

boolean network_vr_body_hides(
	long object_index)
{
	struct object_datum const *object = network_vr_bodies() ? object_try_and_get(object_index) : NULL;
	struct unit_datum const *unit;

	if (!object || object->object.type != _object_type_weapon || !network_vr_body_bare(object->object.parent_object_index))
		return FALSE;
	unit = (struct unit_datum const *)object_try_and_get(object->object.parent_object_index);
	return VALID_INDEX(unit->unit.current_weapon_index, MAXIMUM_WEAPONS_PER_UNIT) &&
		unit->unit.weapon_object_indices[unit->unit.current_weapon_index] == object_index;
}

boolean network_vr_body_way(
	long unit_index,
	real_vector3d *forward,
	real *size)
{
	struct unit_datum const *unit = (struct unit_datum const *)object_try_and_get(unit_index);

	if (!network_vr_bodies() || !network_vr_body_on_foot(unit_index, unit))
		return FALSE;
	*size = network_vr_body_sizes[DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) % MAXIMUM_TRACKED_PLAYERS];
	if (!(*size > 0.0f))
		*size = 1.0f;
	*forward = unit_index == network_vr_body_own.unit_index ? network_vr_body_own.forward : unit->object.forward;
	forward->k = 0.0f;
	return normalize3d(forward) > 0.0f;
}

boolean network_vr_body_hand_hidden(
	long unit_index,
	short side)
{
	struct unit_datum const *unit = (struct unit_datum const *)object_try_and_get(unit_index);
	real_matrix4x3 const *nodes = network_vr_bodies() && network_vr_body_on_foot(unit_index, unit) ?
		render_interpolation_object_node_matrices(unit_index) : NULL;
	long model_index = nodes ?
		object_definition_get(((struct object_datum const *)unit)->definition_index)->object.model.index : NONE;
	struct vr_body_model const *bones = model_index != NONE ?
		vr_body_model_get(model_index, (short)(unit->object.node_matrices.size / sizeof(real_matrix4x3))) : NULL;

	return bones && nodes[bones->arms[side][_vr_body_end]].scale == NETWORK_VR_BODY_HIDDEN;
}

boolean network_vr_body_forearm(
	long unit_index,
	short side,
	real_matrix4x3 *forearm)
{
	struct unit_datum const *unit = (struct unit_datum const *)object_try_and_get(unit_index);
	struct network_vr_pose const *pose = network_vr_bodies() ? network_vr_body_on_foot(unit_index, unit) : NULL;
	struct vr_body_model const *bones;
	real_matrix4x3 const *nodes;
	real_matrix4x3 palm;
	real_vector3d forward, up;
	long model_index;
	short count;

	if (!pose || !TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + side))
		return FALSE;
	model_index = object_definition_get(((struct object_datum const *)unit)->definition_index)->object.model.index;
	count = (short)(unit->object.node_matrices.size / sizeof(real_matrix4x3));
	nodes = render_interpolation_object_node_matrices(unit_index);
	if (!nodes || model_index == NONE || !(bones = vr_body_model_get(model_index, count)))
		return FALSE;
	vr_body_palm(bones, side, nodes, &palm);
	*forearm = nodes[bones->arms[side][_vr_body_end]];
	vector_from_points3d(&nodes[bones->arms[side][_vr_body_lower]].position, &forearm->position, &forward);
	if (normalize3d(&forward) == 0.0f)
		return FALSE;
	point_from_line3d((real_point3d const *)&palm.up, &forward, -dot_product3d(&palm.up, &forward), (real_point3d *)&up);
	if (normalize3d(&up) == 0.0f)
		return FALSE;
	forearm->forward = forward;
	forearm->up = up;
	cross_product3d(&up, &forward, &forearm->left);
	forearm->scale = network_vr_body_sizes[DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) % MAXIMUM_TRACKED_PLAYERS];
	if (!(forearm->scale > 0.0f))
		forearm->scale = 1.0f;
	return TRUE;
}

void network_vr_body_own_set(
	long unit_index,
	struct network_vr_pose const *pose,
	real_vector3d const *forward,
	real eyes_height,
	real seconds)
{
	struct network_vr_body_own *own = &network_vr_body_own;
	short index;

	/* (a body posed earlier in the frame, by the last one's pose, again) */
	if (own->unit_index != NONE || unit_index != NONE)
	{
		for (index = 0; index < NETWORK_VR_BODY_OBJECTS; index++)
			network_vr_body_objects[index].frame = NONE;
	}
	if (unit_index != own->unit_index)
		own->tick = NONE;
	own->target_valid = FALSE;
	own->unit_index = unit_index;
	if (unit_index == NONE)
		return;
	own->pose = *pose;
	own->forward = *forward;
	own->eyes_height = eyes_height;
	own->seconds = seconds;
}

real_matrix4x3 const *network_vr_body_own_legs(
	long unit_index,
	real_point3d const *neck)
{
	struct network_vr_body_own *own = &network_vr_body_own;
	struct object_datum *object = object_try_and_get(unit_index);
	struct network_vr_body_object *body;
	struct vr_body_model const *bones;
	struct vr_body_target target;
	boolean found;
	short index;

	if (unit_index == NONE || unit_index != own->unit_index || !object || !own->target_valid)
		return NULL;
	for (index = 0, found = FALSE, body = NULL; index < NETWORK_VR_BODY_OBJECTS && !found; index++)
	{
		body = &network_vr_body_objects[index];
		found = body->frame != NONE && body->object_index == unit_index && body->node_count > 0;
	}
	if (!found || !(bones = vr_body_model_get(
		object_definition_get(object->definition_index)->object.model.index, body->node_count)))
	{
		return NULL;
	}
	target = own->target;
	target.neck_given = TRUE;
	target.neck = *neck;
	return vr_body_pose(bones, &target, body->game, own->legs) ? own->legs : NULL;
}

real_matrix4x3 *network_vr_body_node_matrices(
	long object_index,
	real_matrix4x3 *nodes,
	long frame)
{
	struct object_datum *object = object_try_and_get(object_index);
	struct network_vr_body_object *posed;
	struct unit_datum const *unit;
	struct network_vr_pose const *pose;
	real_matrix4x3 *own_nodes;
	long count, unit_index = object_index;
	boolean found;

	if (!object)
		return nodes;
	/* (a body on foot, its player's; or what such a body holds) */
	if (object->object.type != _object_type_biped)
	{
		unit_index = object->object.parent_object_index;
		if (unit_index == NONE)
			return nodes;
	}
	unit = (struct unit_datum const *)object_try_and_get(unit_index);
	pose = network_vr_body_on_foot(unit_index, unit);
	if (!pose)
		return nodes;
	posed = network_vr_body_object_get(object_index, frame, &found);
	if (found)
		return posed->node_count ? posed->nodes : nodes;
	if (!posed)
		return nodes;
	own_nodes = (real_matrix4x3 *)object_header_block_get(object_index, &object->object.node_matrices);
	count = object->object.node_matrices.size / (long)sizeof(real_matrix4x3);
	posed->object_index = object_index;
	posed->frame = frame;
	posed->node_count = 0;
	posed->body = object->object.type == _object_type_biped;
	if (count <= 0 || count > NETWORK_VR_BODY_NODES)
		return nodes;
	csmemcpy(posed->game, nodes ? nodes : own_nodes, count * sizeof(real_matrix4x3));
	csmemcpy(posed->nodes, posed->game, count * sizeof(real_matrix4x3));
	posed->node_count = (short)count;
	if (posed->body)
	{
		if (!network_vr_body_pose(unit_index, unit, pose, own_nodes, posed))
			posed->node_count = 0;
		else if (unit_index != network_vr_body_own.unit_index)
			network_vr_body_hands_hidden(unit, pose, posed);
	}
	else
	{
		/* (moved as the body's node it is held at moved: the body's copy
		posed first) */
		struct network_vr_body_object *body;

		render_interpolation_object_node_matrices(unit_index);
		body = network_vr_body_object_get(unit_index, frame, &found);
		if (!found || !body->body || !body->node_count ||
			!network_vr_body_held(unit, pose, body, object->object.parent_node_index, network_vr_body_hides(object_index), posed))
		{
			posed->node_count = 0;
		}
	}
	return posed->node_count ? posed->nodes : nodes;
}
