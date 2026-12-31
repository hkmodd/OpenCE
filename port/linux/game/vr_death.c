/*
VR_DEATH.C

What a headset's player sees while dead. The game's camera leaves the head
and flies back from the body for three seconds, up to 18 metres, a flight
nobody asked for and the stomach feels. In a headset the eyes stay where the
player fell, a step behind, so that the body goes down in front of them, and
do not move. A teammate watched afterwards (co-op) is followed from behind,
from one side of the world: their turns do not carry the eyes round.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "physics/collisions.h"
#include "vr_death.h"

#include <math.h>

/* how far behind the place the player fell at, and over it, and behind a
teammate's middle and over it (metres) */
#define VR_DEATH_BACK 1.5f
#define VR_DEATH_OVER 0.3f
#define VR_DEATH_BACK_OF_OTHER 3.0f
#define VR_DEATH_OVER_OTHER 0.8f
/* as near a wall as the eyes come (metres) */
#define VR_DEATH_MARGIN 0.25f

static struct
{
	/* where the eyes were with the player alive */
	boolean lived;
	real_point3d eye;
	/* since the death: what is watched, from where, or from which side */
	boolean dead;
	long watched;
	boolean placed;
	real_point3d place;
	real yaw;
} vr_death;

/* `point` moved `length` along `way`, stopped short of the level's walls */
static void vr_death_step(
	real_point3d *point,
	real_vector3d const *way,
	real length,
	real margin)
{
	struct collision_result collision;
	real_vector3d ray;

	scale_vector3d(way, length + margin, &ray);
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		point, &ray, NONE, &collision))
	{
		length = MAX(0.0f, collision.t * (length + margin) - margin);
	}
	point_from_line3d(point, way, length, point);
}

static void vr_death_behind(
	real_point3d *point,
	real yaw,
	real back,
	real over,
	real metre)
{
	real_vector3d way;

	way.i = way.j = 0.0f;
	way.k = 1.0f;
	vr_death_step(point, &way, over * metre, VR_DEATH_MARGIN * metre);
	way.i = -(real)cos(yaw);
	way.j = -(real)sin(yaw);
	way.k = 0.0f;
	vr_death_step(point, &way, back * metre, VR_DEATH_MARGIN * metre);
}

boolean vr_death_lives(
	real_point3d const *eye)
{
	boolean back = vr_death.dead;

	vr_death.lived = TRUE;
	vr_death.eye = *eye;
	vr_death.dead = FALSE;
	vr_death.placed = FALSE;
	return back;
}

boolean vr_death_eyes(
	long unit_index,
	boolean own,
	real yaw,
	real metre,
	real_point3d *eye)
{
	boolean cut = !vr_death.dead || vr_death.watched != unit_index;
	struct object_datum const *unit;
	real_matrix4x3 const *nodes;

	vr_death.dead = TRUE;
	vr_death.watched = unit_index;
	if (cut)
		vr_death.yaw = yaw;
	if (own)
	{
		if (!vr_death.lived)
			return cut;
		if (!vr_death.placed)
		{
			vr_death.place = vr_death.eye;
			vr_death_behind(&vr_death.place, yaw, VR_DEATH_BACK, VR_DEATH_OVER, metre);
			vr_death.placed = TRUE;
		}
		*eye = vr_death.place;
		return cut;
	}
	unit = object_try_and_get(unit_index);
	if (!unit)
		return cut;
	/* (as it is drawn, between the ticks) */
	nodes = render_interpolation_object_node_matrices(unit_index);
	*eye = nodes ? nodes[0].position : unit->object.bounding_sphere_center;
	vr_death_behind(eye, vr_death.yaw, VR_DEATH_BACK_OF_OTHER, VR_DEATH_OVER_OTHER, metre);
	return cut;
}

void vr_death_reset(
	void)
{
	csmemset(&vr_death, 0, sizeof(vr_death));
	vr_death.watched = NONE;
}

#endif
