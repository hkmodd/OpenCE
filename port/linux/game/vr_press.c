/*
VR_PRESS.C

The game's action, done with the hand that does it.

- A switch, a panel, a lift's button: an empty hand's finger that touches it
  presses it. The game offers a control to a player who looks straight at it
  from beside it (players.c, player_examine_nearby_device), by where the
  weapon points for a headset's; the control touched is offered whatever the
  weapon does (vr_presses_device). One touch is one press: the hand leaves it
  before the next.
- A vehicle on its back: an empty hand stretched out to it takes hold by the
  grip, and lifting turns it over.

Both are the player's own action, pressed when the game offers that very
thing, so that a touch reloads or swaps nothing. Another machine's game looks
again as the action comes: a VR server's host at the hands of the player's
pose, which it has (network_vr.c), another's at where they point, as for any
player.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "vr_press.h"
#include "halo_vr.h"
#include "vr_input.h"
#include "vr_math.h"
#include "network_vr.h"
#include "devices/device_controls.h"
#include "devices/devices.h"
#include "game/game.h"
#include "game/players.h"
#include "objects/objects.h"
#include "physics/collisions.h"
#include "units/units.h"

/* ---------- constants */

/* metres: the fingertip from the palm; a control's surface is touched from
this far before it; and one with no surface, within this of its middle */
#define VR_PRESS_FINGER 0.11f
#define VR_PRESS_SURFACE 0.02f
#define VR_PRESS_MIDDLE 0.12f
/* the controls looked at are this near the finger (metres), and so many */
#define VR_PRESS_NEAR 0.5f
#define VR_PRESS_CONTROLS 8
/* the finger is off it for so long before it presses again (ticks) */
#define VR_PRESS_AWAY 8
/* the game is given so long to offer what is touched, and its action to come
(ticks) */
#define VR_PRESS_OFFER 6
/* another machine's player's hand is on the control within this of its middle
(metres: a palm, and a pose's age) */
#define VR_PRESS_POSED 0.5f
/* a vehicle on its back is within reach of a hand stretched out to it this
far at most, and turns once the hand has risen so (metres) */
#define VR_PRESS_REACH 2.2f
#define VR_PRESS_LIFT 0.12f

/* ---------- globals */

static struct
{
	/* the player's unit */
	long unit_index;
	/* the control touched, till then, and whether the action has been given */
	long device_index;
	long until;
	boolean pressed;
	struct
	{
		/* the control the finger is on, and when it last was */
		long on_index;
		long on_time;
		/* the vehicle in the grip, and how high the hand was as it closed */
		long vehicle_index;
		float height;
		boolean closed;
	} hand[2];
} vr_press = { NONE, NONE, 0, FALSE, { { NONE, 0, NONE, 0.0f, FALSE }, { NONE, 0, NONE, 0.0f, FALSE } } };

/* ---------- private code */

/* the finger, from the palm to its tip and a little on, is on the control */
static boolean vr_press_touches(
	struct vr_press_hand const *hand,
	long unit_index,
	long device_index,
	real metre)
{
	struct device_datum *device = device_get(device_index);
	struct collision_result collision;
	real_vector3d finger;
	real_point3d tip;

	scale_vector3d(&hand->ahead, (VR_PRESS_FINGER + VR_PRESS_SURFACE) * metre, &finger);
	if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) |
			FLAG(_collision_test_objects_controls_bit),
			&hand->palm, &finger, unit_index, &collision) &&
		collision.type == _collision_result_object && collision.object_index == device_index)
	{
		return TRUE;
	}
	point_from_line3d(&hand->palm, &hand->ahead, VR_PRESS_FINGER * metre, &tip);
	return distance3d(&tip, &device->object.bounding_sphere_center) <
		MIN(VR_PRESS_MIDDLE * metre, device->object.bounding_sphere_radius);
}

/* the control under the finger, or NONE */
static long vr_press_control(
	struct vr_press_hand const *hand,
	struct unit_datum const *unit,
	long unit_index,
	real metre)
{
	long controls[VR_PRESS_CONTROLS];
	short count = objects_in_sphere(0, _object_mask_control, &unit->object.location, &hand->palm,
		VR_PRESS_NEAR * metre, controls, VR_PRESS_CONTROLS);
	short index;

	for (index = 0; index < count; index++)
	{
		if (device_can_change_position(controls[index]) &&
			device_frontfacing(controls[index], &hand->palm, &hand->ahead) &&
			vr_press_touches(hand, unit_index, controls[index], metre))
		{
			return controls[index];
		}
	}
	return NONE;
}

/* the vehicle is what a line meets within the hand's reach of it */
static boolean vr_press_meets(
	struct vr_press_hands const *hands,
	real_point3d const *from,
	real_vector3d const *way,
	long vehicle_index)
{
	struct collision_result collision;
	real_vector3d ray;

	scale_vector3d(way, VR_PRESS_REACH * hands->metre, &ray);
	return collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit) |
		FLAG(_collision_test_objects_bit) | _collision_test_objects_all_types_flags,
		from, &ray, hands->unit_index, &collision) &&
		collision.type == _collision_result_object && collision.object_index == vehicle_index;
}

