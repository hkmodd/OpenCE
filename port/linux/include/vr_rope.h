/*
VR_ROPE.H

The grappling hook's rope and what it does to the body that hangs on it
(vr.hook; port/linux/src/vr_rope.c, called by port/linux/game/vr_hook.c).
Places are world units, velocities world units a tick, as the game's bipeds
have them.
*/

#ifndef VR_ROPE_H
#define VR_ROPE_H

/* metres, and metres a second, in the bipeds' own measure */
#define VR_ROPE_METRE 0.32808399f
#define VR_ROPE_SPEED (VR_ROPE_METRE / 30.0f)
/* the game's gravity (physics.c), world units a tick a tick */
#define VR_ROPE_GRAVITY 0.003565f
/* the shortest a rope gets: the body stops so far from what it holds */
#define VR_ROPE_HOLD (1.5f * VR_ROPE_METRE)
/* the fastest a body goes on a rope */
#define VR_ROPE_FASTEST (30.0f * VR_ROPE_SPEED)
/* the fastest a rope draws it in */
#define VR_ROPE_REEL (22.0f * VR_ROPE_SPEED)

/* a rope from its anchor to the body */
struct vr_rope
{
	/* its anchor's place now, and how far that went in the last tick */
	float anchor[3], moved[3];
	/* how much of it is out */
	float length;
	/* the anchor is a corner that it bends round: drawn in, the body goes to
	`round`, past the corner, and is not slowed there */
	int bent;
	float round[3];
	/* it is being drawn in, and how much the arm draws in this tick */
	int reel;
	float take;
	/* the fastest it is drawn in (0: VR_ROPE_REEL, the least): a body that
	flew along the rope already goes on faster (vr_sling.h) */
	float most;
	/* (0: none) and no faster than this: what it holds comes the rest of the way */
	float shared;
	/* how hard the arm turns the body aside while it is drawn in, 0 to 1 (its
	way in the world); and, kept, that it did since the draw began: the body then
	goes no faster along the rope than what it goes across leaves */
	float steer[3];
	int steered;
	/* written: it held the body the last tick, and how hard (0 slack, 1 as
	hard as it ever does) */
	int taut;
	float load;
	/* kept for the next tick: the velocity it left the body with (as its
	anchor sees it), and how much of it the launcher gave toward the anchor. A
	body that has lost that again stands against something */
	float went[3], gave;
};

/* a tick of a body at `place` that has `velocity` by its own means, the
gravity's in it: what the ropes make of it. `grounded`, it stands */
void vr_rope_tick(struct vr_rope *ropes, int count, float const place[3], float velocity[3], int grounded);

/* a hand's pull: `step`, how far it went away from the anchor in a frame;
returns how much of that draws the rope in. `play` is kept between frames: a
hand that only trembles draws nothing, and one that goes back gives nothing */
float vr_rope_play(float *play, float step);

/* over a ledge: the velocity of a body whose feet are `under` its `place`,
from what it is, to stand on `ledge`; 0 once it is there */
int vr_rope_vault(float const place[3], float under, float const ledge[3], float velocity[3]);

/* the steering of a body in the air, along the floor: the game's own brakes it
toward the speed it wishes, this takes nothing from one that is faster. `next`
is its velocity after a tick in which it wishes to go so and changes by `most`,
as the game lets it; `steer`, how far it may be turned aside besides, its speed
kept (0 on a rope) */
void vr_rope_air(float const velocity[2], float const wished[2], float most, float steer, float next[2]);
/* that of a body that flies free (20 metres a second a second) */
#define VR_ROPE_STEER (20.0f * VR_ROPE_SPEED / 30.0f)

#endif
