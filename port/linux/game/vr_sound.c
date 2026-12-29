/*
VR_SOUND.C

What the headset's player hears, from where it is. The game hears with its
camera, which in a headset turns with the weapon and not with the head, and
plays the sounds of a player's own weapon and body from the copy of them
that others see: his empty weapon clicked at the feet of a body standing its
own way, whatever his hands did.

Here the ears are the head's, each frame's, and given to the mixer with the
head's pose in the room, which carries them on between the frames
(dsound_headset.inl). And what is in the hands is heard there: a sound of
the weapon that others would hear at a place of its model is at that place
from the barrel's end he sees (the shot at it, the plasma's coil behind it),
one of the weapon as a whole at its receiver, just over the hand that holds
it (the dry click, the bolt, the sling), and a step of the reload where its
part is on the gun. Each hand's weapon has its own. The body's sounds hang
under the head as the body does: the voice at the mouth, a blow where it
landed, a grenade at the hand that throws it, the steps under him, left and
right (each as his legs' cycle has a foot fall: vr_gait.c). What the game
plays with no place, in the middle of the head, has one where a hand does it:
a zoom at the weapon, what is picked up at the belt. And a landing is felt in the hands by the fall.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_sound.h"
#include "halo_vr.h"
#include "vr_input.h"
#include "sound/game_sound.h"
#include "sound/sound_manager.h"
#include "objects/objects.h"
#include "interface/first_person_weapons.h"
#include "models/model_animation_definitions.h"

#include <math.h>

/* from between the eyes to between the ears: back and down (metres; an
adult's, to a centimetre) */
#define VR_SOUND_EARS_BACK 0.085f
#define VR_SOUND_EARS_DOWN 0.02f
/* the receiver from the grip of the hand that holds it: ahead and up */
#define VR_SOUND_RECEIVER_AHEAD 0.06f
#define VR_SOUND_RECEIVER_UP 0.05f
/* the mouth from between the eyes: ahead and down */
#define VR_SOUND_MOUTH_AHEAD 0.01f
#define VR_SOUND_MOUTH_DOWN 0.075f
/* no part of a weapon is further than this from its muzzle */
#define VR_SOUND_WEAPON_LENGTH 1.8f
/* closer than this nothing of the world is between it and the ears: a
weapon's barrel in a wall is not muffled by it */
#define VR_SOUND_ARMS_REACH 1.2f
/* a blow's sound stays where it landed this long (seconds) */
#define VR_SOUND_STRIKE 2.0f
/* a throw's sound is the hand's this long after it (seconds): the game's own
throw, on a normal server, sounds as its animation lets go */
#define VR_SOUND_THROW 1.5f
/* the belt from between the eyes: down and ahead (metres) */
#define VR_SOUND_BELT_DOWN 0.65f
#define VR_SOUND_BELT_AHEAD 0.12f
/* a foot to its side of the head (metres) */
#define VR_SOUND_FOOT_ASIDE 0.12f
/* a landing in the hands: how strong and how long (seconds) the least the
game counts as one, one as fast as its hard ones begin, and its hardest */
#define VR_SOUND_LAND_SOFT 0.2f
#define VR_SOUND_LAND_HARD 0.6f
#define VR_SOUND_LAND_MOST 1.0f
#define VR_SOUND_LAND_SECONDS 0.05f
#define VR_SOUND_LAND_LONG 0.18f

/* the mixer's (port/linux/src/dsound_headset.inl) */
void dsound_sdl_headset(float const position[3], float const front[3], float const top[3], float seconds);

/* ---------- globals */

static struct
{
	/* this frame's, and the last one drawn, whose cameras posed the
	first-person weapons' nodes */
	struct vr_sound_view view, drawn;
	real_matrix4x3 matrix;
	boolean worn, was_worn;
	real seconds;
	unsigned long recentres;
	real strike_seconds, throw_seconds;
} vr_sound;

/* ---------- code */

static void vr_sound_along(
	real_matrix4x3 const *from,
	real ahead,
	real up,
	real_point3d *place)
{
	point_from_line3d(place, &from->forward, ahead * vr_player_metre, place);
	point_from_line3d(place, &from->up, up * vr_player_metre, place);
}

