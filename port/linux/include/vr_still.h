/*
VR_STILL.H

The edges of the headset's view held still while the game moves it
(port/linux/src/vr_still.c, vr.still_edges).
*/

#ifndef VR_STILL_H
#define VR_STILL_H

/* a picture of the edges is held this long, in seconds, as it fades into the
next: the edges are where the player was this long ago */
#define VR_STILL_PERIOD 0.3f
/* vr.still_change "quick": fades into the next this soon, then stands whole */
#define VR_STILL_QUICK 0.1f
/* the clear field about the middle, its edge from the middle in radians:
with no motion (past an eye's own corners) and at the fullest; and how much
further out the edges are whole */
#define VR_STILL_OPEN 1.2217f
#define VR_STILL_CLOSED 0.5236f
#define VR_STILL_SOFT 0.1396f
/* in a turn the clear field moves toward it, by this much at the fullest */
#define VR_STILL_AHEAD 0.2967f

struct vr_still
{
	/* how many of the two pictures are held (0 to 2), the newest of them, and
	how long it has been */
	int held;
	int newest;
	float age;
	/* the picture this frame's eyes are to be kept as, or -1, and how much of
	the edges is the newest's (the rest the other's) */
	int take;
	float fade;
	/* the way each picture's player faced (radians to the left), and whether
	they change quickly, the older seen turned to the newest's */
	float heading[2];
	int quick;
};

/* a frame, `seconds` long: `amount` of the edges held (0 none, 1 all), the
way the game faces the player (`heading`, radians to the left), and
`cut` when the view was put elsewhere, not moved there (a snap turn, a
teleport, a blink): what was held is of another place */
void vr_still_step(struct vr_still *still, float amount, float heading, float seconds, int cut);
/* how far left the older picture is looked up, for the world in it to be
where the newest has it: 0 but for quick changes */
float vr_still_older_turn(struct vr_still const *still);
/* the clear field for that amount and a turn (-1 a full one to the right, 1
to the left): its middle's direction in the eye's space (x right, y up, -z
ahead), and the cosines of its edge and of where the edges are whole */
void vr_still_field(float amount, float turn, float middle[3], float cosines[2]);

#endif
