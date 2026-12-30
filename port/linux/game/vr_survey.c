/*
VR_SURVEY.C

What the headset makes of a map's weapons and vehicles (debug.vr_survey, for
tools/vr_survey.py). A custom map brings weapons nobody posed for a hand: the
headset learns of each where its barrel is, where it is held and where the
other hand goes, from its first-person model and its animations (vr_view.c's
vr_weapon_learn_posed, vr_weapon_places.c). Here every weapon of the map is put
in both hands of a test game's player (debug.network_test "local:",
debug.vr_simulate), one kind after another, as the game gives a weapon, and
after a moment a line of the log says what was learnt and how it stands
against the model as it is drawn: how far the shot of each trigger leaves from
the muzzle and from the barrel's way, in either hand (the game's own ray,
weapon_get_projectile_ray), whether the hand holds something of the weapon,
and where the muzzle lies on it. Then the player is put in every seat of every
vehicle, let down beside where they stood: where the eyes are, whether the
vehicle's own body shuts the view, which controls the hands may take and where
its gun points.

Nothing of it runs in a game that is played.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "cache/cache_files.h"
#include "game/game.h"
#include "game/players.h"
#include "interface/first_person_weapons.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "models/model_animation_definitions.h"
#include "models/model_definitions.h"
#include "render/render_cameras.h"
#include "objects/objects.h"
#include "tag_files/tag_groups.h"
#include "physics/collisions.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "units/vehicle_datum.h"
#include "units/vehicle_definitions.h"
#include "units/vehicles.h"
#include "cutscene/cinematics.h"
#include "main/main.h"
#include "dual_wield.h"
#include "halo_vr.h"
#include "vr_arms.h"
#include "vr_magazine.h"
#include "vr_rest.h"
#include "vr_survey.h"
#include "vr_weapon_drawn.h"
#include "vr_weapon_places.h"

#include <math.h>
#include <string.h>

/* port/linux/src/port_config.c */
char const *config_string(char const *name);

void platform_log(char const *format, ...);
int config_boolean(char const *name);

/* the game's units in a metre (vr_view.c) */
#define VR_SURVEY_METRE (1.0f / 3.048f)
/* a vehicle that has stopped (world units a tick: 2 cm) */
#define VR_SURVEY_STOPPED 0.0066f
#define VR_SURVEY_WEAPONS 512
#define VR_SURVEY_VEHICLES 128
/* a vehicle's place beside the player (world units), and the ways looked */
#define VR_SURVEY_BESIDE 4.0f
#define VR_SURVEY_SIDES 8
/* the ticks from a weapon's coming to the other hand's taking it, and to the
line that says what was made of them; and the most it waits to be drawn */
#define VR_SURVEY_TAKE 5
#define VR_SURVEY_TELL 14
#define VR_SURVEY_LOOK 75
#define VR_SURVEY_DRAWN 150
/* a seat's: after its getting in, whose animation is over by then or never,
and what the vehicle came down */
#define VR_SURVEY_STOPS 160
#define VR_SURVEY_SETTLED 40
#define VR_SURVEY_ENTERS 90
#define VR_SURVEY_LANDS 20

static struct
{
	short count, next;
	long tags[VR_SURVEY_WEAPONS];
	boolean begun, told;
	/* the tick the weapon came, and the last seen; the ticks it was not drawn */
	long since, now;
	short undrawn;
	long weapons[2];
	/* the vehicles after them: the tags, the one before the player, the seat,
	and where the player stood */
	short vehicle_count, vehicle, seat;
	long vehicle_tags[VR_SURVEY_VEHICLES];
	long vehicle_index;
	real_point3d stood;
	/* the tick its getting in was over */
	long seated;
} vr_survey;

