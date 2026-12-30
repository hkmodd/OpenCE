/*
VR_SOLID.H

Hands and weapons that stop at what is solid (vr_solid.c). No game types, so
that the tests build it alone.
*/

#ifndef VR_SOLID_H
#define VR_SOLID_H

/* a hand, or a hand and the weapon in it, as so many rods with round ends: a
rod in its own axes, from the hand's grip (metres) */
#define VR_SOLID_RODS 5
struct vr_solid_rod
{
	float a[3], b[3];
	float radius;
};

struct vr_solid_shape
{
	/* (the last `inner` of them the other hand's alone to meet, not the
	world's: a forearm, whose place is no more than likely) */
	int count, inner;
	struct vr_solid_rod rods[VR_SOLID_RODS];
};

struct vr_solid_pose
{
	float place[3];
	/* (a unit quaternion: x, y, z, w) */
	float turn[4];
};

/* the world near the hands (metres, any axes, from a point near them): flat
convex faces, solid behind them, their corners in order about the normal; and
the edges that stick out between two of them. `what` is the caller's */
#define VR_SOLID_CORNERS 8
struct vr_solid_face
{
	float normal[3], distance;
	int count;
	float corners[VR_SOLID_CORNERS][3];
	/* a sphere about it (vr_solid_face_bound sets it) */
	float middle[3], radius;
	long what;
};

struct vr_solid_edge
{
	float a[3], b[3];
	long what;
};

struct vr_solid_world
{
	int face_count, edge_count;
	struct vr_solid_face const *faces;
	struct vr_solid_edge const *edges;
	/* whether nothing solid is between two points, however far apart */
	int (*clear)(void *context, float const from[3], float const to[3]);
	void *context;
};

/* what a hand touches (vr_solid_result.kind) */
enum
{
	VR_SOLID_NOTHING,
	VR_SOLID_WORLD,
	/* the other hand, or its weapon */
	VR_SOLID_OTHER
};

/* a hand this frame */
struct vr_solid_hand
{
	/* it is there; it goes through everything (what it does needs that) */
	int on, through;
	struct vr_solid_shape shape;
	/* where the player has it */
	struct vr_solid_pose real;
	/* how readily it gives way to the other hand (0: not at all) */
	float yields;
};

struct vr_solid_frame
{
	float seconds;
	/* the player's eyes, in the open wherever they are */
	float eyes[3];
	/* how far the points this frame's places are from have moved since the
	last one's (the world's axes) */
	float moved[3];
	/* the player was turned or moved at once: the hands start over */
	int cut;
	/* the two hands stop at each other */
	int each_other;
	struct vr_solid_hand hands[2];
	struct vr_solid_world world;
};

struct vr_solid_result
{
	/* where the hand is drawn: `real`, bit for bit, while it touches nothing */
	int moved;
	struct vr_solid_pose drawn;
	/* what it touches, which, the way out of it, and where */
	int kind;
	long what;
	float normal[3], point[3];
	/* it just met it: how fast (metres a second); how fast it slides on it */
	int met;
	float speed, slides;
	/* it was let go to where the player has it, from a place it was held at */
	int rejoined;
};

struct vr_solid
{
	struct
	{
		/* its place is known to be in the open, with this shape */
		int valid;
		struct vr_solid_shape shape;
		struct vr_solid_pose held;
		/* the real hand of the last frame, and what is left of a jump, to be
		eased away: a shift, a turn (a rotation vector) and the seconds */
		int seen;
		struct vr_solid_pose real;
		float shift[3], turn[3], ease;
		struct vr_solid_pose drawn;
		int touching;
		float untouched;
	} hands[2];
	/* (for the tests and the measures: the last frame's rounds) */
	int rounds;
};

void vr_solid_face_bound(struct vr_solid_face *face);
/* once a frame */
void vr_solid_update(struct vr_solid *solid, struct vr_solid_frame const *frame, struct vr_solid_result results[2]);
/* how far a shape reaches from its grip */
float vr_solid_reach(struct vr_solid_shape const *shape);
/* rods about a weapon's points (its own axes: x right, y up, z back along the
barrel; metres), `offset` added to each: how many (0: nothing of a weapon's
size) */
int vr_solid_fit(float const (*points)[3], int count, float const offset[3], struct vr_solid_rod *rods, int most);

#endif
