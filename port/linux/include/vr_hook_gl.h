/*
VR_HOOK_GL.H

The grappling hook drawn (vr_hook_gl.c), as vr_hook.c has it this frame.
*/

#ifndef VR_HOOK_GL_H
#define VR_HOOK_GL_H

/* the meshes, in centimetres. The launcher: x along the forearm to the hand,
z off the arm, from the arm's surface; its spool and the claw about their own
middle (the claw's: where a prong's hinges are, x ahead) */
enum
{
	VR_HOOK_PART_LAUNCHER,
	VR_HOOK_PART_LAMP,
	VR_HOOK_PART_SPOOL,
	VR_HOOK_PART_CLAW,
	VR_HOOK_PART_PRONG,
	VR_HOOK_PART_COUNT
};
/* in the launcher's own centimetres: the spool's middle, the muzzle, the
claw's middle while it rests there */
#define VR_HOOK_SPOOL_X -4.6f
#define VR_HOOK_SPOOL_Z 2.3f
#define VR_HOOK_MUZZLE_X 5.6f
#define VR_HOOK_MUZZLE_Z 2.2f
#define VR_HOOK_REST_X 4.9f
/* the claw's prongs' hinges from its middle (centimetres) */
#define VR_HOOK_HINGE_X 0.4f
#define VR_HOOK_HINGE_R 0.55f

#define VR_HOOK_PARTS 16
#define VR_HOOK_LINES 2
/* a cable in straight pieces, between its bends */
#define VR_HOOK_STRANDS (VR_HOOK_LINES * 21)

struct vr_hook_part
{
	int part;
	/* on the arm, before the world as the hands are, or in it */
	int in_hand;
	/* what a centimetre along x, y and z is in the world, and where it is
	(columns) */
	float axes[4][4];
	/* the lamp's light */
	float glow[3];
};

struct vr_hook_strand
{
	float from[3], to[3];
	/* how far it hangs through at its middle and how far it is thrown aside
	by a wave along it (world units), and the wave's turn (radians) */
	float hang[3];
};

struct vr_hook_mark
{
	float place[3], normal[3];
	/* (and how much of it is shown) */
	float colour[4];
};

struct vr_hook_scene
{
	/* the world to the picture, with the world's depth and with the hands'
	(columns, before the depth is reversed), and the eye */
	float world[16], hands[16], eye[3];
	/* world units a metre; how wide the picture is, one unit away */
	float metre, pixel;
	/* the light on the player: around, and two from afar with their ways */
	float ambient[3], light[2][4], way[2][4];
	int part_count, strand_count, mark_count;
	struct vr_hook_part parts[VR_HOOK_PARTS];
	struct vr_hook_strand strands[VR_HOOK_STRANDS];
	struct vr_hook_mark marks[VR_HOOK_LINES];
};

void vr_hook_gl_draw(const struct vr_hook_scene *scene);

#endif