void vr_sound_listener(
	short local_player_index,
	real_matrix4x3 *matrix)
{
	struct vr_frame const *frame = vr_frame_get();
	struct vr_sound_view view;
	double elapsed;

	vr_sound.was_worn = vr_sound.worn;
	csmemset(&view, 0, sizeof(view));
	if (vr_active() && local_player_index == 0)
		vr_view_sound(&view);
	vr_sound.drawn = vr_sound.view;
	vr_sound.view = view;
	vr_sound.worn = view.stereo;
	if (!view.stereo)
	{
		if (vr_sound.was_worn)
			dsound_sdl_headset(NULL, NULL, NULL, 0.0f);
		return;
	}
	*matrix = view.head;
	vr_sound_along(&view.head, -VR_SOUND_EARS_BACK, -VR_SOUND_EARS_DOWN, &matrix->position);
	vr_sound.matrix = *matrix;
	vr_sound.seconds = vr_frame_seconds(&elapsed) ? (real)elapsed : frame->display_period;
	if (view.strikes != vr_sound.drawn.strikes)
		vr_sound.strike_seconds = view.strike ? VR_SOUND_STRIKE : 0.0f;
	else
		vr_sound.strike_seconds -= vr_sound.seconds;
	if (vr_sound.was_worn && view.throws != vr_sound.drawn.throws)
		vr_sound.throw_seconds = VR_SOUND_THROW;
	else
		vr_sound.throw_seconds -= vr_sound.seconds;
	{
		/* (LOCAL's axes are right, up and back; the mixer's right, up and
		ahead) */
		static float const local_ahead[3] = { 0.0f, 0.0f, -1.0f }, local_up[3] = { 0.0f, 1.0f, 0.0f };
		float ahead[3], up[3], ears[3];
		short axis;

		vr_rotate(frame->head.orientation, local_ahead, ahead);
		vr_rotate(frame->head.orientation, local_up, up);
		for (axis = 0; axis < 3; axis++)
		{
			ears[axis] = (frame->head.position[axis] - VR_SOUND_EARS_BACK * ahead[axis] -
				VR_SOUND_EARS_DOWN * up[axis]) * vr_player_metre;
		}
		ears[2] = -ears[2];
		ahead[2] = -ahead[2];
		up[2] = -up[2];
		dsound_sdl_headset(ears, ahead, up,
			vr_sound.was_worn && frame->recentres == vr_sound.recentres ? vr_sound.seconds : 0.0f);
		vr_sound.recentres = frame->recentres;
	}
}

int vr_sound_worn(
	void)
{
	return vr_sound.worn || vr_sound.was_worn;
}

void vr_sound_around(
	struct sound_location const *source,
	struct sound_location *location)
{
	real_vector3d away;

	*location = *source;
	if (!vr_sound.worn)
		return;
	/* (nothing of its is turned but its place: it has no way of its own) */
	set_real_vector3d(&away, source->position.x, source->position.y, source->position.z);
	matrix4x3_inverse_transform_normal(&vr_sound.matrix, &away, &away);
	set_real_point3d(&location->position, away.i, away.j, away.k);
}

real_point3d const *vr_sound_from(
	real_point3d const *camera)
{
	return vr_sound.worn ? &vr_sound.matrix.position : camera;
}

int vr_sound_at_hand(
	real distance)
{
	return vr_sound.worn && distance < VR_SOUND_ARMS_REACH * vr_player_metre;
}

/* which hand's weapon it is (NONE: neither's) */
static short vr_sound_hand(
	long object_index)
{
	short hand;

	if (vr_sound.worn && vr_sound.view.first_person && object_index != NONE)
	{
		for (hand = 0; hand < 2; hand++)
		{
			if (vr_sound.view.weapons[hand].weapon_index == object_index)
				return hand;
		}
	}
	return NONE;
}

long vr_sound_weapon(
	long unit_index,
	long weapon_index)
{
	return vr_sound_hand(weapon_index) == NONE ? unit_index : weapon_index;
}

