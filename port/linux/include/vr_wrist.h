/*
VR_WRIST.H

The armour's display over the left wrist (vr.wrist): when the player looks at
it (vr_wrist.c) and what is drawn (vr_wrist_gl.c).
*/

#ifndef __VR_WRIST_H
#define __VR_WRIST_H

struct vr_wrist
{
	/* turned to the eyes and looked at, for so long (seconds) */
	int looked;
	float held;
	/* how much of it is lit, 0 to 1 */
	float lit;
};

struct vr_wrist_now
{
	/* there is an arm, a player alive, and the display is to be had */
	int on;
	/* the palm to the eyes, and the gaze to the display (cosines); how far it is from the eyes (metres) */
	float turned, gaze, distance;
};

/* once a frame; TRUE as it comes on */
int vr_wrist_update(struct vr_wrist *wrist, const struct vr_wrist_now *now, float seconds);
/* the hour and the minute here */
void vr_wrist_clock(int clock[2]);

struct vr_wrist_view
{
	/* the world to the picture, as the hands are drawn (columns, before the
	depth is reversed) */
	float clip[16];
	/* the display's middle, and a centimetre to its right and up (world) */
	float middle[4], right[4], up[4];
	float lit;
	/* of the whole: the shield (to 3, the overshield's) and the health; and a
	slow beat, 0 to 1 */
	float shield, health, beat;
	/* the grenades of each kind; the rounds in the weapon and carried,
	or its battery's hundredths and none (negative: none to tell) */
	int grenades[2], rounds[2], clock[2];
};

void vr_wrist_gl_draw(const struct vr_wrist_view *view);

#endif
