/*
VR_LUNGE.H

The energy sword's lunge (vr.sword_lunge): when a hand asks for one, and how
fast it goes (port/linux/src/vr_lunge.c; port/linux/game/vr_sword.c has the foe
and the ground).
*/

#ifndef __VR_LUNGE_H
#define __VR_LUNGE_H

/* a foe is lunged at from no further than this (metres, the bodies' middles), and no nearer than this: there the arm is enough; and the
player stops with the foe this far away, the blade in it */
#define VR_LUNGE_FAR 9.0f
#define VR_LUNGE_NEAR 2.0f
#define VR_LUNGE_STOPS 1.35f
/* with no foe there it takes the player so far ahead (metres), and out of a
jump leaves them as fast as this (metres a second) */
#define VR_LUNGE_LEAPS 6.5f
#define VR_LUNGE_FLIES 8.0f
/* it brakes by this (metres a second, a second) */
#define VR_LUNGE_BRAKES 120.0f

/* the trigger of a hand with the sword: what it does by itself */
enum { VR_LUNGE_NOTHING, VR_LUNGE_LIGHTS, VR_LUNGE_DARKENS };
struct vr_lunge_press
{
	/* it is held; this press lit the blade; it may yet be a tap */
	int held, lit, tap;
	/* for how long it is, how long the blade has been still, and how long
	until a tap puts it out (seconds; 0: none) */
	float pressed, still, waits;
	/* how far the blade is charged, 0 to 1 */
	float charge;
};

/* a hand's */
struct vr_lunge_hand
{
	/* since its trigger was last held and since it last struck (seconds) */
	float trigger, stroke;
	/* one of them again before another lunge: the stroke went on from the last */
	int spent;
	/* where it lay as its stroke began (metres, the player's own space) */
	float from[3];
};

struct vr_lunge
{
	int on;
	/* metres a second, and for how long (seconds) */
	float speed, seconds;
	/* the ticks that something held it back */
	int held;
};

/* a frame of the trigger (0 to 1), with the blade out or in, going so fast
(metres a second); `busy`: a foe is in a lunge's reach, or one goes on */
int vr_lunge_trigger(struct vr_lunge_press *press, int out, float trigger, float speed, int busy, float seconds);
/* a sword just taken: a trigger already held asks for nothing */
void vr_lunge_taken(struct vr_lunge_press *press);
/* a frame of the hand: where it is (metres), its trigger (0 to 1), how much of a blow its stroke is
(vr_blade_cut), and its own speed (metres a second): it asks for a lunge */
int vr_lunge_asked(struct vr_lunge_hand *hand, float const place[3], float trigger, float cut, float speed,
	float seconds);
/* it was given one */
void vr_lunge_given(struct vr_lunge_hand *hand);
/* how well a foe lies: the cosines of the look and of the blade to it, and how
far away it is (metres); 0: not lunged at */
float vr_lunge_choice(float look, float blade, float away);
void vr_lunge_begin(struct vr_lunge *lunge, float speed);
/* a tick: with so far to go to where it stops (metres), and as fast as the
last one went (metres a second), how fast to go now; `on` is cleared at the
end of it */
float vr_lunge_tick(struct vr_lunge *lunge, float left, float went);
/* the hand is so far along the way from where its stroke began (metres), going
so fast along it, and in all (metres a second): it is drawn back, and the lunge
ends */
int vr_lunge_drawn_back(struct vr_lunge *lunge, float along, float ahead, float speed);

#endif
