/*
VR_BLADE.H

How a blade held in a hand moves, how hard it cuts what it passes through, and
which cut is one wound (port/linux/src/vr_blade.c; the sword is
port/linux/game/vr_sword.c's).
*/

#ifndef __VR_BLADE_H
#define __VR_BLADE_H

/* the frames of its movement kept, and the bodies it is in or has just left */
#define VR_BLADE_FRAMES 8
#define VR_BLADE_WOUNDS 8

struct vr_blade_wound
{
	/* (0: none) */
	long object;
	/* how much of the blow it has had in this pass, and since it was touched
	last (seconds) */
	float dealt, since;
};

struct vr_blade
{
	/* the hand's middle and the way of the blade, newest first (metres, in
	the player's own space, which no walk and no turn moves), and when */
	int count;
	float place[VR_BLADE_FRAMES][3], along[VR_BLADE_FRAMES][3], ago[VR_BLADE_FRAMES];
	struct vr_blade_wound wounds[VR_BLADE_WOUNDS];
	/* how fast its middle goes, eased, for what is heard and felt (metres a
	second); how long it has been still */
	float heard, still;
};

/* nothing is known of it (just taken, or the hand was lost) */
void vr_blade_reset(struct vr_blade *blade);
/* a frame of it */
void vr_blade_move(struct vr_blade *blade, float const place[3], float const along[3], float seconds);
/* the velocity of its point so far from the hand (metres a second) */
void vr_blade_velocity(struct vr_blade const *blade, float reach, float velocity[3]);
/* how much of the sword's blow a touch is, there: 0 (it only touches) to 1 (a
stroke) */
float vr_blade_cut(struct vr_blade const *blade, float reach);
/* it touches the object with so much of a blow: how much more of it is dealt
now (0: none). One pass through a body is one wound, as hard as the fastest it
was; `whole`: only a whole blow is dealt */
float vr_blade_wounds(struct vr_blade *blade, long object, float cut, int whole);
/* a blow from one body's middle to another's meets a blade held across its
way, from its hand to its point (metres): 1, and where on the blade */
int vr_blade_across(float const from[3], float const to[3], float const hand[3], float const point[3], float at[3]);

#endif
