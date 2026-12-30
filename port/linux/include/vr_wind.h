/*
VR_WIND.H

The wind that a headset's player hears as they go fast (vr.wind;
port/linux/src/vr_wind.c, called by vr_view.c): the run by the arms, the
grappling hook's flight, a fall.
*/

#ifndef __VR_WIND_H
#define __VR_WIND_H

/* a low rumble about the helmet, and over it the air's hiss */
enum
{
	VR_WIND_RUMBLE,
	VR_WIND_HISS,
	VR_WIND_LAYERS
};
#define VR_WIND_RATE 22050
#define VR_WIND_FRAMES (3 * VR_WIND_RATE)

/* a layer's sound, to go round and round: `frames` of two channels */
void vr_wind_fill(int layer, short *samples, int frames);
/* how loud a layer is (0 to 1) at this speed (metres a second), and how much
higher it sounds (times its rate) */
float vr_wind_loudness(int layer, float speed);
float vr_wind_pitch(float speed);
/* its sounds made, once: 5 ms, which as a level loads no one sees */
void vr_wind_make(void);
/* once a frame: the wind at this speed (0: none), eased; silent and made of
nothing till it is first heard, if it was not made before */
void vr_wind_update(float speed, float seconds);
void vr_wind_reset(void);

#endif
