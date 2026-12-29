/*
VR_HOOK_DRAW.C

What the player sees of the grappling hook (vr.hook): a launcher on each
forearm, on the back of the hand's side, its claw in the muzzle; the cable
from there, and not from where a tick had the hand, to the claw, which flies,
bites with its prongs open and comes back; and the mark where it would bite.
vr_hook.c has the hook, vr_hook_gl.c draws.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_hook.h"
#include "vr_hook_draw.h"
#include "vr_hook_gl.h"
#include "vr_input.h"
#include "interface/first_person_weapons.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "render/render_cameras.h"

#include <float.h>
#include <math.h>

/* ---------- constants */

#define VR_HOOK_CENTIMETRE 0.0032808399f

/* the launcher on the forearm, from the wrist (centimetres): back from it,
and off the bone, the armour's thickness there */
#define VR_HOOK_WORN_BACK 9.0f
#define VR_HOOK_WORN_OFF 5.0f
/* it is turned from the thumb's side to the back of the hand (radians) */
#define VR_HOOK_WORN_TURN 0.8f
/* the kick of a shot: how far back (centimetres), and how long */
#define VR_HOOK_KICK 0.9f
#define VR_HOOK_KICK_EASE 0.06f
/* the claw out in the world is larger, to be seen from the hand: from so
near on, till so far (metres) */
#define VR_HOOK_CLAW_LARGER 1.9f
#define VR_HOOK_CLAW_NEAR 0.4f
#define VR_HOOK_CLAW_FAR 6.0f
/* its prongs, open (radians), and from where in its way on */
#define VR_HOOK_OPEN 0.95f
#define VR_HOOK_OPENS 0.55f
/* from its middle to the prongs' tips, open (centimetres) */
#define VR_HOOK_TIP 2.6f
/* the cable: how long its hanging takes to follow the rope's, how much of its
length it may hang at most; its wave as it flies (centimetres), and how long
that takes to die */
#define VR_HOOK_HANG_EASE 0.07f
#define VR_HOOK_HANG_MOST 0.09f
#define VR_HOOK_WAVE 7.0f
#define VR_HOOK_WAVE_EASE 0.09f
#define VR_HOOK_WAVE_TURN 40.0f
/* the spool: its cable's turns' radius (centimetres), and no faster than is
seen to turn (radians a second) */
#define VR_HOOK_SPOOL_RADIUS 1.3f
#define VR_HOOK_SPOOL_FASTEST 26.0f

/* ---------- globals */

static struct
{
	struct
	{
		boolean valid;
		real_matrix4x3 forearm;
		unsigned long shots;
		real kick, hang, wave, turn, spool, length, open;
	} hand[VR_HAND_COUNT];
} vr_hook_look;

/* ---------- private code */

static real vr_hook_toward(
	real value,
	real target,
	real seconds,
	real ease)
{
	return value + (target - value) * (1.0f - (real)exp(-seconds / ease));
}

/* the matrix from the world to the picture, by columns */
static void vr_hook_clip(
	struct render_frustum const *frustum,
	float clip[16])
{
	short axis, column;

	for (axis = 0; axis < 4; axis++)
	{
		real const *seen = frustum->world_to_view.n[axis];

		for (column = 0; column < 4; column++)
		{
			clip[axis * 4 + column] = seen[0] * frustum->projection_matrix[0][column] +
				seen[1] * frustum->projection_matrix[1][column] + seen[2] * frustum->projection_matrix[2][column] +
				(axis == 3 ? frustum->projection_matrix[3][column] : 0.0f);
		}
	}
}

/* the launcher's axes: x along the forearm, z off it, y to the thumb's side
or away from it; a mirrored arm's as a true one's */
static void vr_hook_worn(
	int hand,
	real metre,
	real_matrix4x3 *worn)
{
	real_matrix4x3 const *forearm = &vr_hook_look.hand[hand].forearm;
	real side = hand == VR_HAND_LEFT ? 1.0f : -1.0f;
	real_vector3d back;
	real centimetre = metre * 0.01f;
	short k;

	worn->forward = forearm->forward;
	cross_product3d(&forearm->up, &forearm->forward, &back);
	for (k = 0; k < 3; k++)
	{
		worn->up.n[k] = forearm->up.n[k] * (real)cos(VR_HOOK_WORN_TURN) +
			back.n[k] * side * (real)sin(VR_HOOK_WORN_TURN);
	}
	cross_product3d(&worn->up, &worn->forward, &worn->left);
	worn->scale = centimetre;
	for (k = 0; k < 3; k++)
	{
		worn->position.n[k] = forearm->position.n[k] -
			worn->forward.n[k] * (VR_HOOK_WORN_BACK + VR_HOOK_KICK * vr_hook_look.hand[hand].kick) * centimetre +
			worn->up.n[k] * VR_HOOK_WORN_OFF * centimetre;
	}
}

