/*
VR_GAIT.C

The headsets' players' legs at their own pace. The game's running animations
go on a frame a tick, whatever the unit covers: right for the pad's full
stick, the only pace they were made for (a rifle's 1.5 world units a cycle of
20 ticks), and nobody saw their own feet. A headset's player sees them, and
their shadow's: at half a stick the feet slid 48 cm a step, on a diagonal 64,
running with the arms 16.

So the moving animation is a cycle gone through by the ground covered: as
much of it a tick as the way gone is of the stride. Faster than its own pace
the legs go faster. Slower, the steps are shorter as well as slower, as a
runner's are: not the pose's bones but its feet, each as much nearer the
body's place along the way it goes (vr_body.c), so that the foot that bears
stays where it is on the ground at any pace. A run so slowed is no walk, and
the graph has one (the marines' at ease, "alert", 1.4 metres a second): up to
a brisk pace the legs walk, and back, they walk so backwards.

The way gone is told from the way the body faces, and one of the four
animations (ahead, back, left, right) is the nearest to it; the legs are
turned the rest of the way under the body, so that the feet go where the unit
goes. The turn and the shorter steps are the drawing's (network_vr_body.c),
as the body's way is.

A foot falls, and its step is heard (bipeds.c), as the cycle passes the frame
the animation says it falls at: each once, at any pace. The cycle starts at
the left foot's fall in every animation, so that a change from one to another
keeps the step; and as the right one's is not at the same part of all, the
feet are waited for in turn.

Only the hips and the legs are posed so, and only on foot; every other unit's
animations are the game's.
*/
#include "cseries.h"
#include "math/real_math.h"
#include "game/game.h"
#include "models/models.h"
#include "models/model_animation_definitions.h"
#include "models/model_definitions.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "network_distributed.h"
#include "network_vr_body.h"
#include "vehicle_riding_bipeds.h"
#include "vr_body.h"
#include "vr_gait.h"
#include <math.h>

/* source/units/units.c */
struct animation *unit_weapon_class_base_animation(struct model *model, struct animation_graph *animation_graph,
	struct animation_graph_weapon_class *weapon_class, short slot);
void unit_node_orientations_blend(short node_count, struct real_orientation const *from, struct real_orientation const *to,
	real fraction, struct real_orientation *result);
boolean unit_node_is_at_or_below(struct model *model, short node_index, short ancestor_index);
/* port/linux/game/render_interpolation.c */
real render_interpolation_fraction(void);

/* ---------- constants */

/* slower than this the unit stands (world units a tick: 0.2 metres a second) */
#define VR_GAIT_STANDS 0.002f
/* the most a cycle goes, of the animation's own pace */
#define VR_GAIT_MOST 1.6f
/* a stride less than this (world units a cycle) is none: an animation that
does not say how far it goes */
#define VR_GAIT_STRIDE_LEAST 0.1f
/* a walk becomes a run past this much of its own pace (2.4 metres a second),
and a run a walk under this (2.0); from one to the other goes this part a
tick */
#define VR_GAIT_RUNS 1.7f
#define VR_GAIT_WALKS 1.4f
#define VR_GAIT_CHANGES 0.2f
/* the part of a walk's cycle a foot bears */
#define VR_GAIT_STANCE 0.6f
/* an animation is kept until the way is this far from its own (radians: 57
degrees, 12 past the middle) */
#define VR_GAIT_KEEPS 1.0f
/* the part of the way the legs' turn, and their steps' length, go in a tick */
#define VR_GAIT_TURNS 0.35f

struct vr_gait
{
	long unit_index;
	/* the tick it last went on, and the cycle: from the left foot's fall to
	its next */
	long tick;
	real cycle;
	/* the foot that fell in it, and the one that falls next is the right */
	short fell;
	boolean right_next;
	/* walking, and how much of the pose is the run's */
	boolean walks;
	real running;
	/* the tick before and now: the legs' turn, how much they move, how much
	shorter the steps are, and which way they go (the world's, level) */
	real turn[2];
	real moving[2];
	real less[2];
	real_vector3d way;
	boolean rides;
};

static struct vr_gait vr_gaits[MAXIMUM_TRACKED_PLAYERS];

/* ---------- private code */

/* a headset's player's unit on foot: its gait, and the way its body faces;
NULL for any other */
static struct vr_gait *vr_gait_get(
	long unit_index,
	real_vector3d *forward,
	real *size)
{
	struct unit_datum *unit;
	struct vr_gait *gait;

	if (!network_vr_bodies() || !network_vr_body_way(unit_index, forward, size))
		return NULL;
	unit = unit_get(unit_index);
	if (unit->unit.player_index == NONE || unit->unit.animation.seat_index == NONE)
		return NULL;
	gait = &vr_gaits[DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) % MAXIMUM_TRACKED_PLAYERS];
	if (gait->unit_index != unit_index || gait->tick > game_time_get())
	{
		csmemset(gait, 0, sizeof(*gait));
		gait->unit_index = unit_index;
		gait->fell = VR_GAIT_NO_FALL;
		gait->way = *forward;
	}
	return gait;
}

