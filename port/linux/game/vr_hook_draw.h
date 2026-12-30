/*
VR_HOOK_DRAW.H

What the player sees of the grappling hook (vr_hook_draw.c).
*/

#ifndef __VR_HOOK_DRAW_H
#define __VR_HOOK_DRAW_H
#pragma once

#include "math/real_math.h"

#ifndef HALO_GLES

/* the arms posed (vr_arms_forearm): where a hand's launcher is, none before
that in a frame */
void vr_hook_draw_forearm(int hand, real_matrix4x3 const *forearm);
/* once a frame, after vr_hook_frame: the arms not posed yet */
void vr_hook_draw_frame(real seconds);
/* the world to the picture of the eye being drawn, at the depths the hands
have there (columns; vr_wrist_view.c) */
void vr_hook_hands_clip(float clip[16]);
/* in an eye's picture, the world drawn */
void vr_hook_draw(long unit_index);
/* in any view, flat ones too: the other headsets' players' of a VR server
that has the hook */
void vr_hook_draw_others(void);

#endif

#endif