/* a place in the launcher's centimetres */
static void vr_hook_worn_place(
	real_matrix4x3 const *worn,
	real x,
	real z,
	real_point3d *place)
{
	short k;

	for (k = 0; k < 3; k++)
		place->n[k] = worn->position.n[k] + (worn->forward.n[k] * x + worn->up.n[k] * z) * worn->scale;
}

static struct vr_hook_part *vr_hook_part_add(
	struct vr_hook_scene *scene,
	int part,
	boolean in_hand,
	real_matrix4x3 const *matrix)
{
	static struct vr_hook_part none;
	struct vr_hook_part *added = scene->part_count < VR_HOOK_PARTS ? &scene->parts[scene->part_count++] : &none;
	short k;

	csmemset(added, 0, sizeof(*added));
	added->part = part;
	added->in_hand = in_hand;
	for (k = 0; k < 3; k++)
	{
		added->axes[0][k] = matrix->forward.n[k] * matrix->scale;
		added->axes[1][k] = matrix->left.n[k] * matrix->scale;
		added->axes[2][k] = matrix->up.n[k] * matrix->scale;
		added->axes[3][k] = matrix->position.n[k];
	}
	added->axes[3][3] = 1.0f;
	return added;
}

/* the claw and its three prongs, open by `open` (radians) */
static void vr_hook_claw_add(
	struct vr_hook_scene *scene,
	boolean in_hand,
	real_matrix4x3 const *claw,
	real open)
{
	real c = (real)cos(open), s = (real)sin(open);
	short prong, k;

	vr_hook_part_add(scene, VR_HOOK_PART_CLAW, in_hand, claw);
	for (prong = 0; prong < 3; prong++)
	{
		real angle = (real)prong * 2.0943951f + 1.5707963f;
		real_matrix4x3 matrix;

		matrix.scale = claw->scale;
		for (k = 0; k < 3; k++)
		{
			real out = claw->left.n[k] * (real)cos(angle) + claw->up.n[k] * (real)sin(angle);

			matrix.forward.n[k] = claw->forward.n[k] * c + out * s;
			matrix.up.n[k] = out * c - claw->forward.n[k] * s;
			matrix.position.n[k] = claw->position.n[k] +
				(claw->forward.n[k] * VR_HOOK_HINGE_X + out * VR_HOOK_HINGE_R) * claw->scale;
		}
		cross_product3d(&matrix.up, &matrix.forward, &matrix.left);
		vr_hook_part_add(scene, VR_HOOK_PART_PRONG, in_hand, &matrix);
	}
}

static void vr_hook_scene_light(
	struct vr_hook_scene *scene,
	long unit_index)
{
	struct render_lighting const *lighting = object_get_cached_render_lighting(unit_index, FLT_MAX);
	short index, k;

	if (!lighting)
	{
		for (k = 0; k < 3; k++)
			scene->ambient[k] = 0.5f;
		return;
	}
	scene->ambient[0] = lighting->ambient_color.red;
	scene->ambient[1] = lighting->ambient_color.green;
	scene->ambient[2] = lighting->ambient_color.blue;
	for (index = 0; index < 2 && index < lighting->distant_light_count; index++)
	{
		struct render_distant_light const *light = &lighting->distant_lights[index];

		scene->light[index][0] = light->color.red;
		scene->light[index][1] = light->color.green;
		scene->light[index][2] = light->color.blue;
		for (k = 0; k < 3; k++)
			scene->way[index][k] = light->direction.n[k];
	}
}

/* ---------- code */

void vr_hook_draw_forearm(
	int hand,
	real_matrix4x3 const *forearm)
{
	vr_hook_look.hand[hand].forearm = *forearm;
	vr_hook_look.hand[hand].valid = TRUE;
}

