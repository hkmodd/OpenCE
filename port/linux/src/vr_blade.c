/*
VR_BLADE.C

How a blade held in a hand moves, how hard it cuts what it passes through, and
which cut is one wound.

A stroke is told from a touch by how fast the blade's own point that touches
goes in the player's own space, where no walk, no turn and no vehicle moves it.
Across the blade (a slash) the wrist does as much as the arm: of the 179 blows
a player struck in an evening (vr_trace), the point 60 cm ahead of the hand went
8.6 m/s or more in 95 of 100, the hand itself 2.5. Along it (a thrust) there is
only the arm. So a slash is a whole blow from VR_BLADE_SLASH, a thrust from
VR_BLADE_THRUST; slower, less, by the square, down to nothing: a blade that
rests on a body, or that a turned wrist brings through a friend's, does no more
than touch. A wrist alone, however fast, is not a whole blow.
*/

#ifndef HALO_GLES

#include "vr_blade.h"

#include <math.h>
#include <string.h>

/* across the blade: from nothing to a whole blow (metres a second) */
#define VR_BLADE_TOUCH 2.0f
#define VR_BLADE_SLASH 6.0f
/* along it, with the point ahead */
#define VR_BLADE_PUSH 1.2f
#define VR_BLADE_THRUST 2.8f
/* the hand's own speed that makes a slash a whole one, and what it is of one
with the hand still */
#define VR_BLADE_ARM 1.2f
#define VR_BLADE_WRIST 0.35f
/* faster than this is no arm, but the tracking finding the hand again */
#define VR_BLADE_MOST 15.0f
/* a velocity is over this long: a tracker's noise is not one (seconds) */
#define VR_BLADE_OVER 0.022f
/* a pass is over when nothing touched it for this long */
#define VR_BLADE_APART 0.15f
/* a wound is made no deeper by less than this, but to a whole one */
#define VR_BLADE_STEP 0.15f
/* a blade held across a blow is within 40 cm of its way, and 40 degrees or
more off it (the cosine, squared) */
#define VR_BLADE_MEETS 0.4f
#define VR_BLADE_ALONG 0.587f
/* how fast what is heard follows the blade (seconds), and what is still */
#define VR_BLADE_HEARD_RISES 0.03f
#define VR_BLADE_HEARD_FALLS 0.12f
#define VR_BLADE_HEARD_AT 0.6f
#define VR_BLADE_STILL 0.25f

