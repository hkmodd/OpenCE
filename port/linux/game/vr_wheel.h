/*
VR_WHEEL.H

A vehicle's wheel, or its two sticks, in the headset's player's hands
(vr_wheel.c).

Everything is in the wheel's own frame, metres and radians: its origin the
middle of the rim (or between the sticks), x to the driver's right, y up the
wheel's face, z out of it toward the driver; for sticks y ahead and z up.
The vehicle carries the frame, but the player's view stays level as it
pitches and rolls: the wheel seen moves under still hands. So a hand's
place is given twice, as seen and as the vehicle would carry it, and what
the hands do to the wheel is the second's alone: a bump never steers.
Turns are positive to the left (from x toward y).
*/

#ifndef VR_WHEEL_H
#define VR_WHEEL_H

/* the left hand is 0 and the right hand 1 (VR_HAND_LEFT, VR_HAND_RIGHT) */
enum
{
	VR_WHEEL_HANDS = 2
};

/* a hand's controller: its place (the grip pose's), the axis of what it
holds toward its thumb, and the way from the palm's middle back to the wrist */
struct vr_wheel_hand
{
	int tracked;
	int pressed; /* its grip */
	float place[3];
	float thumb[3];
	float wrist[3];
	/* the same place and wrist, had the vehicle carried the player's room in
	its pitch and roll as it does in its turn */
	float carried[3];
	float carried_thumb[3];
	float carried_wrist[3];
};

struct vr_wheel_controls
{
	int sticks;    /* a stick for each hand and no wheel */
	struct
	{
		/* the middle of its grip, and the way up it: fixed in the vehicle */
		float place[3];
		float thumb[3];
	} stick[VR_WHEEL_HANDS];
	float radius;  /* the middle of the rim's tube from the origin */
	float turned;  /* how far the game has turned the wheel it draws */
	float lock;    /* the turn that steers all the way; 0: the hands do not steer */
	float still;   /* the turn under which they steer straight */
	int toggle;    /* a press of the grip takes hold, another lets go (vr.grip_toggle) */
	float seconds; /* since the last update */
	struct vr_wheel_hand hand[VR_WHEEL_HANDS];
};

/* kept from one frame to the next; zeroed, a wheel not held */
struct vr_wheel
{
	struct
	{
		int held;
		int pressed;
		int near;
		float wanted; /* the time left for a press to find the rim */
		float lost;   /* since the controller was last tracked */
		float at;     /* where on the rim it holds, in the wheel's own turn */
		float side;   /* the thumb up the rim to the left (1) or to the right (-1) */
		float lean;   /* the wrist's angle about the tube, from its base */
		float angle;  /* its controller's angle about the origin, last frame */
		float turn;   /* the turn of the wheel its hand asks for */
		float offset[3]; /* from its carried place to where it took hold */
		float from[3];   /* where that was, as carried */
		float tip[3];    /* the top of its stick there */
		float push[2];   /* how far that has gone since */
		float wrist;     /* its wrist's way about the stick, last frame */
		float twist;     /* the stick's twist since, to the left */
		float hold;   /* eased, 0 to 1 */
	} hand[VR_WHEEL_HANDS];
	float turn;  /* the wheel's, by the hands and as drawn */
	float kept;  /* where the hands left it */
	float mix;   /* of the hands' turn in the wheel drawn, 0 to 1 */
	float notch; /* the turn last felt */
	int locked;  /* at its lock; sticks: 1 off their middle, 2 at their end */
};

struct vr_wheel_result
{
	int held;     /* a bit for each hand that holds */
	int took;     /* ... that took hold just now */
	int steering; /* the hands steer */
	float steer;  /* 1 all the way to the right, -1 to the left */
	float push[2]; /* the sticks': to the right and ahead, -1 to 1 */
	float turned; /* how far the wheel is to be drawn turned */
	struct
	{
		/* the hand as it is to be drawn, and how far it is the rim's (0 its controller's, 1 the rim's) */
		float place[3];
		float thumb[3];
		float wrist[3];
		float hold;
		/* felt now (none: 0) */
		float haptic;
		float haptic_seconds;
	} hand[VR_WHEEL_HANDS];
};

/* the lines a level cut through a vehicle's hull leaves (metres from the
game's hand there: ahead and to the left), at most, and the middle of the
stick's grip among them: the closed outline nearest the hand that one can
close about; 0: there is none */
#define VR_STICK_LINES 64
int vr_stick_grip(
	float const lines[][2][2],
	int count,
	float middle[2]);

/* the wheel a frame on */
void vr_wheel_update(
	struct vr_wheel *wheel,
	struct vr_wheel_controls const *controls,
	struct vr_wheel_result *result);

#endif