/* debug.vr_survey: "" none, "all" every one, else only the weapons and vehicles
whose tags' names have one of these in them, each held for a while to be
looked at */
static boolean vr_survey_asked(
	long definition_index)
{
	char const *asked = config_string("debug.vr_survey"), *name = tag_get_name(definition_index);
	char part[64];

	if (!strcmp(asked, "all"))
		return TRUE;
	while (*asked)
	{
		size_t length = strcspn(asked, ",");

		if (length && length < sizeof(part))
		{
			memcpy(part, asked, length);
			part[length] = 0;
			if (strstr(name, part))
				return TRUE;
		}
		asked += length + (asked[length] == ',');
	}
	return FALSE;
}

/* a new game: the map's weapons listed, those a player can hold (with a
first-person model and its animations) */
static void vr_survey_begin(
	void)
{
	struct tag_iterator iterator;
	long tag_index;
	short without = 0;

	memset(&vr_survey, 0, sizeof(vr_survey));
	vr_survey.begun = TRUE;
	vr_survey.weapons[0] = vr_survey.weapons[1] = NONE;
	tag_iterator_new(&iterator, WEAPON_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&iterator)) != NONE)
	{
		struct weapon_interface_definition const *drawn =
			&weapon_definition_get(tag_index)->weapon.interface_definition;

		if (drawn->first_person_model.index == NONE || drawn->first_person_animations.index == NONE)
			without++;
		else if (vr_survey.count < VR_SURVEY_WEAPONS && vr_survey_asked(tag_index))
			vr_survey.tags[vr_survey.count++] = tag_index;
	}
	tag_iterator_new(&iterator, VEHICLE_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&iterator)) != NONE && vr_survey.vehicle_count < VR_SURVEY_VEHICLES)
	{
		if (vr_survey_asked(tag_index))
			vr_survey.vehicle_tags[vr_survey.vehicle_count++] = tag_index;
	}
	vr_survey.vehicle = NONE;
	vr_survey.vehicle_index = NONE;
	platform_log("vr survey: %d weapons, %d more never held, %d vehicles", (int)vr_survey.count, (int)without,
		(int)vr_survey.vehicle_count);
}

static void vr_survey_empty(
	long unit_index)
{
	short slot;

	dual_wield_end(unit_index);
	unit_delete_all_weapons(unit_index);
	for (slot = 0; slot < 2; slot++)
		vr_survey.weapons[slot] = NONE;
}

static void vr_survey_give(
	long unit_index,
	long tag_index)
{
	short slot;

	for (slot = 0; slot < 2; slot++)
	{
		struct object_placement_data data;
		long weapon_index;

		object_placement_data_new(&data, tag_index, NONE);
		data.position = object_get(unit_index)->object.position;
		weapon_index = object_new(&data);
		if (weapon_index != NONE && !unit_add_weapon_to_inventory(unit_index, weapon_index, TRUE))
		{
			object_delete(weapon_index);
			weapon_index = NONE;
		}
		vr_survey.weapons[slot] = weapon_index;
	}
}

/* a point of the weapon's, from its camera (LOCAL's metres), in the world */
static void vr_survey_place(
	struct vr_survey_hand const *hand,
	float const from[3],
	real_point3d *place)
{
	real_vector3d left;

	cross_product3d(&hand->camera_up, &hand->camera_forward, &left);
	point_from_line3d(&hand->camera, &hand->camera_forward, -from[2] * VR_SURVEY_METRE, place);
	point_from_line3d(place, &left, -from[0] * VR_SURVEY_METRE, place);
	point_from_line3d(place, &hand->camera_up, from[1] * VR_SURVEY_METRE, place);
}

