/*
VR_HOOK_DRAW.C

What the player sees of the grappling hook (vr.hook): a launcher on each
forearm, on the back of the hand's side, its claw in the muzzle; the cable
from there, and not from where a tick had the hand, to the claw, which flies,
bites with its prongs open and comes back; and the mark where it would bite.
vr_hook.c has the hook, vr_hook_gl.c draws.
And what anyone sees of another player's, on a VR server (network_vr_hook.c).
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_hook.h"
#include "vr_hook_draw.h"
#include "vr_hook_gl.h"
#include "vr_input.h"
#include "network_distributed.h"
#include "network_vr.h"
#include "network_vr_body.h"
#include "network_vr_hook.h"
#include "game/players.h"
#include "interface/first_person_weapons.h"
#include "objects/objects.h"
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

/* another player's: the claw goes on so fast between their machine's words
(metres a second, vr_hook.c's), comes back in so long, and the launchers are
drawn so near (metres) */
#define VR_HOOK_OTHER_SPEED 137.0f
#define VR_HOOK_OTHER_BACK 0.18f
#define VR_HOOK_OTHER_NEAR 60.0f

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
	real_matrix4x3 const *forearm,
	real kick,
	real metre,
	real_matrix4x3 *worn)
{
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
			worn->forward.n[k] * (VR_HOOK_WORN_BACK + VR_HOOK_KICK * kick) * centimetre +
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

/* the launcher and its spool, that turned so far (radians); its lamp */
static struct vr_hook_part *vr_hook_launcher_add(
	struct vr_hook_scene *scene,
	boolean in_hand,
	real_matrix4x3 const *worn,
	real spool)
{
	real c = (real)cos(spool), s = (real)sin(spool);
	real_matrix4x3 matrix = *worn;
	short k;

	vr_hook_part_add(scene, VR_HOOK_PART_LAUNCHER, in_hand, worn);
	vr_hook_worn_place(worn, VR_HOOK_SPOOL_X, VR_HOOK_SPOOL_Z, &matrix.position);
	for (k = 0; k < 3; k++)
	{
		matrix.forward.n[k] = worn->forward.n[k] * c - worn->up.n[k] * s;
		matrix.up.n[k] = worn->up.n[k] * c + worn->forward.n[k] * s;
	}
	vr_hook_part_add(scene, VR_HOOK_PART_SPOOL, in_hand, &matrix);
	return vr_hook_part_add(scene, VR_HOOK_PART_LAMP, in_hand, worn);
}

/* the lamp of a launcher that does not aim: its hook out, by its load, or not */
static void vr_hook_lamp(
	struct vr_hook_part *lamp,
	boolean out,
	real load)
{
	lamp->glow[0] = out ? 0.35f + 0.65f * load : 0.03f;
	lamp->glow[1] = out ? 0.20f + 0.36f * load : 0.14f;
	lamp->glow[2] = out ? 0.02f : 0.17f;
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

/* how a cable and its claw look: the prongs, how much longer than its way it
is (world units), its wave, 0 to 1, and that's turn */
struct vr_hook_line_look
{
	real open, hang, wave, turn;
};

/* a cable from the muzzle round its corners to the claw, the last place */
static void vr_hook_line_add(
	struct vr_hook_scene *scene,
	real metre,
	real_point3d const *muzzle,
	real_point3d const *points,
	short point_count,
	real_vector3d const *normal,
	struct vr_hook_line_look const *look)
{
	struct vr_hook_strand *strand, *first;
	real_matrix4x3 matrix;
	real_vector3d way, bitten;
	real_point3d const *claw = &points[point_count - 1];
	real_point3d from = *muzzle;
	real length, larger;
	short bend, k;

	if (point_count < 1 || scene->strand_count + point_count > VR_HOOK_STRANDS)
		return;
	first = &scene->strands[scene->strand_count];
	/* (a tight strand to each corner, and the claw's from the last) */
	for (bend = 0; bend < point_count - 1; bend++)
	{
		strand = &scene->strands[scene->strand_count++];
		csmemcpy(strand->from, from.n, sizeof(strand->from));
		from = points[bend];
		csmemcpy(strand->to, from.n, sizeof(strand->to));
	}
	strand = &scene->strands[scene->strand_count++];
	vector_from_points3d(&from, claw, &way);
	length = magnitude3d(&way);
	if (length > 0.0f)
		scale_vector3d(&way, 1.0f / length, &way);
	else
		way = *global_up3d;
	/* (as it bites, it is turned to what it bit) */
	for (k = 0; k < 3; k++)
		bitten.n[k] = way.n[k] - 0.7f * normal->n[k] * look->open;
	if (normalize3d(&bitten) == 0.0f)
		bitten = way;
	matrix.forward = bitten;
	perpendicular3d(&matrix.forward, &matrix.up);
	normalize3d(&matrix.up);
	cross_product3d(&matrix.up, &matrix.forward, &matrix.left);
	larger = PIN((distance3d(muzzle, claw) / metre - VR_HOOK_CLAW_NEAR) / (VR_HOOK_CLAW_FAR - VR_HOOK_CLAW_NEAR),
		0.0f, 1.0f);
	matrix.scale = metre * 0.01f * (1.0f + (VR_HOOK_CLAW_LARGER - 1.0f) * larger);
	for (k = 0; k < 3; k++)
		matrix.position.n[k] = claw->n[k] - bitten.n[k] * VR_HOOK_TIP * matrix.scale;
	vr_hook_claw_add(scene, FALSE, &matrix, look->open * VR_HOOK_OPEN);
	for (k = 0; k < 3; k++)
	{
		strand->from[k] = from.n[k];
		strand->to[k] = matrix.position.n[k] - matrix.forward.n[k] * 2.1f * matrix.scale;
	}
	/* (a cable longer than its way by so much hangs so far: the hand's
	strand) */
	if (point_count > 1)
		length = distance3d(muzzle, &points[0]);
	first->hang[0] = MIN((real)sqrt(0.375f * length * MAX(look->hang, 0.0f)), VR_HOOK_HANG_MOST * length);
	first->hang[1] = VR_HOOK_WAVE * metre * 0.01f * look->wave * MIN(length / metre / 4.0f, 1.0f);
	first->hang[2] = look->turn;
}

static void vr_hook_scene_light(
	struct vr_hook_scene *scene,
	long unit_index)
{
	/* (a network game may take the unit away between a tick and its picture) */
	struct render_lighting const *lighting = object_try_and_get(unit_index) ?
		object_get_cached_render_lighting(unit_index, FLT_MAX) : NULL;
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

void vr_hook_hands_clip(
	float clip[16])
{
	struct render_frustum frustum = global_window_parameters.frustum;

	render_camera_hack_frustum_z(&frustum, rasterizer_globals.first_person_weapon_near_clip_distance,
		rasterizer_globals.first_person_weapon_far_clip_distance);
	vr_hook_clip(&frustum, clip);
}

/* nothing in it yet: a player's, by their light */
static void vr_hook_scene_begin(
	struct vr_hook_scene *scene,
	real metre,
	long unit_index)
{
	struct render_frustum frustum = global_window_parameters.frustum;
	short k;

	csmemset(scene, 0, sizeof(*scene));
	vr_hook_clip(&frustum, scene->world);
	/* (the depth the hands were drawn with) */
	vr_hook_hands_clip(scene->hands);
	for (k = 0; k < 3; k++)
		scene->eye[k] = global_window_parameters.camera.position.n[k];
	scene->metre = metre;
	scene->pixel = 2.0f / (real)fabs(frustum.projection_matrix[0][0]);
	vr_hook_scene_light(scene, unit_index);
}

/* another player's, as last seen: when (milliseconds), and each hand's */
struct vr_hook_other
{
	boolean out;
	byte shots;
	real way, kick, spool, length;
	struct vr_hook_line_look look;
};

static struct
{
	unsigned long time;
	struct vr_hook_other hands[MAXIMUM_TRACKED_PLAYERS][VR_HAND_COUNT];
} vr_hook_others;

/* a hand's hook since the last view of it: the claw goes on between its
machine's words. `points`: the cable's; how many, 0 for none out */
static short vr_hook_other_step(
	struct vr_hook_other *other,
	struct network_vr_hook const *hook,
	real metre,
	real seconds,
	real_point3d const *muzzle,
	real_point3d points[VR_HOOK_CABLE_POINTS])
{
	real_point3d claw;
	real length = 0.0f, whole, turned;
	short count = 0, k;

	if (hook && hook->kind >= _network_vr_hook_object)
	{
		real_matrix4x3 const *nodes;

		/* (what it bit is drawn between the ticks, and the claw with it) */
		if (!network_vr_hook_place(hook, &claw))
			hook = NULL;
		else if ((nodes = render_interpolation_object_node_matrices(hook->object_index)) != NULL)
			matrix4x3_transform_point(&nodes[hook->node_index], &hook->claw, &claw);
	}
	else if (hook)
		claw = hook->claw;
	other->kick = vr_hook_toward(other->kick, 0.0f, seconds, VR_HOOK_KICK_EASE);
	other->look.turn = (real)fmod(other->look.turn + VR_HOOK_WAVE_TURN * seconds, 6.2831853);
	if (!hook)
	{
		other->out = FALSE;
		other->look.open = vr_hook_toward(other->look.open, 0.0f, seconds, 0.05f);
	}
	else
	{
		whole = distance3d(muzzle, &claw);
		if (!other->out || other->shots != hook->shots)
		{
			other->kick = other->look.wave = 1.0f;
			other->look.hang = other->length = other->way = 0.0f;
		}
		other->out = TRUE;
		other->shots = hook->shots;
		if (hook->state == _network_vr_hook_holds)
		{
			other->way = 1.0f;
			other->look.wave = vr_hook_toward(other->look.wave, 0.0f, seconds, VR_HOOK_WAVE_EASE);
		}
		else if (hook->state == _network_vr_hook_flies)
		{
			other->way = MAX(other->way, hook->way);
			if (whole > 0.0f)
				other->way = MIN(other->way + VR_HOOK_OTHER_SPEED * metre * seconds / whole, 1.0f);
		}
		else
			other->way = MAX(MIN(other->way, hook->way) - seconds / VR_HOOK_OTHER_BACK, 0.0f);
		if (hook->state == _network_vr_hook_holds)
		{
			for (; count < hook->bend_count && count < VR_HOOK_CABLE_POINTS - 1; count++)
				points[count] = hook->bends[count];
		}
		for (k = 0; k < 3; k++)
			points[count].n[k] = muzzle->n[k] + (claw.n[k] - muzzle->n[k]) * other->way;
		count++;
		for (k = 0; k < count; k++)
			length += distance3d(k ? &points[k - 1] : muzzle, &points[k]);
		other->look.hang = vr_hook_toward(other->look.hang, hook->slack * length, seconds, VR_HOOK_HANG_EASE);
		other->look.open = hook->state == _network_vr_hook_holds ? 1.0f :
			PIN((other->way - VR_HOOK_OPENS) / (1.0f - VR_HOOK_OPENS), 0.0f, 1.0f);
	}
	turned = (length - other->length) / (VR_HOOK_SPOOL_RADIUS * VR_HOOK_CENTIMETRE);
	turned = PIN(turned, -VR_HOOK_SPOOL_FASTEST * seconds, VR_HOOK_SPOOL_FASTEST * seconds);
	other->spool = (real)fmod(other->spool + turned, 6.2831853);
	other->length = length;
	return count;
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
	real metre = vr_hook_metre();
	int hand;
	short k;

	if (!vr_input_hook_worn() || !(metre > 0.0f))
		return;
	vr_hook_scene_begin(&scene, metre, unit_index);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hook_shown shown;
		struct vr_hook_part *lamp;
		real_matrix4x3 worn, matrix;
		real_point3d muzzle;

		vr_hook_shown_get(hand, &shown);
		if (vr_hook_look.hand[hand].valid)
		{
			vr_hook_worn(hand, &vr_hook_look.hand[hand].forearm, vr_hook_look.hand[hand].kick, metre, &worn);
			lamp = vr_hook_launcher_add(&scene, TRUE, &worn, vr_hook_look.hand[hand].spool);
			if (shown.aims)
			{
				lamp->glow[0] = shown.in_reach ? 0.10f : 1.0f;
				lamp->glow[1] = shown.in_reach ? 1.0f : 0.10f;
				lamp->glow[2] = shown.in_reach ? 0.25f : 0.06f;
			}
			else
				vr_hook_lamp(lamp, shown.out, shown.load);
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
			struct vr_hook_line_look look;

			vr_hook_cable_from(hand, &muzzle, &cable);
			look.open = vr_hook_look.hand[hand].open;
			look.hang = vr_hook_look.hand[hand].hang;
			look.wave = vr_hook_look.hand[hand].wave;
			look.turn = vr_hook_look.hand[hand].turn;
			vr_hook_line_add(&scene, metre, &muzzle, cable.points, cable.point_count, &shown.normal, &look);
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
			mark->colour[3] = (shown.in_reach ? 0.9f : 0.6f) * shown.mark_shown;
		}
	}
	vr_hook_gl_draw(&scene);
}

void vr_hook_draw_others(
	void)
{
	static struct vr_hook_scene scene;
	unsigned long now;
	real seconds;
	long player;

	if (!network_vr_hook_rules() || !network_vr_bodies())
		return;
	now = system_milliseconds();
	seconds = PIN((real)(now - vr_hook_others.time) * 0.001f, 0.0f, 0.1f);
	vr_hook_others.time = now;
	for (player = data_next_index(player_data, NONE); player != NONE; player = data_next_index(player_data, player))
	{
		short player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player);
		struct network_vr_pose const *pose = network_vr_pose_get(player);
		long unit_index = player_get(player)->unit_index;
		struct object_datum const *unit = object_try_and_get(unit_index);
		real_vector3d away;
		boolean near;
		int hand;

		/* (this machine's own have none: vr_hook_draw) */
		if (!pose || !unit || player_index >= MAXIMUM_TRACKED_PLAYERS)
			continue;
		vector_from_points3d(&global_window_parameters.camera.position, &unit->object.position, &away);
		near = magnitude3d(&away) < VR_HOOK_OTHER_NEAR * 100.0f * VR_HOOK_CENTIMETRE;
		vr_hook_scene_begin(&scene, 100.0f * VR_HOOK_CENTIMETRE, unit_index);
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			struct vr_hook_other *other = &vr_hook_others.hands[player_index][hand];
			struct network_vr_hook const *hook = network_vr_hook_get(player, (short)hand);
			real_point3d muzzle, points[VR_HOOK_CABLE_POINTS];
			real_matrix4x3 forearm, worn, matrix;
			boolean arm = (near || hook) && network_vr_body_forearm(unit_index, (short)hand, &forearm);
			short count;

			if (arm)
			{
				vr_hook_worn(hand, &forearm, other->kick, scene.metre * forearm.scale, &worn);
				vr_hook_worn_place(&worn, VR_HOOK_MUZZLE_X, VR_HOOK_MUZZLE_Z, &muzzle);
			}
			else
				point_from_line3d(&unit->object.position, &pose->hands[hand], 1.0f, &muzzle);
			count = vr_hook_other_step(other, hook, scene.metre, seconds, &muzzle, points);
			if (arm)
			{
				vr_hook_lamp(vr_hook_launcher_add(&scene, FALSE, &worn, other->spool), count > 0,
					hook && hook->state == _network_vr_hook_holds ? 1.0f : 0.0f);
				if (!count)
				{
					matrix = worn;
					vr_hook_worn_place(&worn, VR_HOOK_REST_X, VR_HOOK_MUZZLE_Z, &matrix.position);
					vr_hook_claw_add(&scene, FALSE, &matrix, other->look.open * VR_HOOK_OPEN);
				}
			}
			if (count)
				vr_hook_line_add(&scene, scene.metre, &muzzle, points, count, &hook->normal, &other->look);
		}
		if (scene.part_count || scene.strand_count)
			vr_hook_gl_draw(&scene);
	}
}

#endif
