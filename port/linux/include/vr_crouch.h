/*
VR_CROUCH.H

The headset's player bends their knees, and the unit crouches
(port/linux/src/vr_crouch.c): the head's crouch, for vr_input.c, and how much
of the unit's crouch the eyes are lowered by, for vr_view.c.
*/

#ifndef __VR_CROUCH_H
#define __VR_CROUCH_H

/* the head this far below standing crouches (metres): and on a server that
plays by no VR rules. The unit crouches all at once, and its camera is 82 cm
lower; the eyes are the head's own, so a player whose knees bend by less than
that sees over what hides the unit. Its others have no such thing: there only
a crouch nearly as low as the unit's is one, and before it the unit stands */
#define VR_CROUCH_DEPTH 0.30f
#define VR_CROUCH_DEPTH_FAIR 0.55f

/* all zero before the first frame */
struct vr_crouch
{
	int crouched;
	/* the head's last depth under standing (metres), and how fast it rises of
	late (metres a second) */
	int followed;
	float under, rising;
};

/* a frame of a player on foot, the head `under` its standing height (metres):
whether the player crouches, from `depth` on. Getting up is told as it begins, so that the unit,
which takes a fifth of a second to stand, stands with the player */
int vr_crouch_head(struct vr_crouch *crouch, float under, float depth, float seconds);

/* all zero before the first frame */
struct vr_crouch_eyes
{
	/* the unit's crouch is the head's own, and for how long yet (seconds) if
	it has not begun */
	int by_head;
	float expected;
	/* how much of the unit's crouch lowers the eyes: 1, or by the head 0 */
	float share;
};

/* once a frame: `crouch`, how far the unit crouches (0 to 1); `head`, the head
crouches it, `button`, the button does; `rate`, the unit's crouch a second. How
much of what the unit's crouch lowers the game's camera by is the eyes' too:
none of a crouch of the head's own, which lowers them itself */
float vr_crouch_share(struct vr_crouch_eyes *eyes, float crouch, int head, int button, float rate, float seconds);

#endif