/* the lines of a hand's weapon */
static void vr_survey_tell(
	long unit_index,
	boolean other)
{
	short weapon = other ? FIRST_PERSON_WEAPON_OTHER_HAND : 0, trigger;
	long weapon_index = other ? dual_wield_weapon(unit_index) :
		unit_inventory_get_weapon(unit_index, unit_get(unit_index)->unit.current_weapon_index);
	struct weapon_definition *definition;
	struct vr_survey_hand hand;
	struct object_marker marker;
	real_point3d palm, off_palm;
	real_point3d foremost;
	real_point3d const *of[3];
	real_vector3d ahead;
	real away[3] = { -VR_SURVEY_METRE, -VR_SURVEY_METRE, -VR_SURVEY_METRE }, muzzle_ahead = 0.0f, front = 0.0f;
	boolean marked, meshed = FALSE;
	char const *side = other ? "other" : "main";
	real_matrix4x3 *matrices, now[MAXIMUM_NODES_PER_ANIMATION], rest[MAXIMUM_NODES_PER_ANIMATION];
	struct render_camera camera;
	short count = 0;

	if (weapon_index == NONE || !object_try_and_get(weapon_index) || !vr_view_survey_hand(other, &hand))
	{
		platform_log("vr survey: %s hand none", side);
		return;
	}
	definition = weapon_definition_get(object_get(weapon_index)->definition_index);
	/* (as it is held at rest, not as it is drawn from its place: a second or
	two sooner for each) */
	matrices = first_person_weapon_get_node_matrices(weapon, &count);
	memset(&camera, 0, sizeof(camera));
	camera.position = hand.camera;
	camera.forward = hand.camera_forward;
	camera.up = hand.camera_up;
	if (!matrices || count <= 0 || count > MAXIMUM_NODES_PER_ANIMATION || !vr_rest_pose(weapon, &camera, rest, count))
		matrices = NULL;
	if (matrices)
	{
		memcpy(now, matrices, sizeof(*now) * count);
		memcpy(matrices, rest, sizeof(*rest) * count);
	}
	marked = first_person_weapon_get_marker_by_name(weapon_index, "primary trigger", &marker, 1) > 0;
	if (hand.by)
	{
		float off[3];
		short axis;

		for (axis = 0; axis < 3; axis++)
			off[axis] = hand.grip[axis] + hand.off[axis];
		vr_survey_place(&hand, hand.grip, &palm);
		vr_survey_place(&hand, off, &off_palm);
		of[0] = &palm;
		of[1] = &off_palm;
		of[2] = &hand.shot;
		meshed = matrices && vr_weapon_drawn(weapon, weapon_index, matrices, count, of, away, 3, &hand.barrel, &foremost, 1);
		vector_from_points3d(&palm, &hand.shot, &ahead);
		muzzle_ahead = dot_product3d(&ahead, &hand.barrel);
		vector_from_points3d(&palm, meshed ? &foremost : &palm, &ahead);
		front = dot_product3d(&ahead, &hand.barrel);
	}
	if (matrices)
		memcpy(matrices, now, sizeof(*now) * count);
	platform_log("vr survey: %s hand rest %d by %d muzzle %.3f %.3f %.3f along %.3f %.3f %.3f grip %.3f %.3f %.3f "
		"other %d %.3f %.3f %.3f marker %d mesh %d palm-off %.3f other-off %.3f muzzle-off %.3f muzzle-ahead %.3f front %.3f",
		side, (int)(matrices != NULL), hand.by, (double)hand.muzzle[0], (double)hand.muzzle[1], (double)hand.muzzle[2],
		(double)hand.forward[0], (double)hand.forward[1], (double)hand.forward[2], (double)hand.grip[0],
		(double)hand.grip[1], (double)hand.grip[2], (int)hand.off_learnt, (double)hand.off[0], (double)hand.off[1],
		(double)hand.off[2], (int)marked, (int)meshed, (double)(away[0] / VR_SURVEY_METRE),
		(double)(away[1] / VR_SURVEY_METRE), (double)(away[2] / VR_SURVEY_METRE), (double)(muzzle_ahead / VR_SURVEY_METRE),
		(double)(front / VR_SURVEY_METRE));
	/* (each trigger's shot, as the game would make it now) */
	for (trigger = 0; trigger < definition->weapon.triggers.count; trigger++)
	{
		struct weapon_trigger_definition const *of = TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, trigger,
			struct weapon_trigger_definition);
		real_point3d origin;
		real_vector3d forward;
		boolean shoots = weapon_get_projectile_ray(weapon_index, trigger, &origin, &forward);
		real apart = shoots ? distance3d(&origin, &hand.shot) / VR_SURVEY_METRE : 0.0f;
		real drawn = shoots && marked && hand.by == VR_WEAPON_BY_MARKER ? PIN(dot_product3d(&forward, &marker.matrix.forward), -1.0f, 1.0f) : 1.0f;
		real held = shoots ? PIN(dot_product3d(&forward, &hand.barrel), -1.0f, 1.0f) : 1.0f;

		platform_log("vr survey: %s hand trigger %d flags %lx shoots %d from-muzzle %.3f from-marker-way %.1f from-barrel %.1f",
			side, (int)trigger, of->flags, (int)shoots, (double)apart, acos((double)drawn) * 57.29578,
			acos((double)held) * 57.29578);
	}
}

