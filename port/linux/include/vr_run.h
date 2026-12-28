/*
VR_RUN.H

The headset's player runs with their arms, and the Chief runs faster
(vr.run_gesture; port/linux/src/vr_run.c, called by vr_input.c). The stick
says where, and goes at the game's own run; the arms' swing adds to it, by its
pace.
*/

#ifndef __VR_RUN_H
#define __VR_RUN_H

/* the most a run adds: the game's 2.7 world units a second become 3.56 */
#define VR_RUN_FASTEST 1.32f

/* how the arms swing */
enum
{
	/* not for a run: a hand not seen, busy, or the player not on foot */
	VR_RUN_NONE,
	/* the hand that does not hold the weapon, up and down */
	VR_RUN_ONE,
	/* both on the weapon, from side to side */
	VR_RUN_BOTH
};

/* all zero before the first frame */
struct vr_run
{
	int way;
	/* the way the swing goes (1, -1; 0: at rest), where it last turned, its
	farthest place since, and the seconds from the turn to that and to now */
	int direction;
	float turned, farthest, farthest_seconds, turned_seconds;
	/* the half swings in a row that count, and their length (seconds), the
	last ones' more */
	int swings;
	float half;
	/* the stick is pushed ahead; the arms run */
	int ahead, running;
	/* the speed's part, eased: 1 to VR_RUN_FASTEST */
	float scale;
};

/* a frame: `swing` is the place of what swings along its way (metres), the
stick as pushed, from where the player looks; returns the scale */
float vr_run_update(struct vr_run *run, int way, float swing, float const stick[2], float seconds);
/* over at once (a shot, a throw): the speed eases out */
void vr_run_stop(struct vr_run *run);

#endif
