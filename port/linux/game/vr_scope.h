/*
VR_SCOPE.H

A weapon held to the eye (vr_scope.c): when that zooms it, what the zoom is
then, the size and the field of the picture on a scope's own screen, and the
hands at its night vision.
*/

#ifndef VR_SCOPE_H
#define VR_SCOPE_H

#include "vr_sight.h"

/* the weapon and the eyes, in metres in any one space */
struct vr_scope_look
{
	float eyes[2][3];
	float gaze[3];   /* the way the head faces, */
	float along[3];  /* ... and the barrel: both 1 long */
	float middle[3]; /* what is looked at: a scope's screen, or the sight */
	float turning;   /* how fast the barrel turns (radians a second) */
	int screen;      /* the weapon has a scope's screen, to be close to */
};

struct vr_scope
{
	int in;       /* the eye is at it */
	float waited; /* ... or would be, or would not, for this long (seconds) */
	int ours;     /* the zoom is the eye's, not the button's */
	short kept;   /* the level it had */
	float dark;   /* put out by a hit, for this much longer */
	struct vr_sight sight; /* a weapon's with no screen */
};

/* a hand and the scope, places from the camera the weapon rests before
(metres: right, up, back) */
struct vr_scope_finger
{
	float palm[3], tip[3];
	float speed;   /* the tip's, metres a second */
	int points;    /* its index finger is off the trigger, stretched */
	int trigger;   /* ... or pulls it */
	int able;      /* the hand is free */
	int holds;     /* ... or it holds the weapon, whose scope the eye is at */
};

struct vr_scope_tap
{
	int inside;  /* the finger touches the scope */
	int at_it;   /* the hand is at it: its trigger is the scope's */
	int trigger;
	float away, wait;
};

/* what vr_scope_tap_update tells, a bit each */
#define VR_SCOPE_CAME 1    /* the hand comes to the scope */
#define VR_SCOPE_PRESSED 2 /* ... or presses its lamp */

/* the night vision asked for, which the game has only while it zooms */
struct vr_scope_night
{
	int asked;    /* the other way than it is, once it may be */
	int expected; /* asked of the game, not there yet */
	float wait;
	float zoomed; /* the weapon has zoomed for this long */
};

/* the eye at the weapon, or not, `seconds` later; `barred`: the hands or the
weapon are at something else, which ends it at once */
int vr_scope_look_update(struct vr_scope *scope, struct vr_scope_look const *look, int barred, float seconds);
/* the zoom's level (-1: none; `levels` it has) from the one the game has now,
the button's press in it already (`clicked`) */
short vr_scope_level(struct vr_scope *scope, short level, int clicked, short levels, float seconds);
/* a frame's: VR_SCOPE_CAME and VR_SCOPE_PRESSED. The lamp is pressed by a
stretched finger that comes to the scope's back, by the trigger of a hand that
is at it, or by the trigger of the hand that holds the weapon to the eye */
int vr_scope_tap_update(struct vr_scope_tap *tap, struct vr_scope_finger const *finger, float seconds);
/* 1 if the game's own button is to be pressed now: `pressed`, the lamp;
`on`, the night vision as the game has it; `zoomed`, the weapon zooms */
int vr_scope_night_update(struct vr_scope_night *night, int pressed, int on, int zoomed, float seconds);
/* the lamp, as the player has it: lit at once */
int vr_scope_night_lamp(struct vr_scope_night const *night, int on);

/* the picture on the scope's own screen, `open` from 0, the plate's glass, to
1, larger than it before an eye that is at it: its width and height, and how
round its corners are, in centimetres */
void vr_scope_picture(float open, float size[2], float *corner);
/* ... and how it is drawn: in a rectangle at the top left of a screen of
`width` by `height` pixels, given in the game's 640 by 480 (`window`: right,
bottom), at most `most` pixels wide; and the field (`bounds`, as vr_fov_bounds
has them) that shows the world `magnification` times as large as it is to an
eye VR_SCOPE_EYE centimetres from it, upward as sideways */
#define VR_SCOPE_EYE 15.5f
void vr_scope_screen_view(long width, long height, long most, float const size[2], float magnification,
	short window[2], float bounds[4]);

#endif