static float vr_blade_length(float const v[3])
{
	return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

void vr_blade_reset(struct vr_blade *blade)
{
	memset(blade, 0, sizeof(*blade));
}

void vr_blade_move(struct vr_blade *blade, float const place[3], float const along[3], float seconds)
{
	float velocity[3], speed;
	int index;

	for (index = 0; index < VR_BLADE_WOUNDS; index++)
	{
		blade->wounds[index].since += seconds;
		if (blade->wounds[index].since > VR_BLADE_APART)
			blade->wounds[index].object = 0;
	}
	/* (a frame that took no time has the last one's place) */
	if (!(seconds > 0.0f) && blade->count)
		return;
	for (index = VR_BLADE_FRAMES - 1; index > 0; index--)
	{
		memcpy(blade->place[index], blade->place[index - 1], sizeof(blade->place[index]));
		memcpy(blade->along[index], blade->along[index - 1], sizeof(blade->along[index]));
		blade->ago[index] = blade->ago[index - 1] + seconds;
	}
	memcpy(blade->place[0], place, sizeof(blade->place[0]));
	memcpy(blade->along[0], along, sizeof(blade->along[0]));
	blade->ago[0] = 0.0f;
	if (blade->count < VR_BLADE_FRAMES)
		blade->count++;
	vr_blade_velocity(blade, VR_BLADE_HEARD_AT, velocity);
	speed = vr_blade_length(velocity);
	blade->heard += (speed - blade->heard) *
		(1.0f - expf(-seconds / (speed > blade->heard ? VR_BLADE_HEARD_RISES : VR_BLADE_HEARD_FALLS)));
	blade->still = speed > VR_BLADE_STILL ? 0.0f : blade->still + seconds;
}

/* the frame that a velocity is from (0: none yet) */
static int vr_blade_from(struct vr_blade const *blade)
{
	int from = 1;

	while (from < blade->count - 1 && blade->ago[from] < VR_BLADE_OVER)
		from++;
	return from < blade->count && blade->ago[from] > 0.0f ? from : 0;
}

void vr_blade_velocity(struct vr_blade const *blade, float reach, float velocity[3])
{
	int from = vr_blade_from(blade), axis;

	velocity[0] = velocity[1] = velocity[2] = 0.0f;
	if (!from)
		return;
	for (axis = 0; axis < 3; axis++)
	{
		velocity[axis] = (blade->place[0][axis] - blade->place[from][axis] +
			reach * (blade->along[0][axis] - blade->along[from][axis])) / blade->ago[from];
	}
}

/* the square of how far a speed is from nothing to all */
static float vr_blade_share(float speed, float nothing, float all)
{
	float share = (speed - nothing) / (all - nothing);

	share = share < 0.0f ? 0.0f : share > 1.0f ? 1.0f : share;
	return share * share;
}

float vr_blade_cut(struct vr_blade const *blade, float reach)
{
	float point[3], hand[3], way[3], ahead = 0.0f, across[3], slash, thrust, arm, length;
	int from = vr_blade_from(blade), axis;

	if (!from)
		return 0.0f;
	/* (the way it lay halfway: a turning blade's point goes across that, and
	not a little along it) */
	for (axis = 0; axis < 3; axis++)
		way[axis] = blade->along[0][axis] + blade->along[from][axis];
	length = vr_blade_length(way);
	if (!(length > 0.0f))
		return 0.0f;
	for (axis = 0; axis < 3; axis++)
		way[axis] /= length;
	vr_blade_velocity(blade, reach, point);
	vr_blade_velocity(blade, 0.0f, hand);
	for (axis = 0; axis < 3; axis++)
		ahead += point[axis] * way[axis];
	for (axis = 0; axis < 3; axis++)
		across[axis] = point[axis] - ahead * way[axis];
	arm = vr_blade_length(hand) / VR_BLADE_ARM;
	if (arm * VR_BLADE_ARM > VR_BLADE_MOST)
		return 0.0f;
	slash = vr_blade_share(vr_blade_length(across), VR_BLADE_TOUCH, VR_BLADE_SLASH) *
		(VR_BLADE_WRIST + (1.0f - VR_BLADE_WRIST) * (arm > 1.0f ? 1.0f : arm));
	thrust = vr_blade_share(ahead, VR_BLADE_PUSH, VR_BLADE_THRUST);
	return slash > thrust ? slash : thrust;
}

float vr_blade_wounds(struct vr_blade *blade, long object, float cut, int whole)
{
	struct vr_blade_wound *wound = NULL;
	int index, place = 0;
	float more;

	for (index = 0; index < VR_BLADE_WOUNDS && !wound; index++)
	{
		if (blade->wounds[index].object == object)
			wound = &blade->wounds[index];
		else if (!blade->wounds[index].object || (blade->wounds[place].object &&
			blade->wounds[index].since > blade->wounds[place].since))
		{
			place = index;
		}
	}
	if (!wound)
	{
		wound = &blade->wounds[place];
		wound->object = object;
		wound->dealt = 0.0f;
	}
	wound->since = 0.0f;
	more = cut - wound->dealt;
	if (!(more > 0.0f) || (cut < 1.0f && (whole || more < VR_BLADE_STEP)))
		return 0.0f;
	wound->dealt = cut;
	return more;
}

int vr_blade_across(float const from[3], float const to[3], float const hand[3], float const point[3], float at[3])
{
	float way[3], blade[3], apart[3], a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f, e = 0.0f, on, along, off = 0.0f, angle;
	int axis;

	for (axis = 0; axis < 3; axis++)
	{
		way[axis] = to[axis] - from[axis];
		blade[axis] = point[axis] - hand[axis];
		apart[axis] = from[axis] - hand[axis];
		a += way[axis] * way[axis];
		b += way[axis] * blade[axis];
		c += blade[axis] * blade[axis];
		d += way[axis] * apart[axis];
		e += blade[axis] * apart[axis];
	}
	if (!(a > 0.0001f) || !(c > 0.0001f))
		return 0;
	/* (held along the way it stops nothing) */
	angle = b * b / (a * c);
	if (angle > VR_BLADE_ALONG)
		return 0;
	/* (where the two lines pass nearest; between the two bodies, and on the
	blade) */
	along = (b * e - c * d) / (a * c - b * b);
	on = (a * e - b * d) / (a * c - b * b);
	if (along < 0.0f || along > 1.0f)
		return 0;
	on = on < 0.0f ? 0.0f : on > 1.0f ? 1.0f : on;
	for (axis = 0; axis < 3; axis++)
	{
		float between = from[axis] + way[axis] * along - (hand[axis] + blade[axis] * on);

		at[axis] = hand[axis] + blade[axis] * on;
		off += between * between;
	}
	return off < VR_BLADE_MEETS * VR_BLADE_MEETS;
}

#endif