/* what the weapon in hand is, and what else of it the hands use */
static void vr_survey_tell_kind(
	void)
{
	long tag_index = vr_survey.tags[vr_survey.next];
	struct weapon_definition const *definition = weapon_definition_get(tag_index);
	struct animation_graph *graph = first_person_weapon_get_animation_graph(0);
	struct vr_magazine_reload reload;
	short count = 0, magazine;

	first_person_weapon_get_node_matrices(0, &count);
	magazine = graph && count > 0 ? vr_magazine_find(graph, count) : NONE;
	memset(&reload, 0, sizeof(reload));
	vr_magazine_reload(&reload);
	platform_log("vr survey: weapon %s label %.31s flags %lx held %d two %d nodes %d magazine %s reload %d steps %d zoom %d",
		tag_get_name(tag_index), definition->weapon.label, definition->weapon.flags,
		(int)(vr_survey.weapons[0] != NONE), (int)(vr_survey.weapons[1] != NONE), (int)count,
		magazine == NONE ? "-" : vr_arms_graph_node_name(graph, magazine),
		(int)(first_person_weapon_get_reload_animation(0, FALSE) != NULL), (int)reload.steps,
		(int)definition->weapon.zoom_level_count);
}

static boolean vr_survey_outside(
	long object_index)
{
	return TEST_FLAG(object_get(object_index)->object.flags, _object_outside_of_map_bit);
}

/* a vehicle let down beside where the player stood, nothing between and ground
under it if there is such a side. One made in a wall is out of the level: it
never moves, nor does who sits in it, so a long ship is tried on every side;
one over a cliff rolls down it and throws them out */
static long vr_survey_vehicle_new(
	long definition_index,
	long unit_index)
{
	struct object_placement_data data;
	long vehicle_index = NONE;
	short pass, side;

	for (pass = 0; pass < 3; pass++)
	{
		for (side = 0; side < VR_SURVEY_SIDES; side++)
		{
			struct collision_result collision;
			real_point3d from = vr_survey.stood, to = vr_survey.stood, under;

			from.z += 0.6f;
			to.x += VR_SURVEY_BESIDE * (real)cos(side * 2.0f * _pi / VR_SURVEY_SIDES);
			to.y += VR_SURVEY_BESIDE * (real)sin(side * 2.0f * _pi / VR_SURVEY_SIDES);
			to.z += 1.0f;
			under = to;
			under.z -= 3.0f;
			/* (the last pass takes any side) */
			if ((pass < 2 && collision_test_line(_collision_test_for_projectiles_flags, &from, &to, unit_index,
					&collision)) ||
				(pass < 1 && !collision_test_line(_collision_test_for_projectiles_flags, &to, &under, unit_index,
					&collision)))
			{
				continue;
			}
			if (vehicle_index != NONE)
				object_delete_immediately(vehicle_index);
			object_placement_data_new(&data, definition_index, NONE);
			data.position = to;
			vehicle_index = object_new(&data);
			if (vehicle_index != NONE && !vr_survey_outside(vehicle_index))
				return vehicle_index;
		}
	}
	return vehicle_index;
}

