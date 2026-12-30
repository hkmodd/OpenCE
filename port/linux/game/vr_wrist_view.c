/*
VR_WRIST_VIEW.C

The armour's display over the left wrist (vr.wrist).

With the helmet off the head its HUD is dark; the armour is not. The inside
of the left forearm turned to the eyes, as one reads the time, shows what the
HUD would: the shield, the health, the grenades, the weapon's rounds, and the
time where the player is. It is on the arm, where the arm is drawn, and not
before the eyes. vr_wrist.c has when, vr_wrist_gl.c draws it.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "halo_vr.h"
#include "vr_hook_draw.h"
#include "vr_wrist.h"
#include "vr_wrist_view.h"
#include "game/game.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "objects/objects.h"
#include "render/render_cameras.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"

#include <math.h>
#include <string.h>

/* ---------- constants */

/* its middle from the wrist (centimetres): back along the forearm, and off
the arm on the palm's side */
#define VR_WRIST_BACK 7.0f
#define VR_WRIST_OFF 10.0f
/* a centimetre of it is so many on the arm */
#define VR_WRIST_LARGE 1.2f
/* it is light, and turns to the eyes, this much of the way */
#define VR_WRIST_FACES 0.75f
/* ... and is level with them, this much of the way from along the arm */
#define VR_WRIST_LEVEL 0.75f
/* the beat of a shield that is low (radians a second) */
#define VR_WRIST_BEATS 5.0f

/* ---------- globals */

static struct
{
	struct vr_wrist wrist;
	struct vr_wrist_view view;
	/* the arm as it was last drawn, in this frame or the one before */
	boolean arm, posed;
	real_matrix4x3 forearm;
	real_point3d eyes;
	/* the head's right */
	real_vector3d across;
	real metre, beat, minute;
} vr_wrist_look;

/* ---------- private code */

/* the display's middle, and its axes: its face off the palm's side and turned
to the eyes, to the right nearly level with them, a little along the forearm */
static void vr_wrist_place(
	real_point3d *middle,
	real_vector3d *right,
	real_vector3d *up,
	real_vector3d *face)
{
	real_matrix4x3 const *forearm = &vr_wrist_look.forearm;
	real centimetre = vr_wrist_look.metre * 0.01f;
	real_vector3d palm, to;
	real along;
	short k;

	cross_product3d(&forearm->forward, &forearm->up, &palm);
	for (k = 0; k < 3; k++)
	{
		middle->n[k] = forearm->position.n[k] - forearm->forward.n[k] * VR_WRIST_BACK * centimetre;
		to.n[k] = vr_wrist_look.eyes.n[k] - middle->n[k];
	}
	normalize3d(&to);
	for (k = 0; k < 3; k++)
		face->n[k] = palm.n[k] * (1.0f - VR_WRIST_FACES) + to.n[k] * VR_WRIST_FACES;
	normalize3d(face);
	for (k = 0; k < 3; k++)
	{
		right->n[k] = forearm->forward.n[k] * (1.0f - VR_WRIST_LEVEL) +
			vr_wrist_look.across.n[k] * VR_WRIST_LEVEL;
	}
	along = dot_product3d(right, face);
	for (k = 0; k < 3; k++)
		right->n[k] -= face->n[k] * along;
	normalize3d(right);
	cross_product3d(face, right, up);
	for (k = 0; k < 3; k++)
		middle->n[k] += face->n[k] * VR_WRIST_OFF * centimetre;
}

/* the weapon's magazine holds rounds: the energy weapons have one of none */
static boolean vr_wrist_rounds(
	struct weapon_definition const *definition)
{
	return definition->weapon.magazines.count > 0 &&
		TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition)->rounds_loaded_maximum > 0;
}

static void vr_wrist_tells(
	struct unit_datum const *unit,
	struct vr_wrist_view *view)
{
	long weapon_index = unit->unit.current_weapon_index == NONE ? NONE :
		unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
	struct weapon_datum const *weapon = weapon_index == NONE ? NULL :
		object_try_and_get_and_verify_type(weapon_index, _object_mask_weapon);

