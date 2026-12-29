/*
VR_FEET.C

The feet of the headsets' players' bodies, still where they bear. Their
cycle goes on by the ground covered (vr_gait.c), but no animation's foot goes
back under the body quite as fast as the body goes on: it slid some 9 cm a
step at a walk, and most of that as the weight goes from the heel to the ball.

So the end of the sole that is on the ground, the heel first and then the
ball, is held where it came down: as far as it would go over the ground in the
frame, the foot is drawn back. A foot in the air goes on faster than the body
does, which tells it from one that bears (one that comes down is drawn back
over the ground); it is given back to its animation there, before it comes
down again. What is drawn is all that changes: the
cycle, and with it the sound of a step, is as it was.
*/
#include "cseries.h"
#include "math/real_math.h"
#include "network_distributed.h"
#include "vr_feet.h"
#include <math.h>

/* a sole bears, wholly, up to the first of the body's own speed over the
ground, and not at all from the second on */
#define VR_FEET_BEARS 0.8f
#define VR_FEET_RISES 1.05f
/* the body goes at least so fast (world units a tick: 0.3 metres a second) */
#define VR_FEET_GOES 0.0033f
/* ... and while its lower end is so near the ground (world units: 2.5 cm,
and not at all from 4.5) */
#define VR_FEET_LOW 0.0082f
#define VR_FEET_HIGH 0.0148f
/* the weight is on the lower end of the sole, and between them within this
(world units: 1.2 cm) */
#define VR_FEET_LEVEL 0.004f
/* a foot in the air is its animation's again in about this long (ticks) */
#define VR_FEET_BACK 2.5f
/* the furthest a foot is held from its animation's place (world units: 20 cm) */
#define VR_FEET_MOST 0.066f
/* a longer time between two frames than this is none (ticks) */
#define VR_FEET_FRAME 4.0f

static struct vr_feet
{
	long unit_index;
	long tick;
	real fraction;
	real_point3d origin;
	real_point3d soles[2][NUMBER_OF_VR_SOLE_ENDS];
	real_vector3d shift[2];
} vr_feet[MAXIMUM_TRACKED_PLAYERS];

/* how far a point went, level (world units) */
static real vr_feet_went(
	real_point3d const *from,
	real_point3d const *to,
	real_vector3d *way)
{
	way->i = to->x - from->x;
	way->j = to->y - from->y;
	way->k = 0.0f;
	return (real)sqrt(way->i * way->i + way->j * way->j);
}

static void vr_foot_hold(
	real_point3d const was[NUMBER_OF_VR_SOLE_ENDS],
	real_point3d const now[NUMBER_OF_VR_SOLE_ENDS],
	real_vector3d const *way,
	real body,
	real ground,
	real ticks,
	real_vector3d *shift)
{
	real_vector3d ends[NUMBER_OF_VR_SOLE_ENDS], went;
	real on_ball, bears = 0.0f, far;

	vr_feet_went(&was[_vr_sole_heel], &now[_vr_sole_heel], &ends[_vr_sole_heel]);
	vr_feet_went(&was[_vr_sole_ball], &now[_vr_sole_ball], &ends[_vr_sole_ball]);
	on_ball = PIN(0.5f + (now[_vr_sole_heel].z - now[_vr_sole_ball].z) / (2.0f * VR_FEET_LEVEL), 0.0f, 1.0f);
	went.i = ends[_vr_sole_heel].i + (ends[_vr_sole_ball].i - ends[_vr_sole_heel].i) * on_ball;
	went.j = ends[_vr_sole_heel].j + (ends[_vr_sole_ball].j - ends[_vr_sole_heel].j) * on_ball;
	if (body > VR_FEET_GOES * ticks)
	{
		far = (went.i * way->i + went.j * way->j) / (body * body);
		bears = PIN((VR_FEET_RISES - far) / (VR_FEET_RISES - VR_FEET_BEARS), 0.0f, 1.0f);
		far = MIN(now[_vr_sole_heel].z, now[_vr_sole_ball].z) - ground;
		bears *= PIN((VR_FEET_HIGH - far) / (VR_FEET_HIGH - VR_FEET_LOW), 0.0f, 1.0f);
	}
	far = 1.0f - (1.0f - bears) * (1.0f - (real)exp(-ticks / VR_FEET_BACK));
	shift->i = shift->i * far - went.i * bears;
	shift->j = shift->j * far - went.j * bears;
	shift->k = 0.0f;
	far = (real)sqrt(shift->i * shift->i + shift->j * shift->j);
	if (far > VR_FEET_MOST)
	{
		shift->i *= VR_FEET_MOST / far;
		shift->j *= VR_FEET_MOST / far;
	}
}

void vr_feet_hold(
	short player,
	long unit_index,
	long tick,
	real fraction,
	real_point3d const *origin,
	real_point3d soles[2][NUMBER_OF_VR_SOLE_ENDS],
	boolean goes,
	real_vector3d shift[2])
{
	struct vr_feet *feet = &vr_feet[(player < 0 ? 0 : player) % MAXIMUM_TRACKED_PLAYERS];
	real ticks = (real)(tick - feet->tick) + fraction - feet->fraction;
	real_vector3d way = { 0.0f, 0.0f, 0.0f };
	real body;
	short foot;

	/* (another body, or one not drawn of late: as its animation has it) */
	if (feet->unit_index != unit_index || ticks < 0.0f || ticks > VR_FEET_FRAME)
		csmemset(feet->shift, 0, sizeof(feet->shift));
	else if (ticks > 0.0f)
	{
		body = goes ? vr_feet_went(&feet->origin, origin, &way) : 0.0f;
		for (foot = 0; foot < 2; foot++)
			vr_foot_hold(feet->soles[foot], soles[foot], &way, body, origin->z, ticks, &feet->shift[foot]);
	}
	if (feet->unit_index != unit_index || ticks != 0.0f)
	{
		feet->unit_index = unit_index;
		feet->tick = tick;
		feet->fraction = fraction;
		feet->origin = *origin;
		csmemcpy(feet->soles, soles, sizeof(feet->soles));
	}
	shift[0] = feet->shift[0];
	shift[1] = feet->shift[1];
}
