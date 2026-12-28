/*
VR_HUM.H

What a weapon does between its shots, felt in the hand that holds it: a
charge building and held, a hot barrel, the plasma vented (vr_hum.c).
*/

#ifndef __VR_HUM_H
#define __VR_HUM_H

/* the heavy and the light motor's strength (0 to 1) for the weapon as it is
this tick; both 0 for one with nothing to feel, or NONE */
void vr_weapon_hum(long weapon_index, real motors[2]);

#endif
