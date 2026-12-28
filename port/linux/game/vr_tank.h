/*
VR_TANK.H

A tank driver's place and gun in a headset (vr_tank.c). Metres and radians,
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

#endif
