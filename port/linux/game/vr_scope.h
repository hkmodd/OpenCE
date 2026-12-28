/*
VR_SCOPE.H

A weapon held to the eye (vr_scope.c): when that zooms it, what the zoom is
then, and a finger's tap on the scope.
*/

#ifndef VR_SCOPE_H
#define VR_SCOPE_H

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
};

struct vr_scope_tap
{
	int inside;
	float away, wait;
};

/* the eye at the weapon, or not, `seconds` later; `barred`: the hands or the
weapon are at something else, which ends it at once */
int vr_scope_look_update(struct vr_scope *scope, struct vr_scope_look const *look, int barred, float seconds);
/* the zoom's level (-1: none; `levels` it has) from the one the game has now,
the button's press in it already (`clicked`) */
short vr_scope_level(struct vr_scope *scope, short level, int clicked, short levels, float seconds);
/* a finger from `palm` to `tip` taps the scope's housing: places from the
camera the weapon rests before (metres: right, up, back), the tip's speed
(metres a second); `able`: the hand is free and a tap does something */
int vr_scope_tap_update(struct vr_scope_tap *tap, float const palm[3], float const tip[3], float speed, int able,
	float seconds);

#endif
