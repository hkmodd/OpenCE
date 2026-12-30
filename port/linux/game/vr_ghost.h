/*
VR_GHOST.H

A Ghost's two sticks: the moving hand's push and the other hand's aim
(vr_ghost.c). In a wheel's frame for sticks (vr_wheel.h): x to the driver's
right, y ahead, z up; radians and seconds; yaw to the left, pitch up.
*/

#ifndef VR_GHOST_H
#define VR_GHOST_H

/* the aiming hand on its stick, from one frame to the next */
struct vr_ghost_hand
{
	int held;
	float thumb[3];   /* its axes as it took hold ... */
	float wrist[3];
	float turned[3];  /* and its turn from there, about x, y and z */
	float middle[2];  /* where it rests in that turn: to the left, and back */
	int going;        /* so far from there that the sight goes on by itself */
};

/* the hand turned on: `thumb` (one long) along what it holds and `wrist`
back to its wrist, `jumped` if something else than the hand has turned it
(the view has, or it was not tracked). `moved`, how far the sight goes this
frame: to the left, and up */
void vr_ghost_hand_update(
	struct vr_ghost_hand *state,
	float const thumb[3],
	float const wrist[3],
	int jumped,
	float seconds,
	float moved[2]);

/* the moving hand's push (to the right and ahead), straight ahead, back or
to a side where it nearly is */
void vr_ghost_straight(
	float push[2]);

/* the sight, in the world: it stays where the hands left it */
struct vr_ghost_aim
{
	int valid;
	float yaw, pitch;
	float level; /* the vehicle's own pitch, less the ground's bumps */
};

/* the sight a frame on, `moved` by the hands: `yaw` where the vehicle would
rest facing, `pitch` its own */
void vr_ghost_aim_update(
	struct vr_ghost_aim *aim,
	float yaw,
	float pitch,
	float const moved[2],
	float seconds);

#endif