	view->shield = unit->object.maximum_shield_vitality > 0.0f ? MAX(unit->object.shield_vitality, 0.0f) : 0.0f;
	view->health = PIN(unit->object.body_vitality, 0.0f, 1.0f);
	view->grenades[0] = MAX(unit->unit.grenade_counts[0], 0);
	view->grenades[1] = MAX(unit->unit.grenade_counts[1], 0);
	view->rounds[0] = view->rounds[1] = NONE;
	if (weapon && !vr_wrist_rounds(weapon_definition_get(weapon->definition_index)))
	{
		/* (of a battery: what is left of it in a hundred) */
		view->rounds[0] = (int)(PIN(1.0f - weapon->weapon.age, 0.0f, 1.0f) * 100.0f + 0.5f);
	}
	else if (weapon)
	{
		view->rounds[0] = MAX(weapon->weapon.magazines[0].rounds_loaded, 0);
		view->rounds[1] = MAX(weapon->weapon.magazines[0].rounds_total, 0);
	}
}

/* ---------- code */

void vr_wrist_forearm(
	real_matrix4x3 const *forearm)
{
	vr_wrist_look.forearm = *forearm;
	vr_wrist_look.posed = TRUE;
}

void vr_wrist_frame(
	long unit_index,
	real_point3d const *eyes,
	real_vector3d const *forward,
	real_vector3d const *head_up,
	struct render_camera const *grip,
	boolean grip_valid,
	real metre,
	real seconds)
{
	struct unit_datum const *unit = unit_try_and_get(unit_index);
	struct vr_wrist_now now;
	real_point3d middle;
	real_vector3d right, up, face, to;

	vr_wrist_look.arm = vr_wrist_look.posed;
	vr_wrist_look.posed = FALSE;
	vr_wrist_look.metre = metre;
	vr_wrist_look.eyes = *eyes;
	cross_product3d(forward, head_up, &vr_wrist_look.across);
	memset(&now, 0, sizeof(now));
	now.on = vr_wrist_look.arm && metre > 0.0f && unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit) &&
		vr_render_wrist_wanted();
	if (now.on)
	{
		vr_wrist_place(&middle, &right, &up, &face);
		vector_from_points3d(&middle, eyes, &to);
		now.distance = normalize3d(&to) / metre;
		/* (by the palm, which the controller tells, and not the forearm, whose
		elbow it does not) */
		cross_product3d(&grip->forward, &grip->up, &face);
		now.turned = grip_valid ? dot_product3d(&face, &to) : -1.0f;
		now.gaze = -dot_product3d(forward, &to);
		vr_wrist_tells(unit, &vr_wrist_look.view);
	}
	if (vr_wrist_update(&vr_wrist_look.wrist, &now, seconds))
	{
		vr_haptic(VR_HAND_LEFT, 0.25f, 0.02f);
		vr_wrist_look.minute = 0.0f;
	}
	vr_wrist_look.beat = (real)fmod(vr_wrist_look.beat + VR_WRIST_BEATS * seconds, 6.2831853);
	vr_wrist_look.view.beat = 0.5f + 0.5f * (real)sin(vr_wrist_look.beat);
	vr_wrist_look.view.lit = vr_wrist_look.wrist.lit;
	vr_wrist_look.minute -= seconds;
	if (vr_wrist_look.wrist.lit > 0.0f && vr_wrist_look.minute <= 0.0f)
	{
		vr_wrist_look.minute = 1.0f;
		vr_wrist_clock(vr_wrist_look.view.clock);
	}
}

void vr_wrist_draw(
	void)
{
	struct vr_wrist_view *view = &vr_wrist_look.view;
	real_point3d middle;
	real_vector3d right, up, face;
	real centimetre = vr_wrist_look.metre * 0.01f * VR_WRIST_LARGE;
	short k;

	if (!(view->lit > 0.0f) || !vr_wrist_look.posed)
		return;
	vr_wrist_place(&middle, &right, &up, &face);
	for (k = 0; k < 3; k++)
	{
		view->middle[k] = middle.n[k];
		view->right[k] = right.n[k] * centimetre;
		view->up[k] = up.n[k] * centimetre;
	}
	vr_hook_hands_clip(view->clip);
	vr_wrist_gl_draw(view);
}

#endif