/* the next vehicle, let down beside where the player stood; FALSE: no more */
static boolean vr_survey_vehicle_next(
	long unit_index)
{
	if (vr_survey.vehicle_index != NONE)
	{
		if (object_get(unit_index)->object.parent_object_index != NONE)
			unit_exit_seat_end(unit_index);
		object_set_position(unit_index, &vr_survey.stood, NULL, NULL);
		object_delete(vr_survey.vehicle_index);
		vr_survey.vehicle_index = NONE;
	}
	if (++vr_survey.vehicle >= vr_survey.vehicle_count)
		return FALSE;
	vr_survey.vehicle_index = vr_survey_vehicle_new(vr_survey.vehicle_tags[vr_survey.vehicle], unit_index);
	vr_survey.seat = NONE;
	vr_survey.told = TRUE;
	return TRUE;
}

/* the line of the seat the player is in */
static void vr_survey_tell_seat(
	long unit_index)
{
	struct vehicle_datum *vehicle = vehicle_datum_get(vr_survey.vehicle_index);
	struct unit_definition const *definition = unit_definition_get(vehicle->definition_index);
	struct unit_seat const *seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, vr_survey.seat, struct unit_seat);
	struct vr_survey_seat seen;
	struct object_marker marker, head;
	real_matrix4x3 const *root = object_get_node_matrix(vr_survey.vehicle_index, 0);
	real_point3d eye, place = { { 0.0f, 0.0f, 0.0f } }, origin;
	real_vector3d ahead, forward;
	boolean marked = object_get_marker_by_name(vr_survey.vehicle_index, seat->marker_name, &marker, 1) > 0;
	boolean headed = object_get_marker_by_name(unit_index, "head", &head, 1) > 0;
	long weapon_index = unit_inventory_get_weapon(vr_survey.vehicle_index, vehicle->unit.current_weapon_index);
	boolean gun = weapon_index != NONE && weapon_get_projectile_ray(weapon_index, 0, &origin, &forward);
	short ray, shut = 0;

	if (!vr_view_survey_seat(&seen))
	{
		platform_log("vr survey: seat %d %.31s none", (int)vr_survey.seat, seat->label);
		return;
	}
	/* (the eyes are the last frame's, the head this tick's: a vehicle that
	falls went as much as two metres between them) */
	seen.eye.x += vehicle->object.translational_velocity.i;
	seen.eye.y += vehicle->object.translational_velocity.j;
	seen.eye.z += vehicle->object.translational_velocity.k;
	matrix4x3_inverse_transform_point(root, &seen.eye, &eye);
	if (marked)
		matrix4x3_inverse_transform_point(root, &marker.matrix.position, &place);
	/* (how much of the view ahead the vehicle's own body shuts: the rays of a
	fan of 40 degrees each way that meet it within 60 cm) */
	for (ray = 0; ray < 9; ray++)
	{
		struct collision_result collision;
		real yaw = (real)((ray % 3) - 1) * 0.7f, pitch = (real)((ray / 3) - 1) * 0.5f;
		real_vector3d local;

		set_real_vector3d(&local, (real)(cos(yaw) * cos(pitch)), (real)(sin(yaw) * cos(pitch)), (real)sin(pitch));
		matrix4x3_transform_normal(root, &local, &ahead);
		scale_vector3d(&ahead, 0.6f * VR_SURVEY_METRE, &ahead);
		if (collision_test_vector(_collision_test_for_projectiles_flags, &seen.eye, &ahead, unit_index, &collision))
			shut++;
	}
	platform_log("vr survey: seat %d %.31s type %d flags %lx seen %d eye %d %.2f %.2f %.2f seat-marker %d %.2f %.2f %.2f "
		"head-off %.2f shut %d wheel %d sticks %d turret %d held %d gun %d from-hand %.1f from-aim %.1f aim-from-hand %.1f",
		(int)vr_survey.seat, seat->label, (int)seen.type, seat->flags, (int)seen.seen, (int)seen.eye_known,
		(double)(eye.x / VR_SURVEY_METRE), (double)(eye.y / VR_SURVEY_METRE), (double)(eye.z / VR_SURVEY_METRE),
		(int)marked, (double)(place.x / VR_SURVEY_METRE), (double)(place.y / VR_SURVEY_METRE),
		(double)(place.z / VR_SURVEY_METRE),
		headed ? (double)(distance3d(&head.matrix.position, &seen.eye) / VR_SURVEY_METRE) : -1.0, (int)shut,
		(int)seen.wheel, (int)seen.sticks, (int)seen.turret, seen.held, (int)gun,
		gun ? acos((double)PIN(dot_product3d(&forward, &seen.hand), -1.0f, 1.0f)) * 57.29578 : 0.0,
		gun ? acos((double)PIN(dot_product3d(&forward, &unit_get(unit_index)->unit.desired_aiming_vector), -1.0f, 1.0f)) *
			57.29578 : 0.0,
		acos((double)PIN(dot_product3d(&unit_get(unit_index)->unit.desired_aiming_vector, &seen.hand), -1.0f, 1.0f)) *
			57.29578);
}

