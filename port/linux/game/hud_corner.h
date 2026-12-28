/*
HUD_CORNER.H

A weapon's HUD drawn at the screen's bottom right in place of its top left
(hud_corner.c): the right hand's of a headset's player who holds two.
*/

#ifndef __HUD_CORNER_H
#define __HUD_CORNER_H

/* what is drawn until hud_corner_end is the HUD of `hud_index` */
void hud_corner_begin(long hud_index);
void hud_corner_end(void);
/* (hud_calculate_point) an element of the top left corner, at `left`, `top`
of the frame of `width` by `height`: `point` moved with the group it is of,
which keeps its shape and is as far from the frame's bottom right as it was
from its top left; and (hud_draw_bitmap_with_meter) how large the element
last moved is drawn. Nothing but between hud_corner_begin and
hud_corner_end */
void hud_corner_point(real left, real top, real width, real height, real_point2d *point);
void hud_corner_piece(real across, real down);

#endif
