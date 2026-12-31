/*
VR_DEATH.H

What a headset's player sees while dead (vr_death.c).
*/

#ifndef __VR_DEATH_H
#define __VR_DEATH_H

/* a frame with the player alive, the eyes at `eye`; TRUE: the first one
after a death */
boolean vr_death_lives(real_point3d const *eye);
/* a frame with the player dead, watching the unit `unit_index`, their own
body or a teammate, their head facing `yaw`: where the eyes are, `metre` a
metre in the world's units. TRUE: a cut, somewhere else than the frame
before. With no place known (dead since the map began) `eye` is left as it is */
boolean vr_death_eyes(long unit_index, boolean own, real yaw, real metre, real_point3d *eye);
/* a new map, or a saved game taken again */
void vr_death_reset(void);

#endif