void vr_hook_draw_frame(
	real seconds)
{
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hook_shown shown;
		real turned;

		vr_hook_look.hand[hand].valid = FALSE;
		vr_hook_shown_get(hand, &shown);
		if (vr_hook_look.hand[hand].shots != shown.shots)
		{
			vr_hook_look.hand[hand].shots = shown.shots;
			if (shown.out)
			{
				vr_hook_look.hand[hand].kick = 1.0f;
				vr_hook_look.hand[hand].wave = 1.0f;
				vr_hook_look.hand[hand].hang = 0.0f;
				vr_hook_look.hand[hand].length = 0.0f;
			}
		}
		vr_hook_look.hand[hand].kick = vr_hook_toward(vr_hook_look.hand[hand].kick, 0.0f, seconds, VR_HOOK_KICK_EASE);
		/* (the wave dies once the claw is there: the cable is drawn tight) */
		if (shown.holds)
			vr_hook_look.hand[hand].wave = vr_hook_toward(vr_hook_look.hand[hand].wave, 0.0f, seconds, VR_HOOK_WAVE_EASE);
		vr_hook_look.hand[hand].turn += VR_HOOK_WAVE_TURN * seconds;
		vr_hook_look.hand[hand].hang = vr_hook_toward(vr_hook_look.hand[hand].hang, shown.slack, seconds,
			VR_HOOK_HANG_EASE);
		vr_hook_look.hand[hand].open = shown.holds ? 1.0f : shown.out ?
			PIN((shown.way - VR_HOOK_OPENS) / (1.0f - VR_HOOK_OPENS), 0.0f, 1.0f) :
			vr_hook_toward(vr_hook_look.hand[hand].open, 0.0f, seconds, 0.05f);
		turned = (shown.length - vr_hook_look.hand[hand].length) / (VR_HOOK_SPOOL_RADIUS * VR_HOOK_CENTIMETRE);
		turned = PIN(turned, -VR_HOOK_SPOOL_FASTEST * seconds, VR_HOOK_SPOOL_FASTEST * seconds);
		vr_hook_look.hand[hand].spool = (real)fmod(vr_hook_look.hand[hand].spool + turned, 6.2831853);
		vr_hook_look.hand[hand].length = shown.length;
	}
}

