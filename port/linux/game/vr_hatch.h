/*
VR_HATCH.H

A tank's driver shut in under the hatch (vr_hatch.c): when it shuts and
opens, and the shell of glass and metal round them then.

Metres, from the driver's eyes at rest: x ahead, y to the left, z up, as the
tank's root node has them.
*/

#ifndef VR_HATCH_H
#define VR_HATCH_H

/* the seat goes down this far as it shuts */
#define VR_HATCH_DOWN 0.29f

struct vr_hatch_now
{
	float head[3];   /* the head from where it was as the player sat: aside twice, and up */
	float hand;      /* the free hand over the eyes as they sat */
	int hand_valid;
	int hand_shut;   /* ... in a fist, and holding nothing */
	int pressed;     /* its button */
	float seconds;   /* since the last frame */
};

struct vr_hatch
{
	int shut;
	int begun;
	float rest[3];   /* the head as the player sits */
	float held;      /* a duck, a rise or a push has lasted so long */
	float since;     /* the hatch moved so long ago */
	int pulling;     /* the hand has hold of it, from this high */
	float pulled;
	float lit;       /* the glass: 0 to 1 */
};

/* once a frame; whether the hatch moves now */
int vr_hatch_update(struct vr_hatch *hatch, const struct vr_hatch_now *now);

enum
{
	VR_HATCH_SECTORS = 96,
	/* the glass from its foot to the roof's middle, and the metal under it */
	VR_HATCH_GLASS_ROWS = 14,
	VR_HATCH_METAL_ROWS = 5,
	VR_HATCH_ROWS = VR_HATCH_GLASS_ROWS + VR_HATCH_METAL_ROWS,
	/* the instruments' panel: its top, its sides and its face */
	VR_HATCH_PANEL = 4 * 4,
	VR_HATCH_VERTICES = VR_HATCH_ROWS * (VR_HATCH_SECTORS + 1) + VR_HATCH_PANEL,
	VR_HATCH_INDICES = 6 * VR_HATCH_SECTORS * (VR_HATCH_ROWS - 2) + 6 * 4
};

enum
{
	_vr_hatch_glass,
	_vr_hatch_metal,
	_vr_hatch_side,
	_vr_hatch_panel
};

struct vr_hatch_vertex
{
	float place[3];
	float at[2]; /* on the panel's face, centimetres from its middle: right and up */
	float part;
};

void vr_hatch_shell(struct vr_hatch_vertex vertices[VR_HATCH_VERTICES], unsigned short indices[VR_HATCH_INDICES]);

#endif