/* a seat of the same label and flags comes before it */
static boolean vr_survey_seat_again(
	struct unit_definition const *definition,
	short seat_index)
{
	struct unit_seat const *seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat_index, struct unit_seat);
	short index;

	for (index = 0; index < seat_index; index++)
	{
		struct unit_seat const *other = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, index, struct unit_seat);

		if (other->flags == seat->flags && !strcmp(other->label, seat->label))
			return TRUE;
	}
	return FALSE;
}

/* a tick of the vehicles' round; FALSE: it is over */
static boolean vr_survey_vehicles(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct vehicle_datum *vehicle;
	struct unit_definition const *definition;
	long waited = vr_survey.now - vr_survey.since;

	if (vr_survey.vehicle == NONE || vr_survey.vehicle_index == NONE)
	{
		if (vr_survey.vehicle == NONE)
			vr_survey.stood = unit->object.position;
		vr_survey.since = vr_survey.now;
		return vr_survey_vehicle_next(unit_index);
	}
	if (!object_try_and_get(vr_survey.vehicle_index) || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		vr_survey.vehicle_index = NONE;
		return TRUE;
	}
	vehicle = vehicle_datum_get(vr_survey.vehicle_index);
	definition = unit_definition_get(vehicle->definition_index);
	if (vr_survey.seat == NONE)
	{
		if (waited < VR_SURVEY_LANDS)
			return TRUE;
		platform_log("vr survey: vehicle %s seats %ld", tag_get_name(vehicle->definition_index),
			definition->unit.seats.count);
	}
	else if (!vr_survey.told)
	{
		/* (waited for from the end of its getting in) */
		if (waited < VR_SURVEY_ENTERS && (unit->object.parent_object_index == NONE ||
			unit->unit.animation.state == _unit_state_entering_seat))
		{
			vr_survey.seated = vr_survey.now;
		}
		if (vr_survey.now - vr_survey.seated < VR_SURVEY_SETTLED)
			return TRUE;
		/* (nor while it falls or slides: the eyes are the last frame's) */
		if (vr_survey.now - vr_survey.seated < VR_SURVEY_STOPS &&
			magnitude3d(&vehicle->object.translational_velocity) > VR_SURVEY_STOPPED)
		{
			return TRUE;
		}
		if (unit->object.parent_object_index == NONE)
			platform_log("vr survey: seat %d not taken", (int)vr_survey.seat);
		else if (vr_survey_outside(vr_survey.vehicle_index))
			platform_log("vr survey: seat %d outside the level", (int)vr_survey.seat);
		else
			vr_survey_tell_seat(unit_index);
		vr_survey.told = TRUE;
	}
	if (unit->object.parent_object_index != NONE)
		unit_exit_seat_end(unit_index);
	/* (a seat like one before it, by its label and flags, is not sat in again) */
	do
		vr_survey.seat++;
	while (vr_survey.seat < definition->unit.seats.count && vr_survey_seat_again(definition, vr_survey.seat));
	if (vr_survey.seat >= definition->unit.seats.count)
	{
		vr_survey.since = vr_survey.now;
		return vr_survey_vehicle_next(unit_index);
	}
	vr_survey.told = FALSE;
	vr_survey.since = vr_survey.seated = vr_survey.now;
	if (!unit_enter_seat(unit_index, vr_survey.vehicle_index, vr_survey.seat))
	{
		platform_log("vr survey: seat %d refused", (int)vr_survey.seat);
		vr_survey.told = TRUE;
	}
	return TRUE;
}