static boolean vr_gait_moves(
	short state)
{
	return state == _unit_state_move_front || state == _unit_state_move_back || state == _unit_state_move_left ||
		state == _unit_state_move_right;
}

/* a moving state's own way, from ahead (radians, to the left) */
static real vr_gait_way(
	short state)
{
	return state == _unit_state_move_left ? _pi / 2.0f : state == _unit_state_move_right ? -_pi / 2.0f :
		state == _unit_state_move_back ? _pi : 0.0f;
}

/* how fast the unit goes, level (world units a tick), along what, and which
way from the way its body faces */
static real vr_gait_speed(
	long unit_index,
	real_vector3d const *forward,
	real_vector3d *along,
	real *way)
{
	real speed;

	/* (over the deck it rides) */
	biped_riding_relative_velocity(unit_index, along);
	along->k = 0.0f;
	speed = normalize3d(along);
	if (speed < VR_GAIT_STANDS)
		return 0.0f;
	*way = (real)atan2(along->j * forward->i - along->i * forward->j, along->i * forward->i + along->j * forward->j);
	return speed;
}

/* the unit's graph, model and weapon class; FALSE for none */
static boolean vr_gait_class(
	struct unit_datum *unit,
	struct animation_graph **graph,
	struct model **model,
	struct animation_graph_weapon_class **weapon_class)
{
	struct unit_definition *definition = unit_definition_get(unit->definition_index);
	struct animation_graph_unit_seat *seat;

	if (definition->object.animation_graph.index == NONE || definition->object.model.index == NONE)
		return FALSE;
	*graph = animation_graph_definition_get(definition->object.animation_graph.index);
	*model = model_definition_get(definition->object.model.index);
	seat = TAG_BLOCK_GET_ELEMENT(&(*graph)->unit_seats, unit->unit.animation.seat_index, struct animation_graph_unit_seat);
	*weapon_class = TAG_BLOCK_GET_ELEMENT(&seat->weapon_classes, unit->unit.animation.weapon_index,
		struct animation_graph_weapon_class);
	return (*model)->nodes.count > 0 && (*model)->nodes.count <= MAXIMUM_NODES_PER_MODEL;
}

/* the animation of a moving state; NULL if the class has none that fits */
static struct animation *vr_gait_animation(
	struct unit_datum *unit,
	short state)
{
	struct animation_graph *graph;
	struct model *model;
	struct animation_graph_weapon_class *weapon_class;
	struct animation *animation;

	if (!vr_gait_class(unit, &graph, &model, &weapon_class))
		return NULL;
	animation = unit_weapon_class_base_animation(model, graph, weapon_class,
		state == _unit_state_move_front ? _unit_weapon_class_animation_moving_front :
		state == _unit_state_move_back ? _unit_weapon_class_animation_moving_back :
		state == _unit_state_move_left ? _unit_weapon_class_animation_moving_left :
		_unit_weapon_class_animation_moving_right);
	return animation && animation->frame_count > 1 ? animation : NULL;
}

/* the graph's walk, of which only the legs matter, for a unit that stands and
goes ahead or back; NULL for none */
static struct animation *vr_gait_walk(
	struct unit_datum *unit,
	short state)
{
	struct animation_graph *graph;
	struct model *model;
	struct animation_graph_weapon_class *weapon_class;
	struct animation *animation;
	short seat_index, class_index;

	if ((state != _unit_state_move_front && state != _unit_state_move_back) ||
		unit->unit.animation.base_seat_index == _unit_base_seat_crouch ||
		!vr_gait_class(unit, &graph, &model, &weapon_class))
	{
		return NULL;
	}
	for (seat_index = 0; seat_index < graph->unit_seats.count; seat_index++)
	{
		struct animation_graph_unit_seat *seat =
			TAG_BLOCK_GET_ELEMENT(&graph->unit_seats, seat_index, struct animation_graph_unit_seat);

		if (_stricmp(seat->label, "alert"))
			continue;
		for (class_index = 0; class_index < seat->weapon_classes.count; class_index++)
		{
			animation = unit_weapon_class_base_animation(model, graph,
				TAG_BLOCK_GET_ELEMENT(&seat->weapon_classes, class_index, struct animation_graph_weapon_class),
				_unit_weapon_class_animation_moving_front);
			if (animation && animation->frame_count > 1)
				return animation;
		}
	}
	return NULL;
}