void vr_hook_draw(
	long unit_index)
{
	static struct vr_hook_scene scene;
	struct render_frustum frustum = global_window_parameters.frustum;
	real metre = vr_hook_metre();
	int hand;
	short k;

	if (!vr_input_hook_worn() || !(metre > 0.0f))
		return;
	csmemset(&scene, 0, sizeof(scene));
	vr_hook_clip(&frustum, scene.world);
	/* (the depth the hands were drawn with) */
	render_camera_hack_frustum_z(&frustum, rasterizer_globals.first_person_weapon_near_clip_distance,
		rasterizer_globals.first_person_weapon_far_clip_distance);
	vr_hook_clip(&frustum, scene.hands);
	for (k = 0; k < 3; k++)
		scene.eye[k] = global_window_parameters.camera.position.n[k];
	scene.metre = metre;
	scene.pixel = 2.0f / (real)fabs(frustum.projection_matrix[0][0]);
	vr_hook_scene_light(&scene, unit_index);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hook_shown shown;
		struct vr_hook_part *lamp;
		real_matrix4x3 worn, matrix;
		real_point3d muzzle;

		vr_hook_shown_get(hand, &shown);
		if (vr_hook_look.hand[hand].valid)
		{
			real c = (real)cos(vr_hook_look.hand[hand].spool), s = (real)sin(vr_hook_look.hand[hand].spool);

			vr_hook_worn(hand, metre, &worn);
			vr_hook_part_add(&scene, VR_HOOK_PART_LAUNCHER, TRUE, &worn);
			lamp = vr_hook_part_add(&scene, VR_HOOK_PART_LAMP, TRUE, &worn);
			if (shown.aims)
			{
				lamp->glow[0] = shown.in_reach ? 0.10f : 1.0f;
				lamp->glow[1] = shown.in_reach ? 1.0f : 0.10f;
				lamp->glow[2] = shown.in_reach ? 0.25f : 0.06f;
			}
			else if (shown.out)
			{
				lamp->glow[0] = 0.35f + 0.65f * shown.load;
				lamp->glow[1] = 0.20f + 0.36f * shown.load;
				lamp->glow[2] = 0.02f;
			}
			else
			{
				lamp->glow[0] = 0.03f;
				lamp->glow[1] = 0.14f;
				lamp->glow[2] = 0.17f;
			}
			matrix = worn;
			vr_hook_worn_place(&worn, VR_HOOK_SPOOL_X, VR_HOOK_SPOOL_Z, &matrix.position);
			for (k = 0; k < 3; k++)
			{
				matrix.forward.n[k] = worn.forward.n[k] * c - worn.up.n[k] * s;
				matrix.up.n[k] = worn.up.n[k] * c + worn.forward.n[k] * s;
			}
			vr_hook_part_add(&scene, VR_HOOK_PART_SPOOL, TRUE, &matrix);
			vr_hook_worn_place(&worn, VR_HOOK_MUZZLE_X, VR_HOOK_MUZZLE_Z, &muzzle);
			if (!shown.out)
			{
				matrix = worn;
				vr_hook_worn_place(&worn, VR_HOOK_REST_X, VR_HOOK_MUZZLE_Z, &matrix.position);
				vr_hook_claw_add(&scene, TRUE, &matrix, vr_hook_look.hand[hand].open * VR_HOOK_OPEN);
			}
		}
		else
		{
			/* (no arms: from the hand itself) */
			muzzle = shown.hand;
		}
		if (shown.out)
		{
			struct vr_hook_cable cable;
			struct vr_hook_strand *strand;
			real_vector3d way, bitten;
			real_point3d from = muzzle;
			real length, larger, hang;
			short bend;

			/* (round its corners: a tight strand to each, and the claw's from the
			last) */
			vr_hook_cable_from(hand, &muzzle, &cable);
			for (bend = 0; bend < cable.point_count - 1; bend++)
			{
				if (scene.strand_count >= VR_HOOK_STRANDS - 1)
					break;
				strand = &scene.strands[scene.strand_count++];
				csmemcpy(strand->from, from.n, sizeof(strand->from));
				from = cable.points[bend];
				csmemcpy(strand->to, from.n, sizeof(strand->to));
			}
			strand = &scene.strands[scene.strand_count++];
			vector_from_points3d(&from, &cable.points[cable.point_count - 1], &way);
			length = magnitude3d(&way);
			if (length > 0.0f)
				scale_vector3d(&way, 1.0f / length, &way);
			else
				way = worn.forward;
			/* (as it bites, it is turned to what it bit) */
			for (k = 0; k < 3; k++)
				bitten.n[k] = way.n[k] - 0.7f * shown.normal.n[k] * vr_hook_look.hand[hand].open;
			if (normalize3d(&bitten) == 0.0f)
				bitten = way;
			matrix.forward = bitten;
			perpendicular3d(&matrix.forward, &matrix.up);
			normalize3d(&matrix.up);
			cross_product3d(&matrix.up, &matrix.forward, &matrix.left);
			larger = PIN((distance3d(&muzzle, &cable.points[cable.point_count - 1]) / metre - VR_HOOK_CLAW_NEAR) / (VR_HOOK_CLAW_FAR - VR_HOOK_CLAW_NEAR),
				0.0f, 1.0f);
			matrix.scale = metre * 0.01f * (1.0f + (VR_HOOK_CLAW_LARGER - 1.0f) * larger);
			for (k = 0; k < 3; k++)
			{
				matrix.position.n[k] = from.n[k] + way.n[k] * length -
					bitten.n[k] * VR_HOOK_TIP * matrix.scale;
			}
			vr_hook_claw_add(&scene, FALSE, &matrix, vr_hook_look.hand[hand].open * VR_HOOK_OPEN);
			hang = vr_hook_look.hand[hand].hang;
			for (k = 0; k < 3; k++)
			{
				strand->from[k] = from.n[k];
				strand->to[k] = matrix.position.n[k] - matrix.forward.n[k] * 2.1f * matrix.scale;
			}
			/* (a cable longer than its way by so much hangs so far: the hand's
			strand) */
			if (cable.point_count > 1)
			{
				strand = &scene.strands[scene.strand_count - cable.point_count];
				length = distance3d(&muzzle, &cable.points[0]);
			}
			strand->hang[0] = MIN((real)sqrt(0.375f * length * MAX(hang, 0.0f)), VR_HOOK_HANG_MOST * length);
			strand->hang[1] = VR_HOOK_WAVE * metre * 0.01f * vr_hook_look.hand[hand].wave * MIN(length / metre / 4.0f, 1.0f);
			strand->hang[2] = vr_hook_look.hand[hand].turn;
		}
		if (shown.aims)
		{
			struct vr_hook_mark *mark = &scene.marks[scene.mark_count++];

			for (k = 0; k < 3; k++)
				mark->place[k] = shown.mark.n[k];
			if (shown.in_reach)
				*(real_vector3d *)mark->normal = shown.mark_normal;
			else
				vector_from_points3d(&shown.mark, &global_window_parameters.camera.position, (real_vector3d *)mark->normal);
			normalize3d((real_vector3d *)mark->normal);
			mark->colour[0] = shown.in_reach ? 0.15f : 1.0f;
			mark->colour[1] = shown.in_reach ? 1.0f : 0.16f;
			mark->colour[2] = shown.in_reach ? 0.35f : 0.10f;
			mark->colour[3] = shown.in_reach ? 0.9f : 0.6f;
		}
	}
	vr_hook_gl_draw(&scene);
}

#endif