void vr_survey_update(
	void)
{
	long player_index = local_player_get_player_index(0), unit_index, now = game_time_get();

	if (!config_string("debug.vr_survey")[0] || player_index == NONE)
		return;
	if (now < vr_survey.now)
		vr_survey.begun = FALSE;
	unit_index = player_get(player_index)->unit_index;
	if (now == vr_survey.now || now < TICKS_PER_SECOND || unit_index == NONE)
		return;
	/* (a level that opens with a scene: skipped, the hands not drawn in it) */
	if (cinematic_in_progress())
	{
		if (cinematic_can_be_skipped() && now % TICKS_PER_SECOND == 0)
			main_skip_cinematic();
		return;
	}
	vr_survey.now = now;
	if (!vr_survey.begun)
	{
		vr_survey_begin();
		vr_survey.next = NONE;
		vr_survey.told = TRUE;
	}
	if (vr_survey.next >= vr_survey.count)
	{
		if (vr_survey.count + vr_survey.vehicle_count > 0 && vr_survey.vehicle < vr_survey.vehicle_count &&
			!vr_survey_vehicles(unit_index))
		{
			platform_log("vr survey: done");
		}
		return;
	}
	if (vr_survey.told)
	{
		vr_survey_empty(unit_index);
		if (++vr_survey.next >= vr_survey.count)
		{
			platform_log("vr survey: the weapons done");
			return;
		}
		vr_survey_give(unit_index, vr_survey.tags[vr_survey.next]);
		vr_survey.since = now;
		vr_survey.undrawn = 0;
		vr_survey.told = FALSE;
		return;
	}
	if (now - vr_survey.since == VR_SURVEY_TAKE && vr_survey.weapons[1] != NONE &&
		dual_wield_slot(unit_index) == NONE)
	{
		short slot;

		for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		{
			long weapon_index = unit_inventory_get_weapon(unit_index, slot);

			if (weapon_index != NONE && object_get(weapon_index)->definition_index == vr_survey.tags[vr_survey.next] &&
				dual_wield_begin(unit_index, slot))
			{
				break;
			}
		}
	}
	/* (a level's first weapons, before its first frames: nothing of them is
	drawn yet to be measured; one that has nothing to draw is told so) */
	if (now - vr_survey.since == VR_SURVEY_TELL && vr_survey.undrawn < VR_SURVEY_DRAWN)
	{
		short count = 0;

		if (!first_person_weapon_get_node_matrices(0, &count) || count <= 0)
		{
			vr_survey.undrawn++;
			vr_survey.since++;
			return;
		}
	}
	if (now - vr_survey.since == VR_SURVEY_TELL)
	{
		vr_survey_tell_kind();
		vr_survey_tell(unit_index, FALSE);
		vr_survey_tell(unit_index, TRUE);
	}
	if (now - vr_survey.since >= (strcmp(config_string("debug.vr_survey"), "all") ? VR_SURVEY_LOOK : VR_SURVEY_TELL))
	{
		vr_survey.told = TRUE;
	}
}

#endif
