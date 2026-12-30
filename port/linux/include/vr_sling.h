/*
VR_SLING.H

The grappling hook (vr.hook) as a sling: where its rope draws a body that it
means to throw on past the ground the claw bit, and not to stop there; and what
is left of that speed on the ground (port/linux/src/vr_sling.c, called by
port/linux/game/vr_hook.c). Places are world units, velocities world units a
tick, as in vr_rope.h.
*/

#ifndef VR_SLING_H
#define VR_SLING_H

#include "vr_rope.h"

/* a body faster than this along the ground is carried by its speed, not by its
legs: a run is 8.2 */
#define VR_SLING_CARRIED (9.0f * VR_ROPE_SPEED)
/* how far over the ground at the claw the chest goes by it: a hand's breadth
or two under the feet of one who stands */
#define VR_SLING_CLEAR (2.2f * VR_ROPE_METRE)

struct vr_sling
{
	int on;
	/* the claw's place and the ground's normal there */
	float anchor[3], normal[3];
	/* the way along that ground, from the body past the claw */
	float along[3];
};

/* a body at `place` would be slung by a claw that bit ground at `anchor`: it
is far enough, and comes flat enough. Fills in the rest of `sling` */
int vr_sling_begin(struct vr_sling *sling, float const anchor[3], float const normal[3], float const place[3]);
/* how far `place` has yet to go to pass the claw, along the ground */
float vr_sling_left(struct vr_sling const *sling, float const place[3]);
/* it has passed: the claw lets go */
int vr_sling_passed(struct vr_sling const *sling, float const place[3]);
/* the way it leaves by: along the ground and up */
void vr_sling_exit(struct vr_sling const *sling, float way[3]);
/* a tick of the pull: `velocity` has the gravity's in it, and goes up to
`most`. Returns how hard it pulls, 0 to 1 */
float vr_sling_draw(struct vr_sling *sling, float const anchor[3], float const place[3], float most, float velocity[3]);

/* the speed along a rope that a tick of the launcher leaves a body with that
has `speed` already: up to VR_ROPE_REEL as hard as ever, over that gently up
to `most`, and never less than it had */
float vr_sling_speed(float speed, float most);

/* the most the legs change the speed by in a tick, `ticks` after the feet
touched the ground at speed: little at first, for as long as a jump may still
come, then all the more up to `most`, the game's own */
float vr_sling_grip(int ticks, float most);

/* a jump off the rope or out of a landing: `velocity` afterwards. `jump`, the
game's own jump's speed up */
void vr_sling_leap(float velocity[3], float jump);
/* it pushes on along the way it goes, if that is faster than a run */
void vr_sling_push(float velocity[3], float more);

#endif