/* a place on the weapon others see (its node's, `position` in it), on the one
in the hand: as far from the barrel's end */
static void vr_sound_on_weapon(
	struct vr_sound_weapon const *weapon,
	short node_index,
	real_point3d const *position,
	real_point3d *place)
{
	struct object_marker marker;
	real_matrix4x3 const *root = object_get_node_matrix(weapon->weapon_index, 0);
	real_vector3d away, left, up;
	real_point3d there;

	*place = weapon->muzzle;
	if (object_get_marker_by_name(weapon->weapon_index, "primary trigger", &marker, 1) < 1)
		return;
	matrix4x3_transform_point(object_get_node_matrix(weapon->weapon_index, node_index), position, &there);
	vector_from_points3d(&marker.matrix.position, &there, &away);
	if (!(magnitude3d(&away) < VR_SOUND_WEAPON_LENGTH * VR_UNITS_PER_METRE))
		return;
	/* (both upright as their models are) */
	cross_product3d(&root->up, &marker.matrix.forward, &left);
	if (normalize3d(&left) <= 0.0f)
		return;
	cross_product3d(&marker.matrix.forward, &left, &up);
	point_from_line3d(place, &weapon->barrel, dot_product3d(&away, &marker.matrix.forward), place);
	point_from_line3d(place, &weapon->camera.left, dot_product3d(&away, &left), place);
	point_from_line3d(place, &weapon->camera.up, dot_product3d(&away, &up), place);
}

static boolean vr_sound_own_place(
	long object_index,
	short node_index,
	real_point3d const *position,
	real_point3d *place)
{
	short hand = vr_sound_hand(object_index);

	if (hand != NONE)
	{
		struct vr_sound_weapon const *weapon = &vr_sound.view.weapons[hand];
		struct vr_sound_weapon const *drawn = &vr_sound.drawn.weapons[hand];

		if (node_index != NONE && node_index >= VR_SOUND_FIRST_PERSON_NODE)
		{
			node_index -= VR_SOUND_FIRST_PERSON_NODE;
			if (drawn->weapon_index == object_index && node_index < MAXIMUM_NODES_PER_ANIMATION &&
				first_person_weapon_get_animation_graph(weapon->first_person))
			{
				real_point3d there;

				/* (as it was drawn, on the weapon as it is now) */
				matrix4x3_transform_point(first_person_weapon_get_node_matrix(weapon->first_person, node_index),
					position, &there);
				matrix4x3_inverse_transform_point(&drawn->camera, &there, &there);
				matrix4x3_transform_point(&weapon->camera, &there, place);
				if (distance3d(place, &weapon->grip) < VR_SOUND_WEAPON_LENGTH * VR_UNITS_PER_METRE)
					return TRUE;
			}
			node_index = NONE;
		}
		if (node_index == NONE)
		{
			*place = weapon->grip;
			vr_sound_along(&weapon->camera, VR_SOUND_RECEIVER_AHEAD, VR_SOUND_RECEIVER_UP, place);
		}
		else
		{
			vr_sound_on_weapon(weapon, node_index, position, place);
		}
		return TRUE;
	}
	if (vr_sound.worn && vr_sound.view.first_person && object_index != NONE && object_index == vr_sound.view.unit_index)
	{
		struct object_marker head;
		real_point3d there;

		if (node_index == VR_SOUND_BELT_NODE)
		{
			*place = vr_sound.view.head.position;
			place->z -= VR_SOUND_BELT_DOWN * vr_player_metre;
			point_from_line3d(place, &vr_sound.view.body, VR_SOUND_BELT_AHEAD * vr_player_metre, place);
			return TRUE;
		}
		/* (a throw's is of the unit's root) */
		if (node_index == 0 && vr_sound.throw_seconds > 0.0f)
		{
			*place = vr_sound.view.hands[vr_sound.view.throw_hand ? 1 : 0];
			return TRUE;
		}
		if (node_index == NONE)
		{
			/* (a blow: its sounds alone are of the unit and of no node of it) */
			if (vr_sound.view.strike && vr_sound.strike_seconds > 0.0f)
			{
				*place = vr_sound.view.strike_place;
				return TRUE;
			}
			if (vr_sound.view.weapons[0].weapon_index == NONE)
				return FALSE;
			*place = vr_sound.view.weapons[0].muzzle;
			return TRUE;
		}
		if (object_get_marker_by_name(object_index, "head", &head, 1) < 1)
			return FALSE;
		if (node_index == head.node_index)
		{
			*place = vr_sound.view.head.position;
			vr_sound_along(&vr_sound.view.head, VR_SOUND_MOUTH_AHEAD, -VR_SOUND_MOUTH_DOWN, place);
			return TRUE;
		}
		/* (as far from the player's head as from the body's) */
		matrix4x3_transform_point(object_get_node_matrix(object_index, node_index), position, &there);
		place->x = vr_sound.view.head.position.x + there.x - head.matrix.position.x;
		place->y = vr_sound.view.head.position.y + there.y - head.matrix.position.y;
		place->z = vr_sound.view.head.position.z + there.z - head.matrix.position.z;
		return TRUE;
	}
	return FALSE;
}

