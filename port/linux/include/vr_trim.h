/*
VR_TRIM.H

How each weapon sits in the hand, as its player has set it (vr_trim.c). No
game types, so that the tests build it alone.
*/

#ifndef VR_TRIM_H
#define VR_TRIM_H

/* the weapon from where the hand has it, for the right hand (in the left its
yaw and its side are the other way): turned up and to the right (degrees), and
moved ahead, up and to the right along itself (centimetres) */
struct vr_trim
{
	float pitch, yaw;
	float ahead, up, right;
};

/* the most of each, either way */
#define VR_TRIM_DEGREES 15.0f
#define VR_TRIM_CENTIMETRES 10.0f
/* a weapon's name in the setting, and the longest setting */
#define VR_TRIM_NAME 48
#define VR_TRIM_TEXT 2048
/* setting them with the hands ends by itself after this long unused (seconds) */
#define VR_TRIM_IDLE 30.0f

/* vr.weapon_trim's text ("assault_rifle:0,0,0,0,0;..."): a weapon's trim by
its tag's name (its last part, any case, a space as "_"), none of it without
one; the items that are not so written are left out: how many */
int vr_trim_read(char const *text, char const *weapon, struct vr_trim *trim);
/* the text with that weapon's trim in place of its last, or out of it if it is
none; the items not understood go. FALSE: it has no room, `out` is empty */
int vr_trim_write(char const *text, char const *weapon, struct vr_trim const *trim, char *out, int size);

/* the hand's aim turned as the trim has the weapon */
void vr_trim_turn(struct vr_trim const *trim, int left, float orientation[4]);
/* how far it is moved: metres to the right, up and back, along the weapon */
void vr_trim_offset(struct vr_trim const *trim, int left, float offset[3]);
/* a place along the weapon, as it is from the barrel's way with no trim: that
of the hand's aim, `pitch` up (vr_hand_pointing) */
void vr_trim_place(struct vr_trim const *trim, int left, float pitch, float place[3]);

/* the trim set with the hands: the free one's grip takes the weapon, moves
and turns it in the hand that holds it, and lets it stay; its trigger, with
the grip held, puts the weapon back as it was made, and alone ends it */
struct vr_trim_hand
{
	int on;
	int gripped, pulled, holds;
	/* as it was taken: the free hand and the weapon from the main one, along
	its aim */
	float place[3], turn[4];
	float weapon[3], lies[4];
	/* the weapon last taken or put back, by its name, and its trim: what is
	kept is this, whatever weapon the hand has by then */
	char name[VR_TRIM_NAME];
	struct vr_trim has;
	/* how long it has been set so with nothing taken */
	float idle;
};

/* a frame's hands: the main one's place and aim, the free one's, and its grip
and trigger; the barrel's own pitch (vr.aim_pitch, radians); the weapon's name;
whether vr.trim is on, and the time since the last (none while paused) */
struct vr_trim_frame
{
	char const *weapon;
	int on;
	float seconds;
	float const *main_place, *main_aim, *free_place, *free_turn;
	int left, grip, trigger;
	float pitch;
};

enum
{
	VR_TRIM_TAKEN = 1,
	VR_TRIM_KEPT = 2,
	VR_TRIM_RESET = 4,
	VR_TRIM_DONE = 8
};

/* once a frame: the trim as the hands have it, and what they did (VR_TRIM_).
Not `able` (no weapon, one in each hand, a seat), or with another weapon than
it took, it lets go, and a new grip takes the next; unused, it ends, able or
not */
int vr_trim_hands(struct vr_trim_hand *hand, struct vr_trim_frame const *frame, int able, struct vr_trim *trim);

#endif
