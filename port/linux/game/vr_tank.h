/*
VR_TANK.H

A tank driver's place and gun in a headset, and what the driver sees and
feels of the gun (vr_tank.c). Metres and radians,
in the hull's frame: x ahead, y to the left, z up.
*/

#ifndef VR_TANK_H
#define VR_TANK_H

#include "vr_screen.h"

/* how much higher than the game seats them the eyes see ahead over the hull
(its triangles from the eyes, the hatch over them left out): 0 for enough as
they are, or for a hull they would not see over */
float vr_tank_raise(vr_screen_triangle triangle, const void *hull);
/* ... and how much further back, raised by that */
float vr_tank_back(float raise);

/* where the gun points (yaw, pitch) when the game is asked to aim there; 0
when it cannot be told */
typedef int (*vr_tank_gun)(const void *tank, const float asked[2], float points[2]);

/* what to ask the game for so that the gun points as the arm does (`wanted`),
its pitch between `limits`; 0, and `asked` as wanted, when it cannot be told */
int vr_tank_ask(vr_tank_gun gun, const void *tank, const float wanted[2], const float limits[2], float asked[2]);

/* the gun as it is this frame */
struct vr_tank_now
{
	float loaded;  /* of its next shell, 0 to 1; less than 0 without a gun that loads */
	float loading; /* the seconds that takes */
	float points[2];  /* where it points (yaw, pitch in the hull's frame), */
	float going[2];   /* ... will, for what it is asked, */
	float wanted[2];  /* ... and the arm */
	float rolls;      /* the tank's speed, metres a second */
	float seconds;    /* since the last frame */
};

/* what a hand feels: the gun's (the arm's) or the other */
struct vr_tank_touch
{
	int other;
	float strength, seconds;
	int low; /* a low tone, not the controller's own */
};
#define VR_TANK_TOUCHES 8

struct vr_tank_cannon
{
	int known;       /* the rest is of a gun seen before */
	float loaded, ready; /* the marks': ready is 1 as the shell is in, then falls to 0 */
	float fired;     /* seconds since the last shot, */
	float kick;      /* ... and the way it left the hull then (yaw) */
	float apart, widest; /* how much of the arm's mark is shown; radians they were apart */
	int parted, stopped;
	int closes;      /* the breech begins to, this frame: its sound's time */
	float points[2], turning, teeth, links;
};

/* a frame later: what is felt, at most VR_TANK_TOUCHES of it (the count) */
int vr_tank_cannon_update(struct vr_tank_cannon *cannon, const struct vr_tank_now *now,
	struct vr_tank_touch touches[VR_TANK_TOUCHES]);
/* the game's motors for the tank's shots (the heavy one, the light one), as it
gives them to the gun's hand: the cannon's felt in the other too, and those of
the coaxial gun, if it fires, in the other, which has its trigger */
void vr_tank_motors(float loaded, float loading, int coaxial, float gun[2], float other[2]);

/* a shell's flight: how far it goes in a tick and falls in the first, and how
far it goes at all (all of one length; along the world's axes, z up) */
struct vr_tank_shell
{
	float speed, fall, range;
};
/* whether that way from a place meets the world, and where */
typedef int (*vr_tank_way)(const void *world, const float from[3], const float step[3], float place[3]);
/* where a shell shot from there along `along` (a unit) lands, as the game
moves it; 0 when it meets nothing, and the place is its last */
int vr_tank_lands(const struct vr_tank_shell *shell, vr_tank_way way, const void *world, const float from[3],
	const float along[3], float place[3]);

/* a place from what the gun turns about, in the hull's frame, that keeps its
place by the gun as it turns from one way to another (yaw, pitch) */
void vr_tank_swing(const float from[2], const float to[2], float place[3]);
/* how far the hull is seen to rock back from its last shot, radians: up at
the side the gun points to */
float vr_tank_rock(const struct vr_tank_cannon *cannon);

#endif
