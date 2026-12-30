/*
VR_GHOST.C

A Ghost's two sticks in the headset's player's hands: what each asks for
(vr_wheel.c takes hold of them and draws them, vr_view.c gives the game what
comes of it).

The left moves it, and does nothing else: ahead, back and to the sides. The
right aims, and does nothing else: the Ghost turns toward its sight, as it
turns toward a pad's. (The other way round with the move stick on the right.)
The head only looks.

The sight is held in the world, as a pad's is, not carried by the vehicle: a
hand that is still, or lets go, leaves it where it is, over rough ground and
while the vehicle still turns after it. It is moved by the hand's turn alone.
The place of the fist says nothing: the arms hang from one body, and the arm
that pushes ahead takes the other's hand with it (measured in a player's
rides: the right fist follows the left's, 0.4 to 0.8 of it; its turn does
not, 0.1).

Near its middle the hand points: the sight goes as far as the hand turns,
times a gain, and no further. Past that it goes on by itself, faster the
further the hand is turned. A person brings such a sight to its mark sooner
than one that only has a speed, whose middle must be found again to stop it,
and no spring tells a hand in the air where that is. Nor must this one know:
the middle comes slowly to where the hand rests, moving no sight.
*/

#include "vr_ghost.h"
#include <math.h>
#include <string.h>

#define VR_GHOST_PI 3.14159265f
/* the sight's way for the hand's */
#define VR_GHOST_GAIN 0.75f
/* the hand's turn past which the sight goes on by itself, and that of its
greatest speed (radians: 10 and 40 degrees), how much of the way between is
its square's, and that speed to the sides and up (radians a second: 110
degrees, what a Ghost can follow less than its hard turn behind, and 50) */
#define VR_GHOST_RING 0.1745f
#define VR_GHOST_FULL 0.6981f
#define VR_GHOST_BEND 0.4f
#define VR_GHOST_TURN 1.92f
#define VR_GHOST_LIFT 0.873f
/* how slowly the middle comes to where the hand rests (seconds) */
#define VR_GHOST_REST 3.0f
/* the sight's furthest from where the vehicle faces (radians: 42 degrees; on
the ground a Ghost that turns by 45 loses its grip: vehicles.c), and from its
own pitch, down and up (the guns' own: 45 and 20 degrees), and how slowly
that is taken for its own (seconds: the ground's bumps are not) */
#define VR_GHOST_AHEAD 0.733f
#define VR_GHOST_LOWEST 0.785f
#define VR_GHOST_HIGHEST 0.349f
#define VR_GHOST_EASE 0.25f
/* a push this near an axis is along it (radians: 18 degrees) */
#define VR_GHOST_STRAIGHT 0.314f

static float vr_ghost_pin(
	float value,
	float least,
	float most)
{
	return value > least ? value < most ? value : most : least;
}

static float vr_ghost_wrap(
	float angle)
{
	return (float)atan2(sin(angle), cos(angle));
}

static void vr_ghost_cross(
	float const a[3],
	float const b[3],
	float result[3])
{
	int axis;

	for (axis = 0; axis < 3; axis++)
	{
		int next = (axis + 1) % 3, last = (axis + 2) % 3;

		result[axis] = a[next] * b[last] - a[last] * b[next];
	}
}

/* the turn that takes one pair of axes to another: its axis, as long as its
angle. Each pair square and one long */
static void vr_ghost_turn(
	float const from_thumb[3],
	float const from_wrist[3],
	float const thumb[3],
	float const wrist[3],
	float turn[3])
{
	float from[3][3], to[3][3], length, cosine = -1.0f;
	int axis, pair;

	memcpy(from[0], from_thumb, sizeof(from[0]));
	memcpy(from[1], from_wrist, sizeof(from[1]));
	vr_ghost_cross(from[0], from[1], from[2]);
	memcpy(to[0], thumb, sizeof(to[0]));
	memcpy(to[1], wrist, sizeof(to[1]));
	vr_ghost_cross(to[0], to[1], to[2]);
	turn[0] = turn[1] = turn[2] = 0.0f;
	for (pair = 0; pair < 3; pair++)
	{
		float across[3];

		vr_ghost_cross(from[pair], to[pair], across);
		for (axis = 0; axis < 3; axis++)
		{
			turn[axis] += across[axis] * 0.5f;
			cosine += from[pair][axis] * to[pair][axis];
		}
	}
	length = (float)sqrt(turn[0] * turn[0] + turn[1] * turn[1] + turn[2] * turn[2]);
	cosine *= 0.5f;
	/* (turn is as long as the angle's sine) */
	for (axis = 0; axis < 3; axis++)
		turn[axis] *= length > 0.0001f ? (float)atan2(length, cosine) / length : 1.0f;
}

