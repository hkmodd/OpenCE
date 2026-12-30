/*
VR_FIST.H

A closed fist's punch (vr_fist.c; vr_input.c finds it, vr_punch.c lands it).
*/

#ifndef __VR_FIST_H
#define __VR_FIST_H

/* faster than this (metres a second) is no arm: the tracking's leap */
#define VR_FIST_MOST 14.0f

/* all zero with the hand open, or holding something */
struct vr_fist
{
	/* for how long it is closed, and touches what it goes for (seconds) */
	float closed, touched;
	/* its velocity of late, and at its fastest since it was still (LOCAL's
	axes, metres a second), and how far it has gone since (metres) */
	float velocity[3], peak[3], fastest, path;
	/* no other punch for so long (seconds); it struck, and has not drawn back */
	float wait;
	int struck;
};

/* a frame: `closed`, on nothing; `moving`, metres a second; `back`, it goes
back toward the body; `touching`, what it goes for is within its reach, for a
punch of `least` metres a second. TRUE as it lands: `peak` is the punch */
int vr_fist_update(struct vr_fist *fist, int closed, float const moving[3], int back, int touching, float least,
	float seconds);

/* how hard a punch this fast is, 0 to 1 */
float vr_fist_strength(float speed);
/* ... the times the game's own melee blow that it hurts */
float vr_fist_damage(float strength);
/* so many times the game's blow, dealt to a player who lives: no single one takes all
that a player has */
float vr_fist_on_player(float blows);
/* ... the times harder that it shoves a vehicle */
float vr_fist_shove(float strength);
/* ... and the velocity it gives a body (metres a second, `up` the third) that
the game's blasts move by `weight` (its tag's: a grunt 0.9, an elite 0.6): the
way of the `punch`, a little over it */
void vr_fist_throw(float const punch[3], float strength, float weight, float thrown[3]);

#endif
