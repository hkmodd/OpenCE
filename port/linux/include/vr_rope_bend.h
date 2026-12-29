/*
VR_ROPE_BEND.H

Where the grappling hook's rope bends round the level's corners
(vr.hook; port/linux/src/vr_rope_bend.c, called by port/linux/game/vr_hook.c).
No game in it: what the level is, a function says.
*/

#ifndef VR_ROPE_BEND_H
#define VR_ROPE_BEND_H

#define VR_ROPE_BENDS 5

/* the first surface between two places; 0: none */
typedef int (*vr_rope_ray)(float const from[3], float const to[3], float point[3], float normal[3]);

struct vr_rope_bend
{
	/* just off the corner; the way out of it; and the edge, turned so that a
	rope that lies on it bends about it by the right hand's rule on its way
	from the claw */
	float place[3], out[3], edge[3];
	/* the corner is a ledge's: a wall under a floor, and the wall's normal */
	int ledge;
	float wall[3];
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
/* what the body hangs from: the last bend, or the claw */
float const *vr_rope_path_pivot(struct vr_rope_path const *path);
/* where a body drawn in goes to pass the last bend and not be stopped by its
corner; 0: no bend */
int vr_rope_path_round(struct vr_rope_path const *path, float place[3]);

#endif