/* how fast the sight goes on by itself, of its most, with the hand this far
from its middle */
static float vr_ghost_going(
	float away)
{
	float part = vr_ghost_pin(((float)fabs(away) - VR_GHOST_RING) / (VR_GHOST_FULL - VR_GHOST_RING), 0.0f, 1.0f);

	part *= 1.0f - VR_GHOST_BEND + VR_GHOST_BEND * part;
	return away < 0.0f ? -part : part;
}

void vr_ghost_hand_update(
	struct vr_ghost_hand *state,
	float const thumb[3],
	float const wrist[3],
	int jumped,
	float seconds,
	float moved[2])
{
	static float const speeds[2] = { VR_GHOST_TURN, VR_GHOST_LIFT };
	float square[3], turned[3], before[2], now[2], along, length;
	int axis;

	/* (the wrist's way square to the thumb's) */
	along = thumb[0] * wrist[0] + thumb[1] * wrist[1] + thumb[2] * wrist[2];
	for (axis = 0; axis < 3; axis++)
		square[axis] = wrist[axis] - thumb[axis] * along;
	length = (float)sqrt(square[0] * square[0] + square[1] * square[1] + square[2] * square[2]);
	moved[0] = moved[1] = 0.0f;
	/* (a wrist straight over its stick has no way about it) */
	if (!(length > 0.1f))
		return;
	for (axis = 0; axis < 3; axis++)
		square[axis] /= length;
	if (!state->held)
	{
		memset(state, 0, sizeof(*state));
		state->held = 1;
		memcpy(state->thumb, thumb, sizeof(state->thumb));
		memcpy(state->wrist, square, sizeof(state->wrist));
	}
	/* twisted to the left or tilted to the left, it turns to the left;
	tilted back, it points up. (`before`, as it was) */
	before[0] = state->turned[2] - state->turned[1];
	before[1] = state->turned[0];
	/* (turned by something else, it goes on from where it is, as far from its
	middle as it was) */
	if (jumped)
	{
		memcpy(state->thumb, thumb, sizeof(state->thumb));
		memcpy(state->wrist, square, sizeof(state->wrist));
		for (axis = 0; axis < 2; axis++)
		{
			state->middle[axis] -= before[axis];
			before[axis] = 0.0f;
		}
	}
	vr_ghost_turn(state->thumb, state->wrist, thumb, square, turned);
	now[0] = turned[2] - turned[1];
	now[1] = turned[0];
	memcpy(state->turned, turned, sizeof(state->turned));
	state->going = 0;
	for (axis = 0; axis < 2; axis++)
	{
		float away;

		away = now[axis] - state->middle[axis];
		moved[axis] = (now[axis] - before[axis]) * VR_GHOST_GAIN + vr_ghost_going(away) * speeds[axis] * seconds;
		if (fabs(away) > VR_GHOST_RING)
			state->going = 1;
		else
			state->middle[axis] += away * (1.0f - (float)exp(-seconds / VR_GHOST_REST));
	}
}

void vr_ghost_straight(
	float push[2])
{
	float length = (float)sqrt(push[0] * push[0] + push[1] * push[1]);
	float quarter = VR_GHOST_PI * 0.5f;
	float angle, nearest, off;

	if (!(length > 0.0f))
		return;
	angle = (float)atan2(push[0], push[1]);
	nearest = (float)floor(angle / quarter + 0.5f) * quarter;
	off = angle - nearest;
	/* (half way between two axes it is where it was) */
	off = (off < 0.0f ? -1.0f : 1.0f) * quarter * 0.5f *
		vr_ghost_pin(((float)fabs(off) - VR_GHOST_STRAIGHT) / (quarter * 0.5f - VR_GHOST_STRAIGHT), 0.0f, 1.0f);
	push[0] = length * (float)sin(nearest + off);
	push[1] = length * (float)cos(nearest + off);
}

void vr_ghost_aim_update(
	struct vr_ghost_aim *aim,
	float yaw,
	float pitch,
	float const moved[2],
	float seconds)
{
	if (!aim->valid)
	{
		aim->valid = 1;
		aim->yaw = yaw;
		aim->pitch = aim->level = pitch;
	}
	aim->level += (pitch - aim->level) * (1.0f - (float)exp(-seconds / VR_GHOST_EASE));
	aim->yaw = vr_ghost_wrap(yaw + vr_ghost_pin(vr_ghost_wrap(aim->yaw + moved[0] - yaw), -VR_GHOST_AHEAD, VR_GHOST_AHEAD));
	aim->pitch = vr_ghost_pin(aim->pitch + moved[1], aim->level - VR_GHOST_LOWEST, aim->level + VR_GHOST_HIGHEST);
}