/* how far a cycle of an animation goes over the ground (world units): the sum
of its frames' own moves; for one that has them at none, what the game's
others of its kind go */
static real vr_gait_stride(
	struct animation const *animation,
	short state,
	boolean crouched)
{
	real x = 0.0f, y = 0.0f, stride;
	short frame;

	if (animation->frame_info_type == 1)
	{
		for (frame = 0; frame < animation->frame_count; frame++)
		{
			real_vector2d moved;

			animation_frame_get_xy_translation(animation, frame, &moved);
			x += moved.i;
			y += moved.j;
		}
	}
	stride = square_root(x * x + y * y);
	if (stride > VR_GAIT_STRIDE_LEAST)
		return stride;
	return state == _unit_state_move_front ? (crouched ? 0.9f : 1.5f) :
		state == _unit_state_move_back ? (crouched ? 0.65f : 1.34f) : crouched ? 0.6f : 1.34f;
}

/* a pose of the cycle, between two frames; backwards, from the left foot's
rising to its fall */
static void vr_gait_pose(
	struct model *model,
	struct animation *animation,
	real cycle,
	boolean backwards,
	struct real_orientation *orientations)
{
	struct real_orientation frames[2][MAXIMUM_NODES_PER_MODEL];
	real at = (backwards ? 1.0f + VR_GAIT_STANCE - cycle : cycle) * animation->frame_count +
		animation->private_left_foot_frame_index;
	long frame = (long)at;

	animation_get_node_orientations(model, animation, (short)(frame % animation->frame_count), frames[0]);
	animation_get_node_orientations(model, animation, (short)((frame + 1) % animation->frame_count), frames[1]);
	unit_node_orientations_blend(model->nodes.count, frames[0], frames[1], at - frame, orientations);
}

/* ---------- code */

short vr_gait_state(
	long unit_index,
	short desired_state)
{
	static short const states[] = { _unit_state_move_front, _unit_state_move_left, _unit_state_move_back, _unit_state_move_right };
	real_vector3d forward, along;
	struct unit_datum *unit;
	real way, off, size, nearest = 2.0f * _pi;
	short index, state = desired_state;

	if (!vr_gait_moves(desired_state) || !vr_gait_get(unit_index, &forward, &size) ||
		vr_gait_speed(unit_index, &forward, &along, &way) <= 0.0f)
	{
		return desired_state;
	}
	unit = unit_get(unit_index);
	if (vr_gait_moves(unit->unit.animation.state) &&
		fabs(vr_body_angle(way - vr_gait_way(unit->unit.animation.state))) < VR_GAIT_KEEPS)
	{
		return unit->unit.animation.state;
	}
	for (index = 0; index < 4; index++)
	{
		off = (real)fabs(vr_body_angle(way - vr_gait_way(states[index])));
		if (off < nearest && vr_gait_animation(unit, states[index]))
		{
			nearest = off;
			state = states[index];
		}
	}
	return state;
}

