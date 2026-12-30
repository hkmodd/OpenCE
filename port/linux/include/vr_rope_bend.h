/*
VR_ROPE_BEND.H

Where the grappling hook's rope bends round the level's corners and those of
the things that stand in it
(vr.hook; port/linux/src/vr_rope_bend.c, called by port/linux/game/vr_hook.c).
No game in it: what the level is, a function says.
*/

#ifndef VR_ROPE_BEND_H
#define VR_ROPE_BEND_H

/* (a turn round a boulder of many faces, more round a tree's trunk) */
#define VR_ROPE_BENDS 20

/* a surface of the level's, and of no thing's */
#define VR_ROPE_LEVEL (-1L)

struct vr_rope_met
{
	float point[3], normal[3];
	/* whose surface it is: the caller's number for it, or VR_ROPE_LEVEL, and
	which of its parts */
	long thing;
	int part;
	/* how far that went in the last tick */
	float moved[3];
};

/* the first surface between two places; 0: none */
typedef int (*vr_rope_ray)(float const from[3], float const to[3], struct vr_rope_met *met);

struct vr_rope_bend
{
	/* just off the corner; the way out of it; and the edge, turned so that a
	rope that lies on it bends about it by the right hand's rule on its way
	from the claw */
	float place[3], out[3], edge[3];
	/* the corner is a ledge's: a wall under a floor, and the wall's normal */
	int ledge;
	float wall[3];
	/* the thing whose corner it is. One that moves takes the bend along: the
	caller's to do, before the rope's tick, who keeps here where in the thing
	it is (`place`, `out`, `edge` and `wall`; `rides`: kept) */
	long thing;
	int part, rides;
	float ridden[4][3];
};

struct vr_rope_path
{
	int count;
	/* from the claw's end to the body's */
	struct vr_rope_bend bends[VR_ROPE_BENDS];
	/* the two ends as they were when nothing was between them and the bends
	next to them */
	float claw[3], body[3];
	/* the rope from the claw to the last bend */
	float wrapped;
};

/* a rope that goes straight from its claw to a body that sees it */
void vr_rope_path_begin(struct vr_rope_path *path, float const claw[3], float const body[3]);
/* its ends went to there: it lies on the corners it met, and comes off those
it no longer bends about */
void vr_rope_path_tick(struct vr_rope_path *path, float const claw[3], float const body[3], vr_rope_ray ray);
/* a bend is no more: what it lay on is gone, or went off */
void vr_rope_path_drop(struct vr_rope_path *path, int index);
/* what the body hangs from: the last bend, or the claw */
float const *vr_rope_path_pivot(struct vr_rope_path const *path);
/* where a body drawn in goes to pass the last bend and not be stopped by its
corner; 0: no bend */
int vr_rope_path_round(struct vr_rope_path const *path, float place[3]);

#endif