/* the hand is stretched out to the vehicle: it points at it, or is over it as
the player sees it */
static boolean vr_press_reaches(
	struct vr_press_hands const *hands,
	struct vr_press_hand const *hand,
	long vehicle_index)
{
	real_vector3d over;

	vector_from_points3d(&hands->eyes, &hand->palm, &over);
	return vr_press_meets(hands, &hand->palm, &hand->ahead, vehicle_index) ||
		(normalize3d(&over) > 0.0f && vr_press_meets(hands, &hands->eyes, &over, vehicle_index));
}

static void vr_press_device_hand(
	struct vr_press_hands const *hands,
	struct unit_datum const *unit,
	short index)
{
	long now = game_time_get();
	long on = hands->hand[index].empty ?
		vr_press_control(&hands->hand[index], unit, hands->unit_index, hands->metre) : NONE;

	/* (a clock that went back: a checkpoint) */
	if (vr_press.hand[index].on_time > now)
		vr_press.hand[index].on_index = NONE;
	if (on == NONE)
	{
		if (now - vr_press.hand[index].on_time > VR_PRESS_AWAY)
			vr_press.hand[index].on_index = NONE;
		return;
	}
	vr_press.hand[index].on_time = now;
	if (on == vr_press.hand[index].on_index)
		return;
	vr_press.hand[index].on_index = on;
	vr_press.device_index = on;
	vr_press.until = now + VR_PRESS_OFFER;
	vr_press.pressed = FALSE;
	vr_haptic(index, 0.5f, 0.03f);
}

static void vr_press_vehicle_hand(
	struct vr_press_hands const *hands,
	struct player_datum const *player,
	short index)
{
	struct vr_press_hand const *hand = &hands->hand[index];
	long offered = player->action_result == _player_action_result_flip_vehicle ? player->action_object_index : NONE;

	if (!hand->empty || !hand->closed || offered == NONE)
	{
		vr_press.hand[index].vehicle_index = NONE;
	}
	else if (!vr_press.hand[index].closed)
	{
		if (vr_press_reaches(hands, hand, offered))
		{
			vr_press.hand[index].vehicle_index = offered;
			vr_press.hand[index].height = hand->height;
			vr_haptic(index, 0.3f, 0.03f);
		}
	}
	else if (vr_press.hand[index].vehicle_index == offered)
	{
		/* (from the lowest the hand has been: it may sink first, to lift) */
		vr_press.hand[index].height = MIN(vr_press.hand[index].height, hand->height);
		if (hand->height - vr_press.hand[index].height > VR_PRESS_LIFT)
		{
			vr_press.hand[index].vehicle_index = NONE;
			vr_input_act();
			vr_haptic(index, 0.8f, 0.12f);
			platform_log("vr: vehicle %08lx turned over by the %s hand", offered, index ? "right" : "left");
		}
	}
	vr_press.hand[index].closed = hand->closed;
}

/* ---------- public code */

int vr_presses_device(
	long unit_index,
	long device_index)
{
	struct unit_datum *unit;
	struct network_vr_pose const *pose;
	struct device_datum *device;
	short hand;

	if (unit_index == vr_press.unit_index)
	{
		return vr_press.device_index == device_index && device_index != NONE &&
			game_time_get() <= vr_press.until;
	}
	unit = unit_try_and_get(unit_index);
	pose = unit && unit->unit.player_index != NONE ? network_vr_pose_get(unit->unit.player_index) : NULL;
	if (!pose)
		return FALSE;
	device = device_get(device_index);
	for (hand = 0; hand < 2; hand++)
	{
		real_point3d palm;

		point_from_line3d(&unit->object.position, &pose->hands[hand], 1.0f, &palm);
		if (TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + hand) &&
			distance3d(&palm, &device->object.bounding_sphere_center) < VR_PRESS_POSED * VR_UNITS_PER_METRE &&
			device_frontfacing(device_index, &palm, &pose->hand_forwards[hand]))
		{
			return TRUE;
		}
	}
	return FALSE;
}

void vr_press_frame(
	struct vr_press_hands const *hands)
{
	struct unit_datum *unit = hands->unit_index == NONE ? NULL : unit_try_and_get(hands->unit_index);
	struct player_datum *player;
	short index;

	vr_press.unit_index = hands->unit_index;
	if (!unit || unit->object.parent_object_index != NONE || unit->unit.player_index == NONE)
	{
		vr_press.device_index = NONE;
		for (index = 0; index < 2; index++)
			vr_press.hand[index].on_index = vr_press.hand[index].vehicle_index = NONE;
		return;
	}
	player = player_get(unit->unit.player_index);
	for (index = 0; index < 2; index++)
	{
		vr_press_device_hand(hands, unit, index);
		vr_press_vehicle_hand(hands, player, index);
	}
	if (vr_press.device_index == NONE)
		return;
	if (game_time_get() > vr_press.until || vr_press.until > game_time_get() + VR_PRESS_OFFER)
	{
		vr_press.device_index = NONE;
	}
	else if (!vr_press.pressed && player->action_result == _player_action_result_touch_device &&
		player->action_object_index == vr_press.device_index)
	{
		vr_press.pressed = TRUE;
		vr_press.until = game_time_get() + VR_PRESS_OFFER;
		vr_input_act();
		platform_log("vr: control %08lx pressed by the hand", vr_press.device_index);
	}
}

#endif
