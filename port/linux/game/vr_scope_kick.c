/*
VR_SCOPE_KICK.C

A shot's kick with the eye at the weapon's scope (vr.scope_auto). The sniper
rifle's own animation for a shot was made to be seen from the side of a rifle
at the hip: for 19 frames, 0.6 s, the plate at the back of its scope goes 4.5
cm toward the eye and 3.5 up, the barrel 8 degrees up, and then 14 cm away and
7 down, 6 degrees the other way. From the 15 cm a player holds it at, its
picture, 7 cm high, was then half a head away from the eye until the
animation's end: lit, zoomed, and nowhere.

With the eye there the weapon moves as the animation has it, but no further
than a kick: the plate by VR_KICK_FAR, the weapon turned by VR_KICK_TURN,
either nearing that as the animation's goes past it. The whole weapon, the
hands on it and what moves on it with it. A weapon lowered goes back to the
animation as the picture closes; the shot's own way is the hands' in either
(vr_view.c).
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_arms.h"
#include "vr_scope_kick.h"
#include "vr_math.h"

#include <math.h>

#define VR_KICK_FAR 0.012f    /* metres */
#define VR_KICK_TURN 0.026f   /* 1.5 degrees */

/* the node the scope is on, from the camera, the weapon last at rest */
static struct
{
	long weapon_index;
	real_matrix4x3 gun;
} vr_kick_rest = { NONE };

/* how much of a way `length` long is left when it may not pass `most` */
static real vr_kick_kept(
	real length,
	real most)
{
	return 1.0f / (real)sqrt(1.0f + length * length / (most * most));
}

static real vr_kick_apart(
	float const a[3],
	float const b[3])
{
	return (real)sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

/* a place on a node, from its camera */
static void vr_kick_place(
	real_matrix4x3 const *node,
	float const local[3],
	float out[3])
{
	int k;

	for (k = 0; k < 3; k++)
	{
		out[k] = node->position.n[k] + (node->forward.n[k] * local[0] + node->left.n[k] * local[1] +
			node->up.n[k] * local[2]) * node->scale;
	}
}

void vr_scope_kick(
	long weapon_index,
	boolean idle,
	real_matrix4x3 const *camera,
	float const screen[3],
	short gun,
	real share,
	real_matrix4x3 *matrices,
	short count)
{
	real_matrix4x3 now, kicked, was, local;
	float at_rest[3], on_gun[3], place[3], forward[3], up[3];
	real turned, kept, length;
	short index;
	int k;

	if (gun < 0 || gun >= count)
		return;
	vr_arms_detach(camera, &matrices[gun], &now);
	if (idle)
	{
		vr_kick_rest.weapon_index = weapon_index;
		vr_kick_rest.gun = now;
		return;
	}
	if (vr_kick_rest.weapon_index != weapon_index || !(share > 0.0f))
		return;
	/* (the screen from the camera, in the game's axes, and from the node) */
	at_rest[0] = -screen[2] * VR_UNITS_PER_METRE;
	at_rest[1] = -screen[0] * VR_UNITS_PER_METRE;
	at_rest[2] = screen[1] * VR_UNITS_PER_METRE;
	kicked = vr_kick_rest.gun;
	for (k = 0; k < 3; k++)
		local.position.n[k] = at_rest[k];
	local.forward = kicked.forward;
	local.left = kicked.left;
	local.up = kicked.up;
	local.scale = 1.0f;
	vr_arms_detach(&kicked, &local, &was);
	for (k = 0; k < 3; k++)
		on_gun[k] = was.position.n[k];
	vr_kick_place(&now, on_gun, place);
	/* (turned: small angles, the ends of its axes) */
	turned = vr_kick_apart(now.forward.n, kicked.forward.n);
	length = vr_kick_apart(now.up.n, kicked.up.n);
	kept = 1.0f - share + share * vr_kick_kept(MAX(turned, length), VR_KICK_TURN);
	for (k = 0; k < 3; k++)
	{
		forward[k] = kicked.forward.n[k] + (now.forward.n[k] - kicked.forward.n[k]) * kept;
		up[k] = kicked.up.n[k] + (now.up.n[k] - kicked.up.n[k]) * kept;
	}
	kicked = now;
	vr_arms_set_axes(&kicked, forward, up, vr_arms_winding(&now));
	/* (moved: at the screen, wherever the node is) */
	length = vr_kick_apart(place, at_rest);
	kept = 1.0f - share + share * vr_kick_kept(length, VR_KICK_FAR * VR_UNITS_PER_METRE);
	kicked.position.x = kicked.position.y = kicked.position.z = 0.0f;
	vr_kick_place(&kicked, on_gun, local.position.n);
	for (k = 0; k < 3; k++)
		kicked.position.n[k] = at_rest[k] + (place[k] - at_rest[k]) * kept - local.position.n[k];
	now = matrices[gun];
	vr_arms_attach(camera, &kicked, &was);
	for (index = 0; index < count; index++)
	{
		vr_arms_detach(&now, &matrices[index], &local);
		vr_arms_attach(&was, &local, &matrices[index]);
	}
}

#endif
