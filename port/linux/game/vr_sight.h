/*
VR_SIGHT.H

A weapon with no scope's screen held to the eye (vr_sight.c): when the eye is
at its sight, the light that shows where that is, the lens that stands there,
and the aim steadied while a scope of either kind is looked through.
*/

#ifndef VR_SIGHT_H
#define VR_SIGHT_H

struct vr_scope_look;

struct vr_sight
{
	int valid;      /* `away` is known */
	float turning;  /* how fast the barrel turns, smoothed (radians a second) */
	float away;     /* how far from the nearer eye the sight is, smoothed (metres) */
	float glow;     /* the lens's light, 0 to 1 */
};

/* how far `middle` is along the barrel's line from an eye, and how far that
eye is off the line through it (metres) */
void vr_sight_from_eye(struct vr_scope_look const *look, int eye, float *ahead, float *off);
/* a frame: how far away the sight is, whether the eye is at it or not (the
button zooms a weapon at the hip too) */
void vr_sight_away(struct vr_sight *sight, struct vr_scope_look const *look, float seconds);
/* the eye is at the sight, or still is (`in`) */
int vr_sight_seen(struct vr_sight *sight, struct vr_scope_look const *look, int in, float seconds);
/* a frame with the hands at something else */
void vr_sight_rest(struct vr_sight *sight, float seconds);
/* the lens: how wide, and how far ahead of the sight (metres); the tangent of
half of what it covers of the eye's view, the same wherever it is held */
float vr_sight_lens(struct vr_sight const *sight, float *width, float *slide);

struct vr_sight_steady
{
	int valid;
	float share;      /* of it that is used: comes and goes */
	float aim[4];     /* steadied */
	float way[3];     /* the last frame's, */
	float turning[3]; /* ... and how it turns, smoothed */
};

/* the aim (a quaternion) steadied in place while the eye is at a scope */
void vr_sight_steady(struct vr_sight_steady *steady, int at_it, float aim[4], float seconds);

#endif