int vr_sound_place(
	long object_index,
	short node_index,
	real_point3d const *position,
	int early,
	real_point3d *place,
	real_vector3d *velocity)
{
	/* (the last picture's view, which a new map or a checkpoint outlives) */
	if (!object_try_and_get(vr_sound.view.unit_index) ||
		!vr_sound_own_place(object_index, node_index, position, place))
	{
		return FALSE;
	}
	/* (it goes as the ears do: no Doppler of the hands') */
	object_get_point_velocity(vr_sound.view.unit_index, &vr_sound.matrix.position, velocity);
	/* (a loop's, before the frame's own head and hands are known: the last
	ones', gone on as the body has) */
	if (early)
		point_from_line3d(place, velocity, vr_sound.seconds * TICKS_PER_SECOND, place);
	return TRUE;
}

static boolean vr_sound_of_player(
	long unit_index)
{
	return vr_sound.worn && vr_sound.view.first_person && unit_index != NONE && unit_index == vr_sound.view.unit_index;
}

int vr_sound_unplaced(
	long weapon_index,
	long definition_index,
	real scale)
{
	real_point3d const origin = { { 0.0f, 0.0f, 0.0f } };
	real_vector3d const forward = { { 1.0f, 0.0f, 0.0f } };
	long object_index = weapon_index == NONE ? vr_sound.view.unit_index : weapon_index;

	if (weapon_index == NONE ? !vr_sound_of_player(object_index) || !object_try_and_get(object_index) :
		vr_sound_hand(weapon_index) == NONE)
	{
		return FALSE;
	}
	object_impulse_sound_new(object_index, definition_index, (short)(weapon_index == NONE ? VR_SOUND_BELT_NODE : NONE),
		&origin, &forward, scale);
	return TRUE;
}

void vr_sound_foot(
	long unit_index,
	short foot,
	real_point3d *place)
{
	real aside = (foot ? -VR_SOUND_FOOT_ASIDE : VR_SOUND_FOOT_ASIDE) * vr_player_metre;

	if (!vr_sound_of_player(unit_index))
		return;
	/* (at the body's own floor: at the run's pace the game's foot may be up) */
	object_get_origin(unit_index, place);
	place->x = vr_sound.view.head.position.x - vr_sound.view.body.j * aside;
	place->y = vr_sound.view.head.position.y + vr_sound.view.body.i * aside;
}

void vr_sound_landed(
	long unit_index,
	real velocity,
	real soft,
	real hard,
	real most)
{
	real strength, share;

	if (!vr_sound_of_player(unit_index) || !(velocity >= soft) || !(soft > 0.0f))
		return;
	if (velocity < hard)
	{
		share = (velocity - soft) / (hard - soft);
		strength = VR_SOUND_LAND_SOFT + (VR_SOUND_LAND_HARD - VR_SOUND_LAND_SOFT) * share;
	}
	else
	{
		share = most > hard ? PIN((velocity - hard) / (most - hard), 0.0f, 1.0f) : 1.0f;
		strength = VR_SOUND_LAND_HARD + (VR_SOUND_LAND_MOST - VR_SOUND_LAND_HARD) * share;
	}
	share = (strength - VR_SOUND_LAND_SOFT) / (VR_SOUND_LAND_MOST - VR_SOUND_LAND_SOFT);
	share = VR_SOUND_LAND_SECONDS + (VR_SOUND_LAND_LONG - VR_SOUND_LAND_SECONDS) * share;
	vr_haptic(VR_HAND_LEFT, strength, share);
	vr_haptic(VR_HAND_RIGHT, strength, share);
}

short vr_sound_node(
	short node_index)
{
	return node_index != NONE && node_index >= VR_SOUND_FIRST_PERSON_NODE ? NONE : node_index;
}

#endif