boolean vr_gait_update(
	long unit_index)
{
	real_vector3d forward, along;
	real size;
	struct vr_gait *gait = vr_gait_get(unit_index, &forward, &size);
	struct unit_datum *unit;
	struct animation *run, *walk;
	real speed, stride, own, pace, way, right, turn = 0.0f, moving = 0.0f, less = 0.0f;
	short state;

	if (!gait)
		return FALSE;
	unit = unit_get(unit_index);
	state = unit->unit.animation.state;
	run = vr_gait_moves(state) ? vr_gait_animation(unit, state) : NULL;
	gait->tick = game_time_get();
	/* (nor as a moving animation begins, at its first frame) */
	gait->fell = VR_GAIT_NO_FALL;
	gait->less[0] = gait->less[1];
	gait->turn[0] = gait->turn[1];
	gait->moving[0] = gait->moving[1];
	if (run)
	{
		speed = vr_gait_speed(unit_index, &forward, &along, &way);
		if (speed > 0.0f)
		{
			real_vector3d const *velocity = &unit->object.translational_velocity;

			gait->way = along;
			gait->rides = fabs(velocity->i - along.i * speed) + fabs(velocity->j - along.j * speed) > VR_GAIT_STANDS;
			turn = vr_body_angle(way - vr_gait_way(state));
			moving = 1.0f;
		}
		else
			turn = gait->turn[1];
		/* (a smaller player's steps are as much smaller) */
		walk = vr_gait_walk(unit, state);
		if (walk)
		{
			stride = vr_gait_stride(walk, state, FALSE) * size;
			gait->walks = speed * walk->frame_count < stride * (gait->walks ? VR_GAIT_RUNS : VR_GAIT_WALKS);
		}
		else
			gait->walks = FALSE;
		if (!gait->walks)
			stride = vr_gait_stride(run, state, unit->unit.animation.base_seat_index == _unit_base_seat_crouch) * size;
		gait->running += ((gait->walks ? 0.0f : 1.0f) - gait->running) * VR_GAIT_CHANGES;
		own = stride / (gait->walks ? walk : run)->frame_count;
		pace = MIN(speed / own, VR_GAIT_MOST);
		/* (a walker's step and its time each by the root of the pace; a
		runner's more by the step) */
		if (pace < 1.0f)
			less = 1.0f - (gait->walks ? square_root(pace) : square_root(pace * square_root(pace)));
		gait->less[1] += (less - gait->less[1]) * VR_GAIT_TURNS;
		if (gait->less[1] < 0.95f)
			gait->cycle += pace * own / (stride * (1.0f - gait->less[1]));
		/* (backwards a foot falls where it rises: the right as long after the
		left as the left after the right) */
		right = gait->walks ? (real)(walk->private_right_foot_frame_index - walk->private_left_foot_frame_index) /
			walk->frame_count * (state == _unit_state_move_back ? -1.0f : 1.0f) :
			(real)(run->private_right_foot_frame_index - run->private_left_foot_frame_index) / run->frame_count;
		right -= (real)floor(right);
		if (gait->cycle >= (gait->right_next ? right : 1.0f))
		{
			gait->fell = gait->right_next ? 1 : 0;
			gait->right_next = !gait->right_next;
		}
		gait->cycle -= (real)floor(gait->cycle);
		unit->object.animation.state.frame_index = (short)(((long)(gait->cycle * run->frame_count) +
			run->private_left_foot_frame_index) % run->frame_count);
	}
	else
		gait->less[1] += (0.0f - gait->less[1]) * VR_GAIT_TURNS;
	gait->turn[1] += vr_body_angle(turn - gait->turn[1]) * VR_GAIT_TURNS;
	gait->moving[1] += (moving - gait->moving[1]) * VR_GAIT_TURNS;
	return run != NULL;
}

short vr_gait_footfall(
	long unit_index)
{
	real_vector3d forward;
	real size;
	struct vr_gait const *gait = vr_gait_get(unit_index, &forward, &size);

	/* (the last tick's: the steps are heard before the animation goes on) */
	return !gait ? NONE : game_time_get() - gait->tick <= 1 ? gait->fell : VR_GAIT_NO_FALL;
}

void vr_gait_legs(
	long unit_index,
	struct real_orientation *node_orientations)
{
	real_vector3d forward;
	real size;
	struct vr_gait const *gait = vr_gait_get(unit_index, &forward, &size);
	struct real_orientation walking[MAXIMUM_NODES_PER_MODEL], running[MAXIMUM_NODES_PER_MODEL], legs[MAXIMUM_NODES_PER_MODEL];
	struct unit_datum *unit;
	struct animation_graph *graph;
	struct model *model;
	struct animation_graph_weapon_class *weapon_class;
	struct animation *run, *walk;
	short state, spine, node;

	if (!gait)
		return;
	unit = unit_get(unit_index);
	state = unit->unit.animation.state;
	if (!vr_gait_moves(state) || !(run = vr_gait_animation(unit, state)) || !vr_gait_class(unit, &graph, &model, &weapon_class))
		return;
	spine = model_find_node(unit_definition_get(unit->definition_index)->object.model.index, "bip01 spine");
	if (spine == NONE)
		return;
	walk = gait->running < 0.99f ? vr_gait_walk(unit, state) : NULL;
	vr_gait_pose(model, run, gait->cycle, FALSE, walk ? running : legs);
	if (walk)
	{
		vr_gait_pose(model, walk, gait->cycle, state == _unit_state_move_back, walking);
		unit_node_orientations_blend(model->nodes.count, walking, running, gait->running < 0.01f ? 0.0f : gait->running, legs);
	}
	for (node = 0; node < model->nodes.count; node++)
	{
		if (!unit_node_is_at_or_below(model, node, spine))
			node_orientations[node] = legs[node];
	}
}

void vr_gait_drawn(
	long unit_index,
	struct vr_gait_steps *steps)
{
	real_vector3d forward;
	real size;
	struct vr_gait const *gait = vr_gait_get(unit_index, &forward, &size);
	real fraction = render_interpolation_fraction();

	csmemset(steps, 0, sizeof(*steps));
	if (!gait)
		return;
	steps->turn = gait->turn[0] + vr_body_angle(gait->turn[1] - gait->turn[0]) * fraction;
	steps->moving = gait->moving[0] + (gait->moving[1] - gait->moving[0]) * fraction;
	steps->less = gait->less[0] + (gait->less[1] - gait->less[0]) * fraction;
	steps->way = gait->way;
	steps->rides = gait->rides;
}
