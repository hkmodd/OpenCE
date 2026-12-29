/*
VR_PASS.H

The weapon in hand as it passes from one hand to the other (vr_pass.c). No
game types, so that the tests build it alone.
*/

#ifndef VR_PASS_H
#define VR_PASS_H

/* the weapon this frame (LOCAL space: its handle's grip and the way it
points), and what it is to be posed by the next */
struct vr_pass
{
	int valid;
	unsigned long frame;
	long weapon;
	/* the hand that holds it, and whether by its fore-end */
	int hand, fore;
	/* both hands as they were, and the weapon as it was drawn */
	float places[2][3], pointings[2][4];
	float grip[3], aim[4];
	/* the weapon from the hand that took it, along that hand's axes, and how
	much longer that counts (seconds) */
	float place[3], turn[4], ease;
};

/* a frame's hands */
struct vr_pass_frame
{
	unsigned long frame;
	float seconds;
	/* the weapon held (0: none) */
	long weapon;
	int hand, fore;
	float places[2][3], pointings[2][4];
	/* the way the weapon points held by its handle: its hand's, or both
	hands' on it (vr_held_aim) */
	float aim[4];
	/* the fore-end from the handle, along the weapon's way */
	float fore_end[3];
	/* where the handle is in this hand rather than in the other, as the
	weapon was last drawn */
	float moved[3];
};

/* the weapon goes to another hand, or to another place in it, this frame:
`moved` is needed */
int vr_pass_changes(struct vr_pass const *pass, struct vr_pass_frame const *frame);
/* the weapon this frame: pass->grip and pass->aim */
void vr_pass_update(struct vr_pass *pass, struct vr_pass_frame const *frame);

#endif
