/* VR_TURRET.H

A mounted gun (a Warthog's) in its gunner's hands: vr_turret.c. Metres and
radians, in the seat's frame about the mount's axis: ahead, to the left, up;
turns positive to the left. No game types, so that the tests build it alone.
*/

#ifndef __VR_TURRET_H
#define __VR_TURRET_H

#define VR_TURRET_HANDS 2

struct vr_turret_hand
{
	int tracked;
	int pressed;     /* its grip */
	float place[3];  /* its grip's, from any one place */
	float ahead[3];  /* the way its fingers point, closed about the handle's back */
	float handle[2]; /* its handle's place, the gun straight ahead: ahead (behind: less than 0), to the left */
	float distance;  /* from it to its handle, as they are seen */
};

struct vr_turret_controls
{
	struct vr_turret_hand hand[VR_TURRET_HANDS];
	int toggle;  /* a press takes hold, the next lets go */
	int jumped;  /* the player's place in the room was taken again */
	float most;  /* the fastest the view turns with the gun, a second */
	float seconds;
};

struct vr_turret
{
	struct
	{
		int held, pressed, near;
		float wanted, lost;
		float from[3];  /* from its handle to it, as it took hold */
		float ahead[2]; /* its fingers' way then, the gun straight ahead */
	} hand[VR_TURRET_HANDS];
	float yaw, pitch; /* the gun's, from ahead of the seat's view, and from level */
	float middle;     /* where the hands turn nothing */
	float rate;       /* the view's turn, a second */
};

struct vr_turret_result
{
	int held, took, let_go; /* a bit for each hand */
	float turn;             /* the view's, this frame: the gun goes with it */
	float haptic[VR_TURRET_HANDS], haptic_seconds[VR_TURRET_HANDS];
};

void vr_turret_update(struct vr_turret *turret, struct vr_turret_controls const *controls, struct vr_turret_result *result);

#endif
