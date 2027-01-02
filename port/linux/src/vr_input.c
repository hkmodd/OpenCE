/*
VR_INPUT.C

The headset's controllers as the game's controller (display.vr,
port/linux/include/vr_input.h).

The buttons. In the game, for the right-handed (vr.left_handed swaps the
controllers' layouts), unless their settings (vr.main_lower and so on) or
vr.bindings bind them otherwise:
	right trigger    fire                left trigger     grenade
	right A          jump                left X           switch grenades
	right B          action, reload      left Y           switch weapons
	right grip       melee               left grip        flashlight
	right stick      turn                left stick       move
	right click      zoom                left click       crouch
	menu             pause (Start); held a second, the scores (Back)
each action pressing the Xbox button the game's standard preset gives it,
so the player's own preset applies to them as to a pad. The sticks and the
face buttons stay on their controllers; the triggers and the grips go with
the weapon: the hand that holds it (input->left_handed, which a hand-over
changes) fires and strikes, the other throws grenades and lights the
flashlight. In the menus either hand's
lower face button is A and its upper is B, either stick moves about them,
and a hand points at the panel and its trigger clicks (the hand whose
trigger was pressed last points). Index's A and B and Vive's and Windows
Mixed Reality's trackpads stand in for the face buttons
(vr_openxr.c's bindings).

The gestures (vr.gestures). The main hand, or the weapon in it, swung
faster than VR_PUNCH_SPEED against something (vr_melee.c) is a melee attack
there; swung against nothing, or drawn back, it is none; nor is it while a
grenade is held or for
VR_PUNCH_CALM after one, or a weapon, is let go (a throw is no punch), nor
as a weapon is drawn or pulled or just out of a seat; its grip pressed
at a shoulder (beside the head, from the ear back over the shoulder:
vr_at_shoulder) puts the weapon away there or draws the one there
(vr_view.c), not its action; either hand's grip pressed with a weapon on
the ground within its reach (vr_view.c) holds the action, which takes it
(VR_GRAB_SECONDS at most), and the weapon that comes goes to that hand; the
off hand's grip does its action (the flashlight) only at the visor's front
(vr_at_head: at the head, not at a shoulder); taking the weapon at the main
hand, it is handed over if the main hand then pulls away while the off
holds on (the weapon changes hands, the buttons stay: after astromaddie's
VR port), and stays with the main hand if both stay together (a pistol
held in both hands); near the weapon the off
grip holds it with both hands (below); and the head lowered
well below its standing height (as the runtime last recentred, or higher
since for a while) crouches (vr_crouch.c).

The hands as they hold (vr.hands "physical", with the gestures). The
main hand holds the weapon by its grip (one that came otherwise, at a new
life or a switch, until its grip is pressed and let go). Let go, it lets go
of it: to the other hand if that holds it too (a hand-over),
else to the shoulder it is let go at, else back to the shoulder that keeps
it (vr_view.c's; the hands then bare). An empty hand's grip pressed at a
shoulder that keeps a weapon draws it into that hand (the other's going to
its shoulder), at the visor is the flashlight, at a weapon on the ground
takes it. With vr.holsters "hips" the places change over (vr_at_holster): a
shoulder's weapon is at the hip of its side, for all that is said of the
shoulders here, and the magazines are over the shoulders. A trigger fires in
the hand that holds the weapon, holds a grenade in an empty one (thrown as
below), and does nothing in one that holds the weapon too; the grips strike
nothing, a punch of either hand does. With vr.grip_toggle a press of the grip
holds, another lets go.

The weapon in both hands (vr_two_hands). The other hand holds a weapon
where the game's own animations have it (settings' off_place, learnt by
vr_view.c): by a long one's fore-end, ahead of the main hand
(VR_HELD_BOTH: the weapon lies from hand to hand), or beside or under the
main hand (VR_HELD_SUPPORT: a pistol, a plasma rifle, a needler). Its grip
takes hold there: pressed, or, held already, once the hand is there and no
longer passing. From then on the weapon is the hand's until its grip lets
go (with vr.grip_toggle, until it is pressed again): however the two turn
it, however far apart, by the head or out of the headset's sight. A grip
that slackens and closes again within VR_HOLD_AGAIN takes it back, wherever
the two hands then are, unless the hand is by a magazine.

The reload (vr.reload_gesture), with the hands as they hold. The free
hand's grip pressed at the hip (VR_HIP_BELOW under the head, within
VR_HIP_AROUND of it, away from the weapon and with nothing there for it to
take) takes a magazine, if the weapon has one to take, and holds it while
the grip is held. Brought to the weapon, where both hands would hold it, it
reloads it: the game's reload alone (vr_input_reload), which any server takes
as a player's own, never its action, which by a vehicle would board it.

With a weapon in each hand and none free, a weapon reloads in its own hand:
whipped, sharply down to a dead stop (vr_whip.c), as the game has it for a
pistol and for the needler. One weapon alone is whipped too if it has no
magazine a hand could hold (VR_RELOAD_WHIPPED), and nothing is taken at the
hip for it. Each hand's whip reloads its own weapon alone, and so
does each controller's upper button; the lower one of the hand the weapons
are switched with, with no grenade to choose for hands that are full, the
other hand's: X the right one's, by Y, which is the left one's.

The throw (vr.throw_gesture). A grenade is taken by the grip of an empty
hand at the chest (vr_pouch.c), or by the grenade's button held, which presses
nothing (the off trigger, of a hand raised beside the face); let go in a
swing of the arm (the hand's smoothed speed past VR_THROW_SPEED, a throw at
the ground's past VR_THROW_DOWN_SPEED, once it has gone VR_THROW_TRAVEL
from where the swing began) it throws it, let go otherwise it keeps it: a
press alone, a hand that trembles, turns or is lowered throws nothing. With
both hands on the weapon neither is free to throw: a button that is no trigger
then throws at once where the weapon points, as a pad's does; one held as the
hand takes the weapon puts its grenade back. The throw
keeps the hand's fastest smoothed velocity and where it let go
(vr_input_throw), which vr_view.c sends the host (network_vr_throw): the
grenade then leaves the hand the way the hand threw it, in place of the
aim's way (network_vr_grenade_throw). The menus' clicks throw nothing. In
a vehicle's seat the button is the seat's secondary trigger, held as a
pad's.

The turn. The right controller's stick (the left's with vr.left_handed)
turns the heading (vr_view.c) by
vr.snap_turn degrees a push, or smoothly at vr.smooth_turn_speed with
vr.turning "smooth". In the game the stick's turns are the heading's alone: the
pad's right stick stays still, so the game's own look speed does not apply.
*/

#ifndef HALO_GLES

#include "vr_input.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef VR_INPUT_HARNESS
#include "port_config.h"
#endif

/* how long a press made from a short action (a click of the menu button, a
punch, a tap at the head) is held, so that a game tick sees it */
#define VR_PRESS_SECONDS 0.1f
/* a gesture's reload is held this long (seconds), so that neither a shot's
recovery nor a pose lost on the way to the host swallows it */
#define VR_RELOAD_SECONDS 0.2f
/* the menu button held this long is Back */
#define VR_MENU_LONG_SECONDS 1.0f
/* a stick pushed past this snaps a turn, and must come back within the
second before the next */
#define VR_SNAP_PUSH 0.7f
#define VR_SNAP_RELEASE 0.3f
/* a hand points a way to go while its forward is this much level (17
degrees from straight up or down) */
#define VR_MOVE_LEVEL 0.3f
/* the walk along its own way (vr.move_toward's "path"): the head this near it
(radians: 15 degrees) steers it, by so much of what is between them a second;
further off it looks aside, and the way stays; after so long (seconds) it was
a turn, and the way comes along at this speed (radians a second: 90 degrees).
From a player's evening: three looks aside in four were over in 2.2 s */
#define VR_PATH_NEAR 0.2618f
#define VR_PATH_STEER 3.0f
#define VR_PATH_LOOK 2.0f
#define VR_PATH_TURN 1.5708f
/* the smooth turn's dead zone */
#define VR_TURN_DEAD_ZONE 0.15f
/* a strike: how fast the hand, or the place on its weapon that touches
something, moves (metres a second), and the time before another; vr.punch's
light and hard */
#define VR_PUNCH_SPEED 2.5f
#define VR_PUNCH_LIGHT 1.7f
#define VR_PUNCH_HARD 3.5f
/* a foe struck the way the weapon strikes (its melee's animation, within 60
degrees): so much of the speed is enough */
#define VR_PUNCH_EASY 0.7f
#define VR_PUNCH_WAY 0.5f
/* the hand itself at least this much of the speed: a weapon flicked by the
wrist strikes nothing */
#define VR_PUNCH_ARM 0.4f
/* no arm is as fast (metres a second): the tracking jumped */
#define VR_PUNCH_MOST 14.0f
/* drawn back toward the body by more than this much of the speed (within 40
degrees of straight back; a hook from the side is not): no strike */
#define VR_PUNCH_BACK 0.75f
/* let down: more than this much of the speed downward, to within this of the
head along the floor (metres). It strikes a foe alone: an arm that comes to
rest beside the body strikes nothing that lies there */
#define VR_PUNCH_DOWN 0.7f
#define VR_PUNCH_DOWN_NEAR 0.35f
/* a blow has come this far since the hand was still (metres), its longest
frame left out: no jump of the tracking's */
#define VR_PUNCH_PATH 0.08f
/* a hand not seen for longer than this (seconds: a fast blow leaves the
cameras' sight for less) strikes nothing till it is seen */
#define VR_PUNCH_UNSEEN 0.1f
/* a swing still strikes this long after its speed (seconds): the arm slows
as it reaches out */
#define VR_PUNCH_KEPT 0.1f
/* the hand has drawn back, and may strike again, once slower than this much
of the speed, or touching nothing */
#define VR_PUNCH_REST 0.4f
/* slower than this (metres a second), a hand is not about to strike */
#define VR_PUNCH_STIR 0.4f
/* ... and so for more than a frame: its smoothed speed too, this much of it
(a place that jumps as the tracking finds the hand again is no punch) */
#define VR_PUNCH_SMOOTHED 0.6f
#define VR_PUNCH_WAIT 0.5f
/* a closed fist's punch (vr_fist.c): the softest that a foe feels, and that
anything else does, or a foe as the player runs (metres a second) */
#define VR_FIST_LEAST 2.0f
#define VR_FIST_LEAST_ELSE 3.5f
/* a grip within this of the head (metres), before the face and not at a
shoulder, is the flashlight (the visor touched) */
#define VR_HEAD_REACH 0.25f
/* ... but not this soon (seconds) after the finger pressed it on the scope,
which is there too */
#define VR_LIGHT_WAIT 0.4f
/* a shoulder (a holster): where a hand's grip is, from the head along its
yaw (metres): to its side, from the shoulder's height to above the head,
and from beside the face to behind the head: over the shoulder, by the ear
or behind it, where a hand that puts a weapon over its shoulder lets go of
it (a player's, in the headset: 0.12 to 0.21 to the side, 0.05 below to
0.06 above the eyes, 0.09 before to 0.13 behind them); neither before the
chest (where the weapon is held), before the face (the flashlight's) nor
down at the hip */
#define VR_SHOULDER_SIDE_NEAR 0.08f
#define VR_SHOULDER_SIDE_FAR 0.5f
#define VR_SHOULDER_BELOW 0.30f
#define VR_SHOULDER_ABOVE 0.30f
#define VR_SHOULDER_AHEAD 0.12f
#define VR_SHOULDER_BEHIND 0.50f
/* the off hand takes hold of a long weapon ahead of the main hand, within
this of it (metres) and 60 degrees of where it points; a long weapon is one
whose own place for that hand (off_place) is at least VR_HOLD_LONG ahead */
#define VR_TWO_HANDED_REACH 0.6f
#define VR_HOLD_LONG 0.25f
/* its grip held already takes hold once the hand moves no faster than this
from the main one's (metres a second): a punch goes by */
#define VR_HOLD_PASSING 0.6f
/* a grip that let go of the weapon and closes again within this (seconds)
never let go of it: a hand that turns far slackens */
#define VR_HOLD_AGAIN 0.25f
/* the aim comes from one hand's to both's, and back, in this long (seconds) */
#define VR_HOLD_EASE 0.12f
/* hands this near each other (metres) say nothing of the way the weapon
lies between them, and all from the second on */
#define VR_HOLD_NEAR 0.08f
#define VR_HOLD_APART 0.15f
/* a supported weapon follows the other hand's turns whole up to this far
from the main hand's (radians: 60 degrees), and none from the second on */
#define VR_HOLD_AGREE 1.047f
#define VR_HOLD_DISAGREE 2.094f
/* room scale: the head this far from the body (metres) starts it walking,
this near stops it, and this far walks it at full speed; the off stick
pushed less than this is still */
#define VR_ROOM_START 0.10f
#define VR_ROOM_STOP 0.03f
#define VR_ROOM_FULL 0.50f
#define VR_ROOM_STILL 0.15f
/* the game's stick reads nothing up to this along each axis
(input_xbox.c's GAMEPAD_STICK_DEAD_RANGE), and from it on, from nothing */
#define VR_STICK_DEAD_RANGE 9000
/* the off grip pressed this near the main hand (their grips, metres) takes
the weapon there; it is handed over if, within VR_HANDOVER_SECONDS, the
hands are VR_HANDOVER_APART apart, the main hand having moved more */
#define VR_SWAP_REACH 0.15f
/* a weapon supported at the main hand: the other hand's grip this near the
main hand's holds it too (two controllers held as two hands on a pistol,
their rings touching, are this far apart at most: metres), or this near its
own place on it; and a magazine is taken no nearer than the last */
#define VR_SUPPORT_REACH 0.30f
#define VR_SUPPORT_PLACE 0.20f
#define VR_SUPPORT_KEEP 0.38f
/* the weapon's handle taken again by the hand that let go of it, the other
keeping the weapon by its fore-end: the hand this near it (metres) */
#define VR_RETAKE_REACH 0.15f
#define VR_HANDOVER_APART 0.25f
#define VR_HANDOVER_SECONDS 1.5f
/* a grenade's throw: the hand's smoothed speed (metres a second) as its
button is let go, its fastest of late, which falls by VR_THROW_FALL a second
(a throw's hand slows as it lets go); for one that goes down more than
VR_THROW_DOWN of its way, as a hand lowered does, faster. A swing is the
hand faster than VR_THROW_SWING; its speed counts once the hand is
VR_THROW_TRAVEL (metres) from where it began, or where it took the grenade */
#define VR_THROW_SPEED 1.8f
#define VR_THROW_DOWN_SPEED 3.5f
#define VR_THROW_DOWN 0.7f
#define VR_THROW_FALL 8.0f
#define VR_THROW_SWING 0.8f
#define VR_THROW_TRAVEL 0.10f
/* a grip that closes this soon (seconds) after the trigger took a grenade: a
fist clenched all at once, not a grenade held */
#define VR_CLENCH_SECONDS 0.15f
/* while a hand holds a grenade, and this long after it lets go (seconds),
neither hand's swing is a punch: a throw's arm moves as fast as a punch. So
too after a weapon is let go, put, drawn or pulled, and out of a seat */
#define VR_PUNCH_CALM 0.5f
/* the weapon's hand, seen again, is known to be on foot from the next frame
drawn: until then it holds as while it was not seen */
#define VR_UNSEEN_UPDATES 3
/* a hand's velocity, for the weapon it lets fall (a VR server's rules):
its frames' over this long (seconds) */
#define VR_DROP_SMOOTH 0.05f
/* a weapon let go by a hand slower than this (metres a second) at no
shoulder falls after this long (seconds), and not at all if the hand closes
again first: a grip that slackens is no throw */
#define VR_LET_GO_STILL 0.5f
#define VR_LET_GO_SECONDS 0.18f
/* one opened over another weapon on the ground, slower than this (faster, it
throws its own away): held this long (seconds) for the hand to close again,
which exchanges the two if it was open for this long, no flicker of the grip */
#define VR_SWAP_STILL 1.2f
#define VR_SWAP_SECONDS 0.5f
#define VR_SWAP_OPEN 0.06f
/* a grip that closes this little before (seconds) a weapon comes under the
hand takes it too; the other hand this near (metres) to the weapon in hand,
from its handle to its fore-end, takes hold of that one, not of another */
#define VR_GRAB_EARLY 0.25f
#define VR_ON_WEAPON 0.20f
/* a hand's grip takes a weapon within its reach by holding the action this
long at most (seconds: long enough for the game's swap) */
#define VR_GRAB_SECONDS 0.6f
/* the pull: after the grip, within this long (seconds), the hand flicked
toward the head this fast (metres a second) having come this much nearer
(metres), or its wrist turned up this fast (radians a second, so 0.25
radians at the least); each speed smoothed over VR_DROP_SMOOTH, a frame's no
more than twice it: one frame's jump is no flick */
#define VR_PULL_SECONDS 1.5f
#define VR_PULL_SPEED 1.0f
#define VR_PULL_LEAST 0.04f
#define VR_PULL_TURN 5.0f
/* a pull of the trigger, the pump just worked and the weapon not ready yet,
is one for so long at most, and for so long once it is (seconds) */
#define VR_FIRE_KEPT 0.5f
#define VR_FIRE_READY 0.1f
/* no whip reloads this long after a blow of either hand, nor after a weapon
came into a hand or left it (seconds) */
#define VR_WHIP_STRUCK 0.8f
#define VR_WHIP_TAKEN 0.5f
/* a real jump holds the jump button so long (seconds): three ticks */
#define VR_JUMP_PRESS 0.1f
/* running, a hand strikes from this speed (metres a second): the arms swing at
two */
#define VR_RUN_PUNCH 3.5f
/* the way the player faces follows the head's in this long (seconds), and a
swing's way ahead counts so much of its height */
#define VR_RUN_FACING 0.7f
#define VR_RUN_FORE 0.5f
/* the head over its standing height is a jump or a stretch, over soon, or
the player as they stand now: it is their standing height once it has kept
within VR_STANDING_STILL (metres) for VR_STANDING_SECONDS, eased there
(metres a second, unseen); VR_STANDING_UP higher, a seated player got up,
in VR_STANDING_UP_SECONDS and at once */
#define VR_STANDING_STILL 0.02f
#define VR_STANDING_SECONDS 3.0f
#define VR_STANDING_EASE 0.02f
#define VR_STANDING_UP 0.15f
#define VR_STANDING_UP_SECONDS 0.5f
/* the hip: so far under the head at least (metres), so far from it at most,
along the floor */
#define VR_HIP_BELOW 0.45f
#define VR_HIP_AROUND 0.60f
/* a weapon's place at a hip (vr.holsters "hips"): so far to the side of the
body's middle at least, and so far ahead of the head at most (a hand at
rest before the belly is at none) */
#define VR_HOLSTER_SIDE 0.12f
#define VR_HOLSTER_AHEAD 0.22f

static char const *const vr_binding_names[VR_BIND_COUNT] =
{
	"none", "fire", "throw_grenade", "jump", "action", "melee", "switch_weapon", "switch_grenade", "flashlight",
	"crouch", "zoom", "scoreboard", "talk", "recentre"
};
static char const *const vr_control_names[VR_CONTROL_COUNT] = { "trigger", "grip", "lower", "upper", "click" };
static char const *const vr_role_names[VR_ROLE_COUNT] = { "main", "off" };
static unsigned long const vr_control_buttons[VR_CONTROL_COUNT] =
	{ VR_BUTTON_TRIGGER, VR_BUTTON_GRIP, VR_BUTTON_LOWER, VR_BUTTON_UPPER, VR_BUTTON_STICK };
static unsigned char const vr_default_bindings[VR_ROLE_COUNT][VR_CONTROL_COUNT] =
{
	{ VR_BIND_FIRE, VR_BIND_MELEE, VR_BIND_JUMP, VR_BIND_ACTION, VR_BIND_ZOOM },
	{ VR_BIND_THROW_GRENADE, VR_BIND_FLASHLIGHT, VR_BIND_SWITCH_GRENADE, VR_BIND_SWITCH_WEAPON, VR_BIND_CROUCH }
};

/* the pad's button each action presses (the standard preset's): an analog
button, or with VR_PAD_DIGITAL a digital one */
#define VR_PAD_DIGITAL 0x100
static unsigned short const vr_binding_pad[VR_BIND_COUNT] =
{
	0, VR_PAD_RIGHT_TRIGGER, VR_PAD_LEFT_TRIGGER, VR_PAD_A, VR_PAD_X, VR_PAD_B, VR_PAD_Y, VR_PAD_BLACK, VR_PAD_WHITE,
	VR_PAD_DIGITAL | VR_PAD_LEFT_THUMB, VR_PAD_DIGITAL | VR_PAD_RIGHT_THUMB, VR_PAD_DIGITAL | VR_PAD_BACK
};

/* the name of `names` that is the text from `at` to `end`, or -1 */
static int vr_name_at(char const *at, char const *end, char const *const *names, int count)
{
	int index;

	for (index = 0; index < count; index++)
	{
		size_t length = strlen(names[index]);

		if ((size_t)(end - at) == length && !strncmp(at, names[index], length))
			return index;
	}
	return -1;
}

int vr_input_bindings_parse(char const *text, unsigned char bindings[VR_ROLE_COUNT][VR_CONTROL_COUNT])
{
	int bad = 0;

	memcpy(bindings, vr_default_bindings, sizeof(vr_default_bindings));
	while (text && *text)
	{
		char const *item, *end, *dot, *equals;
		int role, control, action;

		while (*text == ' ' || *text == ',' || *text == ';' || *text == '\t')
			text++;
		if (!*text)
			break;
		item = text;
		while (*text && *text != ' ' && *text != ',' && *text != ';' && *text != '\t')
			text++;
		end = text;
		for (dot = item; dot < end && *dot != '.'; dot++)
			;
		for (equals = dot; equals < end && *equals != '='; equals++)
			;
		role = dot < end ? vr_name_at(item, dot, vr_role_names, VR_ROLE_COUNT) : -1;
		control = equals < end ? vr_name_at(dot + 1, equals, vr_control_names, VR_CONTROL_COUNT) : -1;
		action = equals < end ? vr_name_at(equals + 1, end, vr_binding_names, VR_BIND_COUNT) : -1;
		if (role < 0 || control < 0 || action < 0)
		{
			bad++;
			continue;
		}
		bindings[role][control] = (unsigned char)action;
	}
	return bad;
}

static int vr_move_index(struct vr_input_settings const *settings)
{
	if (settings->move_stick)
		return settings->move_stick - 1;
	return settings->left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT;
}

int vr_input_label(struct vr_input_settings const *settings, int weapon_hand, int lettered, int icon, char *label,
	unsigned int size)
{
	/* the icons: the pad's buttons, as the standard preset's actions, and
	from the 18th the actions themselves (0: neither) */
	static unsigned char const actions[] =
	{
		VR_BIND_JUMP, VR_BIND_MELEE, VR_BIND_ACTION, VR_BIND_SWITCH_WEAPON, VR_BIND_SWITCH_GRENADE, VR_BIND_FLASHLIGHT,
		VR_BIND_THROW_GRENADE, VR_BIND_FIRE, 0, 0, 0, 0, 0, VR_BIND_SCOREBOARD, VR_BIND_CROUCH, VR_BIND_ZOOM, 0, 0,
		VR_BIND_ACTION, VR_BIND_THROW_GRENADE, VR_BIND_FIRE, VR_BIND_FLASHLIGHT, VR_BIND_JUMP, VR_BIND_MELEE,
		VR_BIND_SWITCH_WEAPON, VR_BIND_SWITCH_GRENADE, VR_BIND_CROUCH, VR_BIND_ZOOM
	};
	static unsigned char const order[VR_CONTROL_COUNT] =
		{ VR_CONTROL_LOWER, VR_CONTROL_UPPER, VR_CONTROL_CLICK, VR_CONTROL_TRIGGER, VR_CONTROL_GRIP };
	static char const *const letters[VR_HAND_COUNT][2] = { { "X", "Y" }, { "A", "B" } };
	static char const *const sides[VR_HAND_COUNT] = { "L", "R" };
	int turn_hand = !vr_move_index(settings);
	int layout_hand = settings->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT;
	int index, role, action;

	if (icon == 12)
		return snprintf(label, size, "Menu") > 0;
	/* (accept and back: any hand's in the menus) */
	if (icon == 28 || icon == 29)
		return snprintf(label, size, "%s", letters[VR_HAND_RIGHT][icon - 28]) > 0;
	/* (moving and looking, the sticks: the move hand's is the other) */
	if (icon == 16 || icon == 17 || icon == 30 || icon == 31)
		return snprintf(label, size, "%s Stick", sides[(icon & 1) ? turn_hand : !turn_hand]) > 0;
	if (icon < 0 || icon >= (int)sizeof(actions) || !actions[icon])
		return 0;
	action = actions[icon];
	for (index = 0; index < VR_CONTROL_COUNT; index++)
	{
		int control = order[index];

		for (role = 0; role < VR_ROLE_COUNT; role++)
		{
			int hand = control == VR_CONTROL_TRIGGER || control == VR_CONTROL_GRIP ? weapon_hand :
				control == VR_CONTROL_CLICK ? turn_hand : layout_hand;

			if (settings->bindings[role][control] != action)
				continue;
			if (role == VR_ROLE_OFF)
				hand = !hand;
			if (control == VR_CONTROL_CLICK)
				return snprintf(label, size, "%s Stick", sides[hand]) > 0;
			if (control == VR_CONTROL_TRIGGER)
				return snprintf(label, size, "%s Trigger", sides[hand]) > 0;
			if (control != VR_CONTROL_GRIP)
			{
				int upper = control == VR_CONTROL_UPPER;

				if (lettered)
					return snprintf(label, size, "%s", letters[hand][upper]) > 0;
				return snprintf(label, size, "%s %s", sides[hand], letters[VR_HAND_RIGHT][upper]) > 0;
			}
			/* (with the gestures the main grip is the weapon's, the other's
			action is at the head) */
			if (!settings->gestures)
				return snprintf(label, size, "%s Grip", sides[hand]) > 0;
			if (role == VR_ROLE_OFF)
				return snprintf(label, size, "%s Grip at helmet", sides[hand]) > 0;
		}
	}
	if (action == VR_BIND_MELEE && settings->gestures)
		return snprintf(label, size, "Punch") > 0;
	/* (the menu button held: the scores) */
	return snprintf(label, size, action == VR_BIND_SCOREBOARD ? "Menu" : "Unbound") > 0;
}

/* an action pressed, by `value` (0 to 1: a trigger's pull for an analog
button) */
static void vr_bind(struct vr_pad *pad, int action, float value)
{
	unsigned short target;
	unsigned char amount;

	if (action <= VR_BIND_NONE || action >= VR_BIND_TALK || !(value > 0.0f))
		return;
	target = vr_binding_pad[action];
	if (target & VR_PAD_DIGITAL)
	{
		pad->buttons |= (unsigned short)(target & ~VR_PAD_DIGITAL);
		return;
	}
	amount = (unsigned char)((value > 1.0f ? 1.0f : value) * 255.0f + 0.5f);
	if (amount > pad->analog[target])
		pad->analog[target] = amount;
}

/* a hand's bound buttons pressed: the trigger by its pull when it fires or
throws, otherwise each pressed or not; `grip` is the grip's action (the
gestures may change it) */
static void vr_bind_hand(struct vr_pad *pad, struct vr_hand const *hand, unsigned char const bindings[VR_CONTROL_COUNT],
	int grip)
{
	int trigger = bindings[VR_CONTROL_TRIGGER];

	vr_bind(pad, trigger, trigger == VR_BIND_FIRE || trigger == VR_BIND_THROW_GRENADE ? hand->trigger :
		(hand->buttons & VR_BUTTON_TRIGGER) ? 1.0f : 0.0f);
	vr_bind(pad, grip, (hand->buttons & VR_BUTTON_GRIP) ? 1.0f : 0.0f);
	vr_bind(pad, bindings[VR_CONTROL_LOWER], (hand->buttons & VR_BUTTON_LOWER) ? 1.0f : 0.0f);
	vr_bind(pad, bindings[VR_CONTROL_UPPER], (hand->buttons & VR_BUTTON_UPPER) ? 1.0f : 0.0f);
	vr_bind(pad, bindings[VR_CONTROL_CLICK], (hand->buttons & VR_BUTTON_STICK) ? 1.0f : 0.0f);
}

static short vr_thumb(float value)
{
	if (value > 1.0f)
		value = 1.0f;
	else if (value < -1.0f)
		value = -1.0f;
	return (short)(value * 32767.0f);
}

/* the stick of larger push */
static void vr_merge_stick(short thumb[2], float const stick[2])
{
	short x = vr_thumb(stick[0]), y = vr_thumb(stick[1]);

	if ((long)x * x + (long)y * y > (long)thumb[0] * thumb[0] + (long)thumb[1] * thumb[1])
	{
		thumb[0] = x;
		thumb[1] = y;
	}
}

static void vr_press(struct vr_pad *pad, int analog, int down)
{
	if (down)
		pad->analog[analog] = 255;
}

static float vr_distance(float const a[3], float const b[3])
{
	float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];

	return sqrtf(x * x + y * y + z * z);
}

/* the turn of the main hand's stick this frame */
static float vr_stick_turn(struct vr_input *input, struct vr_input_settings const *settings, float x, float seconds)
{
	float push = fabsf(x);

	if (settings->snap_angle > 0.0f)
	{
		if (input->snapped)
		{
			if (push < VR_SNAP_RELEASE)
				input->snapped = 0;
			return 0.0f;
		}
		if (push < VR_SNAP_PUSH)
			return 0.0f;
		input->snapped = 1;
		/* (a push to the right turns to the right: the yaw grows to the left) */
		return x > 0.0f ? -settings->snap_angle : settings->snap_angle;
	}
	input->snapped = 0;
	if (push <= VR_TURN_DEAD_ZONE)
		return 0.0f;
	push = (push - VR_TURN_DEAD_ZONE) / (1.0f - VR_TURN_DEAD_ZONE);
	return (x > 0.0f ? -push : push) * settings->turn_rate * seconds;
}

/* room scale: the head stepped `room` (LOCAL x and z) from where the body
stands; whether the body walks after it, and if so `move`, the push toward
it in the head's axes, as the off stick's (right, ahead) */
static int vr_room_walk(struct vr_input const *input, struct vr_frame const *frame, float const room[2],
	float move[2])
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	float forward[3], length, push;
	float distance = sqrtf(room[0] * room[0] + room[1] * room[1]);

	if (!(distance > (input->room_walking ? VR_ROOM_STOP : VR_ROOM_START)))
		return 0;
	vr_rotate(frame->head.orientation, local_forward, forward);
	length = sqrtf(forward[0] * forward[0] + forward[2] * forward[2]);
	if (!(length > 1e-3f))
		return 0;
	push = (distance - VR_ROOM_STOP) / VR_ROOM_FULL;
	if (push > 1.0f)
		push = 1.0f;
	push /= distance * length;
	/* (the head's right is its forward turned a quarter to the right) */
	move[0] = (-room[0] * forward[2] + room[1] * forward[0]) * push;
	move[1] = (room[0] * forward[0] + room[1] * forward[2]) * push;
	return 1;
}

/* the way the walk goes on, for a head that faces `yaw` (LOCAL's, to the left;
`level`: it faces one, not straight up or down). The turns of the game's own
(the snap turn) turn the world under it, and so the way with them */
static float vr_move_path(struct vr_input *input, float yaw, int level, float seconds)
{
	float apart, most;

	if (!input->path_valid)
	{
		input->path_yaw = yaw;
		input->path_away = 0.0f;
		input->path_valid = 1;
	}
	if (level)
	{
		/* (the short way round) */
		apart = yaw - input->path_yaw;
		apart -= 6.2831853f * floorf(apart / 6.2831853f + 0.5f);
		if (fabsf(apart) <= VR_PATH_NEAR)
		{
			input->path_away = 0.0f;
			most = VR_PATH_STEER * seconds;
			input->path_yaw += apart * (most < 1.0f ? most : 1.0f);
		}
		else if ((input->path_away += seconds) > VR_PATH_LOOK)
		{
			most = VR_PATH_TURN * seconds;
			input->path_yaw += apart > most ? most : apart < -most ? -most : apart;
		}
	}
	return input->path_yaw;
}

/* how far to the left of the game's facing the stick's push goes: ahead of
the head, or on foot of what vr.move_toward says. A walk after the head is
the head's always */
static float vr_move_turn(struct vr_input *input, struct vr_frame const *frame, struct vr_input_settings const *settings,
	int hand, float seconds)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	float head[3], pointing[3];

	/* (a new push is a new way) */
	if (settings->move_toward != VR_MOVE_PATH || !settings->walking || !input->stick_moving)
		input->path_valid = 0;

	if (input->room_walking || !settings->walking || settings->move_toward == VR_MOVE_HEAD)
		return settings->move_turn;
	if (settings->move_toward == VR_MOVE_WEAPON)
		return 0.0f;
	vr_rotate(frame->head.orientation, local_forward, head);
	if (settings->move_toward == VR_MOVE_PATH)
	{
		float yaw = atan2f(-head[0], -head[2]);

		if (!input->stick_moving)
			return settings->move_turn;
		return settings->move_turn + vr_move_path(input, yaw,
			head[0] * head[0] + head[2] * head[2] > VR_MOVE_LEVEL * VR_MOVE_LEVEL, seconds) - yaw;
	}
	vr_rotate(frame->hand[hand].aim.orientation, local_forward, pointing);
	/* (LOCAL's yaw, to the left: a hand near straight up or down has none) */
	if (frame->hand[hand].tracked && pointing[0] * pointing[0] + pointing[2] * pointing[2] > VR_MOVE_LEVEL * VR_MOVE_LEVEL)
	{
		input->move_yaw = atan2f(-pointing[0], -pointing[2]);
		input->move_yaw_valid = 1;
	}
	if (!input->move_yaw_valid)
		return settings->move_turn;
	return settings->move_turn + input->move_yaw - atan2f(-head[0], -head[2]);
}

/* a walk's push as the game's stick reads it: past its dead range, or a step
of less than about 17 cm would not move the unit at all */
static short vr_thumb_past_dead_range(short thumb)
{
	long past = (long)thumb * (32767L - VR_STICK_DEAD_RANGE) / 32767L;

	return (short)(thumb > 0 ? past + VR_STICK_DEAD_RANGE : thumb < 0 ? past - VR_STICK_DEAD_RANGE : 0);
}

/* the stick as pushed less the game's dead range, each way as the game takes
it, and no longer than a full push: turned toward where the weapon points
after, not before, else a push at an angle to it loses its lesser part, goes
slower and to the side, and sways as the weapon does */
static void vr_push_past_dead_range(float move[2])
{
	float dead = (float)VR_STICK_DEAD_RANGE / 32767.0f, length;
	int axis;

	for (axis = 0; axis < 2; axis++)
	{
		float push = fabsf(move[axis]);

		push = push > dead ? (push - dead) / (1.0f - dead) : 0.0f;
		move[axis] = move[axis] < 0.0f ? -push : push;
	}
	length = sqrtf(move[0] * move[0] + move[1] * move[1]);
	for (axis = 0; axis < 2 && length > 1.0f; axis++)
		move[axis] /= length;
}

/* the motion of `velocity` of the place `along` the weapon ahead of the hand
draws it back, level: toward the head, or before the body against where the
head faces (a hand beside the body comes back past the head, not to it) */
static int vr_drawn_back(struct vr_input const *input, struct vr_frame const *frame, int hand, float along,
	float const velocity[3], float speed)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	float out[2], facing[3], length, level;

	out[0] = frame->hand[hand].grip.position[0] + along * input->hand_ahead[hand][0] - frame->head.position[0];
	out[1] = frame->hand[hand].grip.position[2] + along * input->hand_ahead[hand][2] - frame->head.position[2];
	length = sqrtf(out[0] * out[0] + out[1] * out[1]);
	vr_rotate(frame->head.orientation, local_forward, facing);
	level = sqrtf(facing[0] * facing[0] + facing[2] * facing[2]);
	return velocity[0] * out[0] + velocity[2] * out[1] < -VR_PUNCH_BACK * speed * length ||
		(facing[0] * out[0] + facing[2] * out[1] > 0.0f &&
		velocity[0] * facing[0] + velocity[2] * facing[2] < -VR_PUNCH_BACK * speed * level);
}

/* each hand's swing, fast enough to strike, by the place on its weapon that
touches something (the hand's own while nothing does) */
static void vr_swings(struct vr_input *input, struct vr_frame const *frame, struct vr_input_settings const *settings,
	float seconds)
{
	float punch_speed = input->run.running && settings->punch_speed < VR_RUN_PUNCH ? VR_RUN_PUNCH : settings->punch_speed;
	static float const still[3] = { 0.0f, 0.0f, 0.0f };
	int hand, axis;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		float along = settings->touching[hand] ? settings->touch_along[hand] : 0.0f;
		float arm = vr_distance(input->hand_velocity[hand], still);
		float moving[3], of_late[3], way[3], speed, slowest;
		struct vr_hand const *state = &frame->hand[hand];
		int let_down;

		for (axis = 0; axis < 3; axis++)
		{
			moving[axis] = input->hand_moving[hand][axis] + along * input->hand_turning[hand][axis];
			of_late[axis] = input->hand_velocity[hand][axis] + along * input->hand_turned[hand][axis];
		}
		speed = vr_distance(moving, still);
		/* (the slowest of what must be fast, as a strike's speed) */
		slowest = vr_distance(of_late, still) / VR_PUNCH_SMOOTHED;
		slowest = slowest < speed ? slowest : speed;
		slowest = arm / VR_PUNCH_ARM < slowest ? arm / VR_PUNCH_ARM : slowest;
		input->swing[hand] -= seconds;
		input->swing_own[hand] -= seconds;
		/* (seen again, the hand may be anywhere: what it did before is over) */
		if (arm < VR_PUNCH_STIR || (!state->guessed && input->unseen[hand] > VR_PUNCH_UNSEEN))
			input->swing_path[hand] = input->swing_step[hand] = 0.0f;
		input->unseen[hand] = state->guessed ? input->unseen[hand] + seconds : 0.0f;
		input->swing_path[hand] += speed * seconds;
		if (speed * seconds > input->swing_step[hand])
			input->swing_step[hand] = speed * seconds;
		let_down = settings->touching[hand] != VR_TOUCH_FOE && moving[1] < -VR_PUNCH_DOWN * speed &&
			sqrtf((state->grip.position[0] - frame->head.position[0]) * (state->grip.position[0] - frame->head.position[0]) +
				(state->grip.position[2] - frame->head.position[2]) * (state->grip.position[2] - frame->head.position[2])) <
			VR_PUNCH_DOWN_NEAR;
		if (vr_distance(input->hand_moving[hand], still) < VR_PUNCH_MOST && !let_down &&
			input->unseen[hand] <= VR_PUNCH_UNSEEN &&
			input->swing_path[hand] - input->swing_step[hand] >= VR_PUNCH_PATH &&
			!vr_drawn_back(input, frame, hand, along, moving, speed))
		{
			if (slowest > punch_speed)
				input->swing[hand] = VR_PUNCH_KEPT;
			vr_rotate(frame->head.orientation, settings->strike_way[hand], way);
			if (slowest > punch_speed * VR_PUNCH_EASY &&
				moving[0] * way[0] + moving[1] * way[1] + moving[2] * way[2] > VR_PUNCH_WAY * speed)
			{
				input->swing_own[hand] = VR_PUNCH_KEPT;
			}
		}
		if (input->punch_calm > 0.0f)
			input->swing[hand] = input->swing_own[hand] = 0.0f;
		/* (nor by the rest of the swing that struck, as it stops) */
		if (!settings->touching[hand] || (arm < punch_speed * VR_PUNCH_REST &&
			input->swing[hand] <= 0.0f && input->swing_own[hand] <= 0.0f))
		{
			input->struck[hand] = 0;
		}
	}
}

/* the hand strikes what it touches */
/* (`reaches`: an empty hand at a vehicle or a weapon that it may take: it
strikes a foe alone) */
static int vr_punched(struct vr_input const *input, struct vr_input_settings const *settings, int hand, int reaches)
{
	return settings->touching[hand] >= (reaches ? VR_TOUCH_FOE : VR_TOUCH_ANY) && !input->struck[hand] &&
		input->melee_wait <= 0.0f &&
		(input->swing[hand] > 0.0f || (settings->touching[hand] == VR_TOUCH_FOE && input->swing_own[hand] > 0.0f));
}

/* neither hand holds a grenade, nor has swung */
static void vr_grenades_kept(struct vr_input *input)
{
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		input->grenade_held[hand] = input->throw_from_valid[hand] = 0;
		input->throw_peak_speed[hand] = 0.0f;
	}
}

/* what vr_pouch.c asks of the grenades left */
static void vr_grenades_left(struct vr_input_settings const *settings, struct vr_pouch_now *now)
{
	now->chosen = settings->grenade_type == 1;
	now->left[now->chosen] = settings->grenades;
	now->left[!now->chosen] = settings->grenades_other;
	now->toggle = settings->grip_toggle;
	now->game = !settings->drop;
}

/* once a frame, before the grips do anything else: the grenades they take
from the chest, hold and let go of (vr_pouch.c) */
static void vr_grenade_grips(struct vr_input *input, struct vr_frame const *frame,
	struct vr_input_settings const *settings, int menus, float seconds)
{
	int main_index = input->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT, hand, took;
	int can = input->physical && settings->throw_gesture && settings->walking && !settings->handles && !menus;
	struct vr_pouch_now now;

	memset(&now, 0, sizeof(now));
	vr_grenades_left(settings, &now);
	if (!menus)
		input->grenades_worn = can;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		unsigned long pressed = frame->hand[hand].buttons & ~input->held[hand];
		float const *velocity = input->hand_velocity[hand];

		now.closed[hand] = (frame->hand[hand].buttons & VR_BUTTON_GRIP) != 0;
		now.pressed[hand] = (pressed & VR_BUTTON_GRIP) != 0;
		now.pulled[hand] = (pressed & VR_BUTTON_TRIGGER) != 0;
		now.speed[hand] = sqrtf(velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2]);
		/* (not a hand at work on the weapon, however near the chest that is
		held) */
		now.free[hand] = can && !input->hook[hand].out && !input->grabbing[hand] &&
			!vr_helmet_grip(&input->helmet, hand) &&
			(hand == main_index ? !input->holding : !input->off_holding && input->hold == VR_HELD_ONE &&
				!input->supporting && !input->magazine && !(settings->reload & (VR_RELOAD_NEAR | VR_RELOAD_BEGUN)));
	}
	/* (a live one comes before the chest's) */
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_catch_now live;

		/* (one in the hand stays there through a pause and while the weapon's
		hand is not seen: the game's side ends it with the player's life, a seat
		or a film; let go of meanwhile, it leaves as play goes on) */
		if (menus && input->caught.hand[hand].held)
			continue;
		live.free = now.free[hand] && !input->grenade_held[hand];
		live.closed = now.closed[hand];
		live.pressed = now.pressed[hand];
		live.toggle = now.toggle;
		live.reach = settings->catch_reach[hand];
		live.gone = settings->catch_gone[hand] || !settings->physical || !settings->gestures || !settings->walking ||
			settings->handles;
		live.velocity = input->throw_peak_speed[hand] > now.speed[hand] ? input->throw_peak[hand] : input->hand_velocity[hand];
		if (vr_catch_update(&input->caught, hand, &live, seconds))
		{
			input->throw_from_valid[hand] = 0;
			input->throw_peak_speed[hand] = 0.0f;
		}
		/* (a grip that began a pull is the catch's, if one comes in time, and
		not the chest's) */
		now.free[hand] = now.free[hand] && !input->pull_closed[hand] && !vr_catch_grip(&input->caught, hand);
		/* (nor is its throw a punch) */
		if (vr_catch_grip(&input->caught, hand))
			input->punch_calm = VR_PUNCH_CALM;
	}
	took = vr_pouch_update(&input->pouch, frame, &now, input->grenade_held, seconds);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (took & (1 << hand))
		{
			input->grenades_taken++;
			input->grenade_hand = hand;
			input->throw_from_valid[hand] = 0;
			input->throw_peak_speed[hand] = 0.0f;
		}
	}
}

/* the hand's grip holds a grenade or the helmet, or has just given one away:
it is for nothing else till it opens */
static int vr_grip_taken(struct vr_input const *input, int hand)
{
	return input->grenade_held[hand] == VR_GRENADE_GRIP || input->pouch.hand[hand].spent ||
		vr_catch_grip(&input->caught, hand) ||
		vr_helmet_grip(&input->helmet, hand);
}

/* the hand let go of its grenade, by its button (`bindings`' throw_grenade)
or by the grip that holds it, in a swing: a throw (vr.throw_gesture);
untracked, as a fast swing may leave it, its speed of late stands */
static int vr_thrown(struct vr_input *input, struct vr_frame const *frame, struct vr_input_settings const *settings,
	int index, unsigned char const bindings[VR_CONTROL_COUNT], float seconds)
{
	struct vr_hand const *hand = &frame->hand[index];
	struct vr_pouch_hand *own = &input->pouch.hand[index];
	float const *velocity = input->hand_velocity[index];
	float const *peak = input->throw_peak[index];
	float speed = sqrtf(velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2]);
	int held = 0, pressed = 0, control, thrown, kind = -1;
	int trigger = bindings[VR_CONTROL_TRIGGER] == VR_BIND_THROW_GRENADE;

	for (control = 0; control < VR_CONTROL_COUNT; control++)
	{
		if (bindings[control] == VR_BIND_THROW_GRENADE)
		{
			held |= (hand->buttons & vr_control_buttons[control]) != 0;
			/* (the trigger of a fist closes the fist: it takes no grenade; nor
			does one of a hand that is not raised to throw) */
			pressed |= (hand->buttons & ~input->held[index] & vr_control_buttons[control]) != 0 &&
				(control != VR_CONTROL_TRIGGER || !(hand->buttons & VR_BUTTON_GRIP)) &&
				(control != VR_CONTROL_TRIGGER || !input->physical || vr_pouch_raised(frame, index));
		}
	}
	/* (nor does a fist whose trigger closed first: the grenade goes back, and a
	punch is one as if it had never been taken) */
	if (input->grenade_held[index] == VR_GRENADE_BUTTON && trigger && own->seconds < VR_CLENCH_SECONDS &&
		(hand->buttons & ~input->held[index] & VR_BUTTON_GRIP))
	{
		input->grenade_held[index] = VR_GRENADE_NONE;
		input->punch_calm = input->clench_calm[index] - own->seconds;
		input->grenades_back[index]++;
		return 0;
	}
	if (pressed && !input->grenade_held[index] && !vr_helmet_grip(&input->helmet, index) &&
		!vr_catch_grip(&input->caught, index))
	{
		struct vr_pouch_now now;

		vr_grenades_left(settings, &now);
		kind = vr_pouch_kind(&input->pouch, &now, input->grenade_held);
	}
	if (kind >= 0)
	{
		input->grenade_held[index] = VR_GRENADE_BUTTON;
		input->clench_calm[index] = input->punch_calm;
		own->type = kind;
		own->live = own->passed = 0;
		own->seconds = 0.0f;
		input->grenades_taken++;
		input->grenade_hand = index;
		input->throw_from_valid[index] = 0;
		input->throw_peak_speed[index] = 0.0f;
	}
	/* (the way and the speed it is thrown with: its smoothed velocity at its
	fastest of late, falling as the speed does) */
	input->throw_peak_speed[index] -= VR_THROW_FALL * seconds;
	if (hand->tracked && !hand->kept)
	{
		if (!input->throw_from_valid[index] || speed < VR_THROW_SWING)
			memcpy(input->throw_from[index], hand->grip.position, sizeof(input->throw_from[index]));
		input->throw_from_valid[index] = 1;
		if (speed >= input->throw_peak_speed[index] &&
			vr_distance(input->throw_from[index], hand->grip.position) >= VR_THROW_TRAVEL)
		{
			input->throw_peak_speed[index] = speed;
			memcpy(input->throw_peak[index], velocity, sizeof(input->throw_peak[index]));
		}
	}
	if (!input->grenade_held[index])
		return 0;
	/* (a grenade in a hand, and a moment after it is let go: no punch) */
	input->punch_calm = VR_PUNCH_CALM;
	if (input->grenade_held[index] == VR_GRENADE_GRIP ? !own->opened : held)
		return 0;
	/* (not let go but its button no longer the grenade's: the hand took the
	weapon, or talks) */
	for (control = 0, thrown = input->grenade_held[index] == VR_GRENADE_GRIP; control < VR_CONTROL_COUNT; control++)
		thrown |= bindings[control] == VR_BIND_THROW_GRENADE;
	input->grenade_held[index] = VR_GRENADE_NONE;
	memcpy(input->throw_velocity[index], peak, sizeof(input->throw_velocity[index]));
	thrown = thrown && input->throw_peak_speed[index] >
		(peak[1] < -VR_THROW_DOWN * sqrtf(peak[0] * peak[0] + peak[1] * peak[1] + peak[2] * peak[2]) ?
			VR_THROW_DOWN_SPEED : VR_THROW_SPEED);
	/* (a live one falls from a hand that opens without a swing; opened at the
	chest, it is given back, whatever the hand did on its way there) */
	if (own->opened && speed < VR_THROW_SPEED)
	{
		if (vr_pouch_at(frame, index))
			thrown = 0;
		else if (own->live && !thrown)
		{
			memcpy(input->throw_velocity[index], velocity, sizeof(input->throw_velocity[index]));
			thrown = 1;
		}
	}
	if (!thrown)
	{
		input->grenades_back[index]++;
		return 0;
	}
	input->throw_type[index] = own->type;
	return 1;
}

int vr_input_from_head(struct vr_frame const *frame, float const position[3], float out[3])
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	float forward[3], offset[3], length;
	int axis;

	vr_rotate(frame->head.orientation, local_forward, forward);
	length = sqrtf(forward[0] * forward[0] + forward[2] * forward[2]);
	if (length < 1e-3f)
		return 0;
	forward[0] /= length;
	forward[2] /= length;
	for (axis = 0; axis < 3; axis++)
		offset[axis] = position[axis] - frame->head.position[axis];
	/* (right of the head's forward (x, z) is (-z, x)) */
	out[0] = offset[2] * forward[0] - offset[0] * forward[2];
	out[1] = offset[1];
	out[2] = -(offset[0] * forward[0] + offset[2] * forward[2]);
	return 1;
}

/* the shoulder the hand is at, about the head's yaw: VR_HAND_LEFT or
VR_HAND_RIGHT (the head's sides), or -1 */
static int vr_at_shoulder(struct vr_frame const *frame, struct vr_hand const *hand)
{
	float place[3];

	if (!hand->tracked || !vr_input_from_head(frame, hand->grip.position, place) ||
		place[1] < -VR_SHOULDER_BELOW || place[1] > VR_SHOULDER_ABOVE ||
		place[2] < -VR_SHOULDER_AHEAD || place[2] > VR_SHOULDER_BEHIND ||
		fabsf(place[0]) < VR_SHOULDER_SIDE_NEAR || fabsf(place[0]) > VR_SHOULDER_SIDE_FAR)
	{
		return -1;
	}
	return place[0] > 0.0f ? VR_HAND_RIGHT : VR_HAND_LEFT;
}

/* the hand's grip at the head, before the face (the visor touched): not at
a shoulder */
static int vr_at_head(struct vr_frame const *frame, struct vr_hand const *hand)
{
	return hand->tracked && vr_distance(hand->grip.position, frame->head.position) < VR_HEAD_REACH &&
		vr_at_shoulder(frame, hand) < 0;
}

/* the off hand's grip pressed there: its action, a tap */
static void vr_head_tapped(struct vr_input *input)
{
	if (input->light_wait <= 0.0f)
		input->tap_seconds = VR_PRESS_SECONDS;
}

/* once a frame, before the grips do anything else: the helmet (vr_helmet.c) */
static void vr_helmet_grips(struct vr_input *input, struct vr_frame const *frame,
	struct vr_input_settings const *settings, float seconds)
{
	int main_index = input->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT, hand, alone;
	struct vr_helmet_now now;

	memset(&now, 0, sizeof(now));
	now.can = settings->helmet && settings->physical && settings->gestures && settings->walking && !settings->handles;
	now.toggle = settings->grip_toggle;
	now.hips = settings->hip_holsters;
	now.unarmed = !input->holding && !input->off_holding && !input->grenade_held[VR_HAND_LEFT] &&
		!input->grenade_held[VR_HAND_RIGHT];
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		now.closed[hand] = (frame->hand[hand].buttons & VR_BUTTON_GRIP) != 0;
		now.pressed[hand] = now.closed[hand] && !(input->held[hand] & VR_BUTTON_GRIP);
		now.free[hand] = !input->hook[hand].out && !input->grabbing[hand] && !input->pull_closed[hand] &&
			!input->grenade_held[hand] && !input->pouch.hand[hand].spent &&
			(hand == main_index ? !input->holding : !input->off_holding && !input->magazine);
		now.keeps[hand] = !settings->hip_holsters && vr_at_shoulder(frame, &frame->hand[hand]) >= 0 &&
			settings->shoulder_full[vr_at_shoulder(frame, &frame->hand[hand])];
	}
	alone = vr_helmet_update(&input->helmet, frame, &now, seconds);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		/* (a grip that waited there for the other hand is a press now: a tap,
		if it has opened since) */
		if ((alone & (1 << hand)) && now.closed[hand])
			input->held[hand] &= ~VR_BUTTON_GRIP;
		else if ((alone & (1 << hand)) && vr_at_head(frame, &frame->hand[hand]))
			vr_head_tapped(input);
		if (vr_helmet_grip(&input->helmet, hand))
			input->punch_calm = VR_PUNCH_CALM;
	}
}

/* how far from a trackpad's centre its click is a face button's, of 1 */
#define VR_TRACKPAD_MIDDLE 0.4f

float vr_nearest_refresh_rate(const float *rates, unsigned long count, float wanted)
{
	float nearest = 0.0f;
	unsigned long index;

	if (!(wanted > 0.0f))
		return 0.0f;
	for (index = 0; index < count; index++)
	{
		if (!index || fabsf(rates[index] - wanted) < fabsf(nearest - wanted))
			nearest = rates[index];
	}
	return nearest;
}

unsigned long vr_trackpad_button(int pressed, float y, unsigned long middle, unsigned long was)
{
	if (!pressed)
		return 0;
	if (was)
		return was;
	return y > VR_TRACKPAD_MIDDLE ? VR_BUTTON_UPPER : y < -VR_TRACKPAD_MIDDLE ? VR_BUTTON_LOWER : middle;
}

static int vr_at_hip(struct vr_frame const *frame, struct vr_hand const *hand)
{
	float x = hand->grip.position[0] - frame->head.position[0];
	float z = hand->grip.position[2] - frame->head.position[2];

	return hand->tracked && hand->grip.position[1] < frame->head.position[1] - VR_HIP_BELOW &&
		x * x + z * z < VR_HIP_AROUND * VR_HIP_AROUND;
}

/* the side whose weapon's place the hand is at (vr.holsters), as
vr_at_shoulder tells a shoulder: VR_HAND_LEFT, VR_HAND_RIGHT or -1 */
static int vr_at_holster(struct vr_frame const *frame, struct vr_input_settings const *settings,
	struct vr_hand const *hand)
{
	float place[3];

	if (!settings->hip_holsters)
		return vr_at_shoulder(frame, hand);
	if (!vr_at_hip(frame, hand) || !vr_input_from_head(frame, hand->grip.position, place) ||
		fabsf(place[0]) < VR_HOLSTER_SIDE || place[2] < -VR_HOLSTER_AHEAD)
	{
		return -1;
	}
	return place[0] > 0.0f ? VR_HAND_RIGHT : VR_HAND_LEFT;
}

/* a grip's doing at a shoulder (VR_SHOULDER_*), for vr_view.c */
static void vr_shoulder(struct vr_input *input, int kind, int side)
{
	input->shoulder_kind = kind;
	input->shoulder_side = side;
	input->shoulder_hand = input->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT;
	input->shoulder_grabs++;
	input->punch_calm = VR_PUNCH_CALM;
}

/* where the hand takes a magazine from: the hip, or over a shoulder with
the weapons at the hips */
static int vr_at_magazine(struct vr_frame const *frame, struct vr_input_settings const *settings,
	struct vr_hand const *hand)
{
	return settings->hip_holsters ? vr_at_shoulder(frame, hand) >= 0 : vr_at_hip(frame, hand);
}

/* the reload by hand's magazine stays in a closed hand that is not seen, or
whose weapon will not take it, for no longer than this (seconds) */
#define VR_MAGAZINE_UNSURE 0.25f

int vr_input_kept(struct vr_input const *input, struct vr_input_settings const *settings)
{
	int off = 1 << (input->left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT);
	int main_hand = 1 << (input->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT);

	/* (a weapon passed to a hand that lay lightly on it stays there: that
	hand never moved) */
	return (input->magazine || (settings->reload & VR_RELOAD_NEAR) || (input->hold != VR_HELD_ONE && !settings->grip_toggle) ? off : 0) |
		(input->passed && input->holding && input->gripped && !settings->grip_toggle ? main_hand : 0);
}

/* the reload by hand (the head of this file): a magazine taken at the hip
(over a shoulder with the weapons at the hips) and brought to the weapon, or
let go of on the way, which comes to nothing */
static void vr_magazine(struct vr_input *input, struct vr_frame const *frame,
	struct vr_input_settings const *settings, float seconds)
{
	int main_index = input->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT;
	int off_index = main_index == VR_HAND_LEFT ? VR_HAND_RIGHT : VR_HAND_LEFT;
	struct vr_hand const *off = &frame->hand[off_index];
	float apart;

	/* (the weapon's own steps: the first is the button's press) */
	if (settings->reload_presses != input->reload_presses)
	{
		input->reload_presses = settings->reload_presses;
		if (settings->reload_gesture && input->holding)
			input->reload_seconds[VR_ROLE_MAIN] = VR_RELOAD_SECONDS;
	}
	if (!settings->reload_gesture || input->off_holding || !(off->buttons & VR_BUTTON_GRIP) ||
		(settings->reload & VR_RELOAD_FED))
	{
		input->magazine = 0;
		return;
	}
	/* (a hand at the hip, not seen for a moment, still has it) */
	if ((!settings->can_reload[VR_ROLE_MAIN] && !(settings->reload & VR_RELOAD_BEGUN)) || !input->holding ||
		!off->tracked || !frame->hand[main_index].tracked)
	{
		input->magazine_unsure += seconds;
		if (input->magazine_unsure > VR_MAGAZINE_UNSURE)
			input->magazine = 0;
		return;
	}
	input->magazine_unsure = 0.0f;
	apart = vr_distance(off->grip.position, frame->hand[main_index].grip.position);
	if (input->magazine)
	{
		/* (with steps of its own, it goes where the weapon takes it) */
		if (!(settings->reload & VR_RELOAD_HAS_STEPS) && (apart < VR_SUPPORT_REACH || input->off_at_weapon))
		{
			input->magazine = 0;
			input->reload_seconds[VR_ROLE_MAIN] = VR_RELOAD_SECONDS;
			input->reloads++;
		}
	}
	else if ((off->buttons & ~input->held[off_index] & VR_BUTTON_GRIP) && apart > VR_SUPPORT_KEEP &&
		!vr_grip_taken(input, off_index) &&
		!(settings->reload & VR_RELOAD_WHIPPED) && !input->off_at_weapon && vr_at_magazine(frame, settings, off) &&
		!settings->grab_reach[off_index] && !settings->board_reach[off_index] &&
		!settings->pull_target[off_index])
	{
		input->magazine = 1;
		input->magazines_taken++;
	}
}

/* each hand's velocity of late, from its places frame to frame, smoothed
over VR_DROP_SMOOTH seconds (none while it is not tracked, or kept where it
was), and how where it points changes, as much */
static void vr_hand_velocities(struct vr_input *input, struct vr_frame const *frame, float seconds)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	int hand, axis;
	float blend = seconds < VR_DROP_SMOOTH ? seconds / VR_DROP_SMOOTH : 1.0f;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hand const *state = &frame->hand[hand];
		int seen = state->tracked && !state->kept;
		int moved = seen && input->hand_place_valid[hand] && seconds > 0.0f;
		float ahead[3];

		vr_rotate(state->aim.orientation, local_forward, ahead);
		for (axis = 0; axis < 3; axis++)
		{
			float now = moved ? (state->grip.position[axis] - input->hand_place[hand][axis]) / seconds : 0.0f;

			input->hand_turning[hand][axis] = moved ? (ahead[axis] - input->hand_ahead[hand][axis]) / seconds : 0.0f;
			input->hand_turned[hand][axis] +=
				(input->hand_turning[hand][axis] - input->hand_turned[hand][axis]) * blend;
			input->hand_moving[hand][axis] = now;
			input->hand_velocity[hand][axis] += (now - input->hand_velocity[hand][axis]) * blend;
		}
		memcpy(input->hand_place[hand], state->grip.position, sizeof(input->hand_place[hand]));
		memcpy(input->hand_ahead[hand], ahead, sizeof(input->hand_ahead[hand]));
		input->hand_place_valid[hand] = seen;
	}
}

/* the hands swap: the other aims and holds the weapon */
static void vr_swap_hands(struct vr_input *input)
{
	input->left_handed = !input->left_handed;
	input->swaps++;
	input->holster = 0;
	input->handover = 0;
	input->hold = input->hold_was = VR_HELD_ONE;
	input->finger_weapon = input->passed = 0;
}

static void vr_grab(struct vr_input *input, int hand);
static void vr_swap(struct vr_input *input, struct vr_input_settings const *settings, int hand);
static int vr_boards(struct vr_input const *input, struct vr_frame const *frame,
	struct vr_input_settings const *settings, int hand);
static void vr_board(struct vr_input *input, struct vr_input_settings const *settings, int hand);
static void vr_pull_arm(struct vr_input *input, struct vr_frame const *frame, int hand);

/* the weapon in hand has its own place for the other hand ahead of the main
one, on its fore-end */
static int vr_weapon_long(struct vr_input_settings const *settings)
{
	return settings->off_place[2] < -VR_HOLD_LONG;
}

/* where the other hand is, as if its grip closed there: how it would hold
the weapon (VR_HELD_*) */
static int vr_weapon_zone(struct vr_frame const *frame, struct vr_input_settings const *settings, int left_handed)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	struct vr_hand const *main_hand = &frame->hand[left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT];
	struct vr_hand const *off_hand = &frame->hand[left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT];
	float pointing[4], forward[3], place[3], apart, ahead = 0.0f;
	int axis;

	if (!settings->weapon || !main_hand->tracked || !off_hand->tracked ||
		vr_distance(off_hand->grip.position, frame->head.position) < VR_HEAD_REACH)
	{
		return VR_HELD_ONE;
	}
	vr_hand_pointing(main_hand, settings->aim_pitch, pointing);
	apart = vr_distance(main_hand->grip.position, off_hand->grip.position);
	if (!vr_weapon_long(settings))
	{
		vr_rotate(pointing, settings->off_place, place);
		for (axis = 0; axis < 3; axis++)
			place[axis] += main_hand->grip.position[axis];
		return apart < VR_SUPPORT_REACH || vr_distance(off_hand->grip.position, place) < VR_SUPPORT_PLACE ?
			VR_HELD_SUPPORT : VR_HELD_ONE;
	}
	if (apart < VR_SWAP_REACH)
		return VR_HELD_SUPPORT;
	vr_rotate(pointing, local_forward, forward);
	for (axis = 0; axis < 3; axis++)
		ahead += forward[axis] * (off_hand->grip.position[axis] - main_hand->grip.position[axis]);
	return apart <= VR_TWO_HANDED_REACH && ahead >= 0.5f * apart ? VR_HELD_BOTH : VR_HELD_ONE;
}

/* the other hand is on the weapon in hand itself: near the line from its
handle to its place for that hand */
static int vr_on_weapon(struct vr_frame const *frame, struct vr_input_settings const *settings, int left_handed)
{
	struct vr_hand const *main_hand = &frame->hand[left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT];
	struct vr_hand const *off_hand = &frame->hand[left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT];
	float pointing[4], place[3], from[3], along = 0.0f, length = 0.0f, square = 0.0f;
	int axis;

	vr_hand_pointing(main_hand, settings->aim_pitch, pointing);
	vr_rotate(pointing, settings->off_place, place);
	for (axis = 0; axis < 3; axis++)
	{
		from[axis] = off_hand->grip.position[axis] - main_hand->grip.position[axis];
		along += from[axis] * place[axis];
		length += place[axis] * place[axis];
	}
	along = length > 0.0f ? along / length : 0.0f;
	along = along < 0.0f ? 0.0f : along > 1.0f ? 1.0f : along;
	for (axis = 0; axis < 3; axis++)
		square += (from[axis] - place[axis] * along) * (from[axis] - place[axis] * along);
	return square < VR_ON_WEAPON * VR_ON_WEAPON;
}

/* both hands on the weapon in hand (the head of this file): taken hold of,
held and let go of by the other hand's grip */
static void vr_two_hands(struct vr_input *input, struct vr_frame const *frame,
	struct vr_input_settings const *settings, int menus, float seconds)
{
	int main_index = input->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT, axis;
	int off_index = main_index == VR_HAND_LEFT ? VR_HAND_RIGHT : VR_HAND_LEFT;
	struct vr_hand const *off = &frame->hand[off_index];
	int toggle = input->physical && settings->grip_toggle, side;
	int closed = (off->buttons & VR_BUTTON_GRIP) != 0, pressed = closed && !(input->held[off_index] & VR_BUTTON_GRIP);
	int zone = vr_weapon_zone(frame, settings, input->left_handed);
	float apart[3], passing = 0.0f;

	for (axis = 0; axis < 3; axis++)
		apart[axis] = off->grip.position[axis] - frame->hand[main_index].grip.position[axis];
	if (input->hold_again > 0.0f)
		input->hold_again -= seconds;
	if (!settings->weapon || (input->physical && (!input->holding || input->off_holding || input->fore)))
	{
		input->hold = input->hold_was = VR_HELD_ONE;
		return;
	}
	/* (another weapon in the hand: held on if the hand is on that one too) */
	if (input->hold_weapon != settings->weapon)
	{
		input->hold_weapon = settings->weapon;
		input->hold = input->hold ? zone : VR_HELD_ONE;
		input->hold_was = VR_HELD_ONE;
	}
	if (input->hold)
	{
		if (toggle ? !pressed : closed)
		{
			/* (from its handle to its fore-end, never back) */
			if (!vr_weapon_long(settings))
				input->hold = VR_HELD_SUPPORT;
			else if (zone == VR_HELD_BOTH)
				input->hold = VR_HELD_BOTH;
			return;
		}
		input->hold_was = input->hold;
		input->hold_again = toggle ? 0.0f : VR_HOLD_AGAIN;
		memcpy(input->hold_from, apart, sizeof(apart));
		input->hold = VR_HELD_ONE;
		return;
	}
	/* (a part of the weapon's is what its grip is for) */
	if (menus || !closed || (toggle && !pressed) || (settings->reload & VR_RELOAD_NEAR))
		return;
	/* (or the rope of its hook, or a grenade) */
	if (input->hook[off_index].out || vr_grip_taken(input, off_index))
		return;
	/* (it points at a weapon on the ground, off this one: that is what its
	grip is for, till it opens) */
	if (input->pull_closed[off_index] || (pressed && input->places && settings->pull_target[off_index] &&
		!vr_on_weapon(frame, settings, input->left_handed)))
	{
		return;
	}
	/* (a weapon drawn from its place comes first) */
	side = input->physical ? vr_at_holster(frame, settings, off) : -1;
	if (side >= 0 && settings->shoulder_full[side])
		return;
	if (pressed && input->hold_was && input->hold_again > 0.0f &&
		vr_distance(apart, input->hold_from) < VR_HOLD_NEAR && !(input->physical && settings->reload_gesture &&
		settings->can_reload[VR_ROLE_MAIN] &&
		!(settings->reload & VR_RELOAD_WHIPPED) && vr_at_magazine(frame, settings, off)))
	{
		input->hold = input->hold_was;
		return;
	}
	for (axis = 0; axis < 3; axis++)
	{
		float moving = input->hand_velocity[off_index][axis] - input->hand_velocity[main_index][axis];

		passing += moving * moving;
	}
	if (pressed || passing < VR_HOLD_PASSING * VR_HOLD_PASSING)
		input->hold = zone;
}

/* the hand holds the weapon that came to it, by its grip if that is held
(a weapon that came otherwise is held until its grip is pressed and let
go) */
static int vr_gripping(struct vr_input const *input, int hand)
{
	return (input->held[hand] & VR_BUTTON_GRIP) != 0;
}

/* a weapon the hand lets go of nearly still, at no shoulder, is held
VR_LET_GO_SECONDS more, and on if the hand closes again; over another weapon
on the ground VR_SWAP_SECONDS, the two exchanged if it closes again; and by a
hand not seen just now, at no shoulder where it was, until it is seen:
`released`, whether its grip lets go of it this frame */
static unsigned long vr_let_go(struct vr_input *input, struct vr_frame const *frame,
	struct vr_input_settings const *settings, int hand, int falls, unsigned long released, float seconds)
{
	float const *velocity = input->hand_velocity[hand];
	float square = velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2];

	if (!falls || (frame->hand[hand].buttons & VR_BUTTON_GRIP))
	{
		if (falls && input->let_go_wait[hand] > 0.0f && input->swap_open[hand] >= VR_SWAP_OPEN &&
			settings->swap_target[hand])
		{
			vr_swap(input, settings, hand);
		}
		input->let_go_wait[hand] = input->swap_open[hand] = 0.0f;
		return released;
	}
	if (frame->hand[hand].kept && (released || input->let_go_wait[hand] > 0.0f) &&
		vr_at_holster(frame, settings, &frame->hand[hand]) < 0)
	{
		input->let_go_wait[hand] = VR_LET_GO_SECONDS;
		input->swap_open[hand] = 0.0f;
		return 0;
	}
	if (input->let_go_wait[hand] > 0.0f)
	{
		input->let_go_wait[hand] -= seconds;
		if (input->swap_open[hand] > 0.0f)
		{
			input->swap_open[hand] += seconds;
			if (square >= VR_SWAP_STILL * VR_SWAP_STILL || !settings->swap_target[hand])
				input->let_go_wait[hand] = 0.0f;
		}
		if (input->let_go_wait[hand] > 0.0f)
			return 0;
		input->swap_open[hand] = 0.0f;
		return VR_BUTTON_GRIP;
	}
	if (released && vr_at_holster(frame, settings, &frame->hand[hand]) < 0)
	{
		if (input->places && settings->swap_target[hand] && square < VR_SWAP_STILL * VR_SWAP_STILL)
		{
			input->let_go_wait[hand] = VR_SWAP_SECONDS;
			input->swap_open[hand] = seconds;
			return 0;
		}
		if (square < VR_LET_GO_STILL * VR_LET_GO_STILL)
		{
			input->let_go_wait[hand] = VR_LET_GO_SECONDS;
			return 0;
		}
	}
	return released;
}

/* the weapon kept by its fore-end, the hand on its handle having opened
(input->fore: the main hand is the one that keeps it). The other takes its
handle again as it closes there, or as its finger pulls the trigger there, or,
the hand on the fore-end opening, by lying on it still (the thumb on its
controller): both then hold it, or it alone. TRUE when it does. A magazine, a
reload's step or a weapon of its own in that hand, and the hand on the
fore-end then holds the weapon by its handle */
static int vr_retakes(struct vr_input *input, struct vr_frame const *frame, struct vr_input_settings const *settings,
	unsigned long const pressed[VR_HAND_COUNT], unsigned long const released[VR_HAND_COUNT])
{
	int keeps = input->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT, takes = !keeps;
	struct vr_hand const *hand = &frame->hand[takes];
	int closed = (hand->buttons & VR_BUTTON_GRIP) != 0, let_go;

	if (!input->holding || input->off_holding || input->magazine || (settings->reload & VR_RELOAD_BEGUN) ||
		settings->weapon != input->fore_weapon)
	{
		input->fore = 0;
		return 0;
	}
	let_go = (settings->grip_toggle ? pressed[keeps] : released[keeps]) != 0;
	/* (nor a hand on a hook's rope, whose trigger draws it in) */
	if (!hand->tracked || !settings->handle_known || input->hook[takes].out ||
		vr_distance(hand->grip.position, settings->handle) >= VR_RETAKE_REACH ||
		!(pressed[takes] || (hand->buttons & ~input->held[takes] & VR_BUTTON_TRIGGER) ||
			(let_go && (closed || hand->thumb > 0.6f))))
	{
		return 0;
	}
	vr_swap_hands(input);
	input->passes++;
	input->fore = 0;
	input->gripped = closed;
	input->finger_weapon = !closed && (hand->buttons & VR_BUTTON_TRIGGER) ? settings->weapon : 0;
	input->finger_took = 1;
	input->supporting = !let_go;
	input->hold = let_go ? VR_HELD_ONE : VR_HELD_BOTH;
	input->hold_weapon = settings->weapon;
	return 1;
}

/* the hands as they hold (vr.hands "physical"): what this frame's grips
pressed and let go do (the main hand may change) */
static void vr_physical_hands(struct vr_input *input, struct vr_frame const *frame,
	struct vr_input_settings const *settings, float seconds)
{
	int main_index = input->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT, hand, side;
	int off_index = main_index == VR_HAND_LEFT ? VR_HAND_RIGHT : VR_HAND_LEFT;
	unsigned long pressed[VR_HAND_COUNT], released[VR_HAND_COUNT];

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		pressed[hand] = frame->hand[hand].buttons & ~input->held[hand] & VR_BUTTON_GRIP;
		released[hand] = input->held[hand] & ~frame->hand[hand].buttons & VR_BUTTON_GRIP;
	}
	if (input->fore && vr_retakes(input, frame, settings, pressed, released))
		return;
	/* (its grip on the weapon in hand does nothing else, nor a hook's) */
	if (input->hold != VR_HELD_ONE || input->supporting)
		pressed[off_index] = 0;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (input->hook[hand].out || vr_grip_taken(input, hand))
		{
			pressed[hand] = 0;
			input->grab_early[hand] = 0.0f;
		}
	}
	input->supporting = input->hold != VR_HELD_ONE;
	/* (closed on the handle before the weapon came to it, the other hand on
	the weapon since: held by its grip, so that opening it lets go) */
	if (input->supporting && input->holding && !settings->grip_toggle &&
		(frame->hand[main_index].buttons & VR_BUTTON_GRIP))
	{
		input->gripped = 1;
	}
	/* (a finger alone on it, and then it too off: that hand is open now) */
	if (input->finger_weapon && (!input->holding || settings->weapon != input->finger_weapon || settings->grip_toggle ||
		(frame->hand[main_index].buttons & VR_BUTTON_GRIP)))
	{
		input->finger_weapon = 0;
	}
	if (input->finger_weapon && !(frame->hand[main_index].buttons & VR_BUTTON_TRIGGER) &&
		!(input->finger_took && frame->hand[main_index].thumb > 0.6f))
	{
		input->finger_weapon = 0;
		input->gripped = 1;
		released[main_index] = VR_BUTTON_GRIP;
	}
	input->off_on_weapon = input->supporting || (input->holding && !input->off_holding && settings->weapon &&
		vr_on_weapon(frame, settings, input->left_handed));
	input->off_at_weapon = input->supporting || (input->holding && !input->off_holding &&
		vr_weapon_zone(frame, settings, input->left_handed) != VR_HELD_ONE);
	/* (over another weapon on the ground, a grip that closes takes that one:
	one that held its own by no grip, or a toggled one's press) */
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		int holds = hand == main_index ? input->holding && !input->supporting : input->off_holding;
		int gripped = hand == main_index ? input->gripped : input->off_gripped;

		if (!(frame->hand[hand].buttons & VR_BUTTON_GRIP))
			input->pull_closed[hand] = 0;
		if (!pressed[hand] || !holds || !input->places || !settings->swap_target[hand] ||
			(gripped && !settings->grip_toggle) || vr_at_holster(frame, settings, &frame->hand[hand]) >= 0)
		{
			continue;
		}
		vr_swap(input, settings, hand);
		*(hand == main_index ? &input->gripped : &input->off_gripped) = 1;
		pressed[hand] = 0;
	}
	/* (a toggled grip lets go by a press, which no slackening makes) */
	released[main_index] = vr_let_go(input, frame, settings, main_index, input->holding && input->gripped &&
		!input->supporting && settings->drop && !settings->grip_toggle, released[main_index], seconds);
	released[off_index] = vr_let_go(input, frame, settings, off_index, input->off_holding && input->off_gripped &&
		!settings->grip_toggle, released[off_index], seconds);
	/* (the other hand's weapon let go: kept at the shoulder it is let go at
	(the one kept there moving to the other) unless both keep one, else
	falling, thrown as the hand moved; the weapons in their places, held by
	its grip: exchanged at a shoulder that keeps one, the hand then holding
	that one, not by its grip) */
	if (input->off_holding && (input->off_gripped || !settings->places) &&
		(settings->grip_toggle ? pressed[off_index] : released[off_index]))
	{
		pressed[off_index] = 0;
		input->punch_calm = VR_PUNCH_CALM;
		side = vr_at_holster(frame, settings, &frame->hand[off_index]);
		if (settings->places && side >= 0 && settings->shoulder_full[side])
		{
			input->off_gripped = 0;
			input->off_exchange_side = side;
			input->off_exchanges++;
		}
		else
		{
			input->off_holding = input->off_gripped = 0;
			input->off_release_side = side >= 0 &&
				(settings->places || !(settings->shoulder_full[side] && settings->shoulder_full[!side])) ? side : -1;
			if (input->off_release_side < 0)
				memcpy(input->off_drop_velocity, input->hand_velocity[off_index], sizeof(input->off_drop_velocity));
			input->off_releases++;
		}
	}
	/* (the weapon let go: to the other hand holding it too, to the shoulder
	it is let go at, else falling by a VR server's rules, or back to its own) */
	if (input->holding && input->gripped && (settings->grip_toggle ? pressed[main_index] : released[main_index]))
	{
		pressed[main_index] = 0;
		/* (the other hand keeps it: by its fore-end where that hand is on it,
		else by its handle, as one hand holds it. A finger still pulling the
		trigger holds it: that hand is not open) */
		if (input->supporting)
		{
			int fore = input->hold == VR_HELD_BOTH && vr_weapon_long(settings);

			if (!settings->grip_toggle && (frame->hand[main_index].buttons & VR_BUTTON_TRIGGER))
			{
				input->gripped = 0;
				input->finger_weapon = settings->weapon;
				input->finger_took = 0;
				return;
			}
			vr_swap_hands(input);
			input->passes++;
			input->passed = 1;
			input->supporting = 0;
			input->fore = fore;
			input->fore_weapon = settings->weapon;
			return;
		}
		side = vr_at_holster(frame, settings, &frame->hand[main_index]);
		if (settings->places && side >= 0 && settings->shoulder_full[side])
		{
			/* (exchanged for the shoulder's, which the hand then holds, not
			by its grip) */
			vr_shoulder(input, VR_SHOULDER_EXCHANGE, side);
			input->gripped = 0;
			return;
		}
		if ((side < 0 || (!settings->places && settings->dual && settings->shoulder_full[side] &&
			settings->shoulder_full[!side])) && settings->drop)
		{
			memcpy(input->drop_velocity, input->hand_velocity[main_index], sizeof(input->drop_velocity));
			vr_shoulder(input, VR_SHOULDER_DROP, -1);
		}
		else
		{
			vr_shoulder(input, VR_SHOULDER_PUT, side);
		}
		input->holding = input->gripped = 0;
		/* (the other hand's weapon then the weapon in hand: the hands swap) */
		if (input->off_holding)
		{
			input->off_holding = 0;
			input->off_transfers++;
			vr_swap_hands(input);
			input->holding = 1;
			input->gripped = settings->places ? input->off_gripped : 1;
			input->off_gripped = 0;
		}
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hand const *state = &frame->hand[hand];

		/* (a grip closed on nothing a moment before a weapon came under it) */
		if (input->grab_early[hand] > 0.0f)
		{
			input->grab_early[hand] -= seconds;
			if (pressed[hand] || !(state->buttons & VR_BUTTON_GRIP) || !input->places ||
				(hand == main_index ? input->holding : input->off_holding || input->supporting))
			{
				input->grab_early[hand] = 0.0f;
			}
			else if (state->tracked && (settings->grab_reach[hand] || settings->pull_target[hand]))
			{
				input->grab_early[hand] = 0.0f;
				if (settings->grab_reach[hand])
					vr_grab(input, hand);
				else
					vr_pull_arm(input, frame, hand);
			}
		}
		if (!pressed[hand] || !state->tracked)
			continue;
		/* (the weapon's hand takes hold of it; the other draws, taps or takes
		before it holds the weapon too) */
		if (input->holding && hand == main_index)
		{
			input->gripped = 1;
			continue;
		}
		/* (the other hand's weapon taken hold of by its grip) */
		if (input->off_holding && hand == off_index)
		{
			input->off_gripped = 1;
			continue;
		}
		/* (an empty hand on a vehicle's wheel or seat, which may be at the
		player's hip: that comes first) */
		if (vr_boards(input, frame, settings, hand))
		{
			vr_board(input, settings, hand);
			continue;
		}
		/* (crouched, a hip is by the ground: the weapon in reach there, which
		the player sees marked, comes first) */
		side = settings->hip_holsters && settings->grab_reach[hand] ? -1 : vr_at_holster(frame, settings, state);
		/* (by a VR server's rules the other hand, drawing while the main one
		holds a weapon, holds the shoulder's weapon itself) */
		if (side >= 0 && settings->shoulder_full[side] && settings->dual && input->holding && hand != main_index &&
			!input->off_holding)
		{
			input->off_holding = input->off_gripped = 1;
			input->off_side = side;
			input->punch_calm = VR_PUNCH_CALM;
			return;
		}
		if (side >= 0 && settings->shoulder_full[side])
		{
			vr_shoulder(input, VR_SHOULDER_DRAW, side);
			input->shoulder_hand = hand;
			if (hand != main_index)
				vr_swap_hands(input);
			input->holding = input->gripped = 1;
			return;
		}
		if (vr_at_head(frame, state))
			vr_head_tapped(input);
		else if (settings->grab_reach[hand])
			vr_grab(input, hand);
		else if (settings->places && settings->pull_target[hand])
			vr_pull_arm(input, frame, hand);
		else if (settings->places)
			input->grab_early[hand] = VR_GRAB_EARLY;
	}
}

/* the hand's grip takes the weapon within its reach: the weapons in their
places, asked for, for that hand (vr_view.c); else the action held (to
VR_GRAB_SECONDS), and the weapon that comes goes to the hand
(vr_input_weapon_taken) */
static void vr_grab(struct vr_input *input, int hand)
{
	if (input->places)
	{
		input->grab_requests++;
		input->grab_request_hand = hand;
		input->grab_request_pulled = 0;
		return;
	}
	input->grabbing[hand] = 1;
	input->grab_seconds[hand] = 0.0f;
	input->grab_hand = hand;
	input->grab_pending = VR_GRAB_SECONDS + 0.5f;
}

/* the weapon under a hand that holds one asked for in its stead (vr_view.c) */
static void vr_swap(struct vr_input *input, struct vr_input_settings const *settings, int hand)
{
	input->grab_requests++;
	input->grab_request_hand = hand;
	input->grab_request_pulled = !settings->grab_reach[hand];
	input->punch_calm = VR_PUNCH_CALM;
}

/* the hand's grip, pressed now, is on a vehicle's controls or seat: not at
the helmet, whose lamp it is, nor by the weapon that the other hand holds,
which it supports */
static int vr_boards(struct vr_input const *input, struct vr_frame const *frame,
	struct vr_input_settings const *settings, int hand)
{
	return (settings->board_reach[hand] || settings->board_hold[hand]) && !vr_at_head(frame, &frame->hand[hand]) &&
		!((hand == VR_HAND_LEFT) != (input->left_handed != 0) && (!input->physical || input->holding) &&
			vr_weapon_zone(frame, settings, input->left_handed) != VR_HELD_ONE);
}

/* it gets in: the action held while the grip is, until the player sits (to
VR_GRAB_SECONDS) */
static void vr_board(struct vr_input *input, struct vr_input_settings const *settings, int hand)
{
	/* (a vehicle that a foe drives is no action's: vr_board.c has the grip) */
	if (settings->board_hold[hand])
		return;
	input->grabbing[hand] = 1;
	input->grab_seconds[hand] = 0.0f;
	input->boarding[hand] = 1;
}

/* the hand's pointing's pitch (radians, up positive) */
static float vr_pitch(struct vr_hand const *hand)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	float forward[3];

	vr_rotate(hand->aim.orientation, local_forward, forward);
	return asinf(forward[1] > 1.0f ? 1.0f : forward[1] < -1.0f ? -1.0f : forward[1]);
}

/* the hand's grip pressed pointing at a weapon further off than its reach
(the settings' pull_target): the pull armed */
static void vr_pull_arm(struct vr_input *input, struct vr_frame const *frame, int hand)
{
	input->pull_armed[hand] = input->pull_closed[hand] = 1;
	input->pull_seconds[hand] = 0.0f;
	input->pull_start[hand] = input->pull_distance[hand] =
		vr_distance(frame->hand[hand].grip.position, frame->head.position);
	input->pull_speed[hand] = 0.0f;
	input->pull_pitch[hand] = vr_pitch(&frame->hand[hand]);
	input->pull_turn[hand] = 0.0f;
}

/* a speed of the pull's smoothed by `blend`, this frame's no more than `most` */
static float vr_pull_smooth(float speed, float now, float most, float blend)
{
	return speed + ((now > most ? most : now) - speed) * blend;
}

/* an armed pull, the grip held (or a toggle's, however it is), within
VR_PULL_SECONDS: the hand flicked toward the head (nearer to it, so a step
back with the whole body is none: VR_PULL_SPEED, having come VR_PULL_LEAST)
or its wrist turned up fast (VR_PULL_TURN): the weapon it points at asked
for, pulled. Its grip let go, no weapon pointed at any more, the hand where
its grip holds the weapon in the other, the menus up or the weapons out of
their places: disarmed. A hand lost to the tracking meanwhile only waits */
static void vr_pulls(struct vr_input *input, struct vr_frame const *frame, struct vr_input_settings const *settings,
	int menus, float seconds)
{
	int off_index = input->left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT, hand;
	float blend = seconds < VR_DROP_SMOOTH ? seconds / VR_DROP_SMOOTH : 1.0f;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hand const *state = &frame->hand[hand];
		float distance, pitch;

		/* (a closed hand with a foe at arm's length is a fist) */
		if (settings->touching[hand] == VR_TOUCH_FOE)
			input->pull_armed[hand] = input->pull_closed[hand] = 0;
		if (!input->pull_armed[hand])
			continue;
		input->punch_calm = VR_PUNCH_CALM;
		input->pull_seconds[hand] += seconds;
		if (menus || !input->places || !settings->pull_target[hand] || (input->off_on_weapon && hand == off_index) ||
			(!settings->grip_toggle && !(state->buttons & VR_BUTTON_GRIP)) ||
			input->pull_seconds[hand] > VR_PULL_SECONDS)
		{
			input->pull_armed[hand] = 0;
			/* (brought to the weapon in hand: its grip may hold that) */
			if (input->off_on_weapon && hand == off_index)
				input->pull_closed[hand] = 0;
			continue;
		}
		if (!state->tracked || state->kept)
			continue;
		distance = vr_distance(state->grip.position, frame->head.position);
		pitch = vr_pitch(state);
		input->pull_speed[hand] = vr_pull_smooth(input->pull_speed[hand],
			(input->pull_distance[hand] - distance) / seconds, 2.0f * VR_PULL_SPEED, blend);
		input->pull_turn[hand] = vr_pull_smooth(input->pull_turn[hand],
			(pitch - input->pull_pitch[hand]) / seconds, 2.0f * VR_PULL_TURN, blend);
		input->pull_distance[hand] = distance;
		input->pull_pitch[hand] = pitch;
		if ((input->pull_speed[hand] >= VR_PULL_SPEED && input->pull_start[hand] - distance >= VR_PULL_LEAST) ||
			input->pull_turn[hand] >= VR_PULL_TURN)
		{
			input->pull_armed[hand] = 0;
			input->grab_requests++;
			input->grab_request_hand = hand;
			input->grab_request_pulled = 1;
		}
	}
}

/* the reload in the weapon's own hand (the head of this file): a whip, each
hand's its own weapon's */
static void vr_reload_whips(struct vr_input *input, struct vr_frame const *frame,
	struct vr_input_settings const *settings, float seconds)
{
	static float const still[3] = { 0.0f, 0.0f, 0.0f };
	int main_index = input->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT, hand;
	int held = (input->holding != 0) | (input->off_holding ? 2 : 0);
	int walks = vr_whip_arms_swing(&input->whip_against, input->hand_moving[VR_HAND_LEFT][1],
		input->hand_moving[VR_HAND_RIGHT][1], seconds);

	if (input->whip_calm > 0.0f)
		input->whip_calm -= seconds;
	if ((held != input->whip_held || settings->weapon != input->whip_weapon) && input->whip_calm < VR_WHIP_TAKEN)
		input->whip_calm = VR_WHIP_TAKEN;
	if (input->strikes != input->whip_strikes)
		input->whip_calm = VR_WHIP_STRUCK;
	input->whip_held = held;
	input->whip_weapon = settings->weapon;
	input->whip_strikes = input->strikes;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hand const *state = &frame->hand[hand];
		int role = hand == main_index ? VR_ROLE_MAIN : VR_ROLE_OFF, pumps;

		if (!state->tracked || state->kept)
		{
			vr_whip_lost(&input->whip[hand]);
			continue;
		}
		if (!vr_whip_update(&input->whip[hand], state->aim.orientation,
			vr_distance(input->hand_moving[hand], still) * seconds, settings->can_reload[role] == VR_RELOAD_EMPTY ||
			(role == VR_ROLE_MAIN && (settings->reload & VR_RELOAD_PUMP)), seconds))
		{
			continue;
		}
		/* (a pump is worked by it, whatever is in the weapon) */
		pumps = role == VR_ROLE_MAIN && (settings->reload & VR_RELOAD_PUMP);
		if (pumps && input->holding && !input->fore && !input->run.running && !walks && !(input->whip_calm > 0.0f))
		{
			input->whips[hand]++;
			continue;
		}
		/* (with one weapon, only one that has no magazine for the other hand
		to bring) */
		if (!settings->reload_gesture || !settings->can_reload[role] || !input->holding || input->fore ||
			!(input->off_holding || (role == VR_ROLE_MAIN && (settings->reload & VR_RELOAD_WHIPPED))) ||
			input->reload_seconds[role] > 0.0f || input->run.running || walks || (state->buttons & VR_BUTTON_TRIGGER) ||
			input->whip_calm > 0.0f || input->melee_wait > 0.0f || input->punch_calm > 0.0f)
		{
			continue;
		}
		input->reload_seconds[role] = VR_RELOAD_SECONDS;
		input->whips[hand]++;
	}
}

/* once a frame on foot: the head's standing height */
static void vr_standing(struct vr_input *input, struct vr_frame const *frame, float seconds)
{
	float height = frame->head.position[1], over;

	if (!input->standing_valid || input->recentres != frame->recentres)
	{
		input->standing = height;
		input->standing_valid = 1;
		input->recentres = frame->recentres;
		memset(&input->crouch, 0, sizeof(input->crouch));
		input->risen_seconds = 0.0f;
		memset(&input->jump, 0, sizeof(input->jump));
	}
	over = height - input->standing;
	if (!(over > 0.0f) || !(fabs(height - input->risen) < VR_STANDING_STILL))
	{
		input->risen = height;
		input->risen_seconds = 0.0f;
	}
	else
	{
		input->risen_seconds += seconds;
		if (over > VR_STANDING_UP && input->risen_seconds > VR_STANDING_UP_SECONDS)
			input->standing = height;
		else if (input->risen_seconds > VR_STANDING_SECONDS)
			input->standing += over < VR_STANDING_EASE * seconds ? over : VR_STANDING_EASE * seconds;
	}
}

/* once a frame: the player jumps, on foot */
static void vr_jumping(struct vr_input *input, struct vr_frame const *frame, struct vr_input_settings const *settings,
	float seconds)
{
	if (!settings->on_foot)
	{
		input->jump_seconds = 0.0f;
		memset(&input->jump, 0, sizeof(input->jump));
	}
	else if (vr_jump_update(&input->jump, vr_jump_height(frame->head.position, frame->head.orientation) - input->standing,
		input->run.running, seconds) && settings->jump_gesture)
	{
		input->jump_seconds = VR_JUMP_PRESS;
		input->jumps++;
	}
}

/* the hand holds nothing and is at nothing that a grip takes: closed, it is
a fist, or the hook's */
static int vr_hand_free(struct vr_input const *input, struct vr_frame const *frame, struct vr_input_settings const *settings,
	int hand)
{
	int weapon = (hand == VR_HAND_LEFT) == (input->left_handed != 0);

	return settings->on_foot && frame->hand[hand].tracked && !input->grenade_held[hand] &&
		!vr_grip_taken(input, hand) && !input->pull_closed[hand] && !input->grabbing[hand] &&
		!(weapon ? input->holding || !input->physical : input->off_holding || input->hold != VR_HELD_ONE ||
			input->supporting || input->magazine || input->handover || input->talk_at_helmet ||
			(settings->reload & VR_RELOAD_NEAR)) &&
		!vr_at_head(frame, &frame->hand[hand]);
}

/* once a frame: a closed fist's punches (settings->fists), in the stead of
the slap that the game's melee is. A foe within its reach takes a softer one
than what else it may hit: arms that swing as the player walks hit no friend,
nor, as they run, a foe at less than a blow. A hand at a seat or a weapon that
its grip takes hits a foe alone */
static void vr_fists(struct vr_input *input, struct vr_frame const *frame, struct vr_input_settings const *settings,
	float seconds)
{
	static float const still[3] = { 0.0f, 0.0f, 0.0f };
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_fist *fist = &input->fist[hand];
		float const *moving = input->hand_moving[hand];
		int foe = settings->touching[hand] == VR_TOUCH_FOE;

		if (!vr_fist_update(fist, settings->fists && (frame->hand[hand].buttons & VR_BUTTON_GRIP) != 0 &&
			vr_hand_free(input, frame, settings, hand), moving,
			vr_drawn_back(input, frame, hand, 0.0f, moving, vr_distance(moving, still)),
			!settings->board_pull[hand] && (foe || (settings->touching[hand] && !input->run.running && !settings->board_reach[hand] &&
				!settings->grab_reach[hand])),
			!foe || input->run.running ? VR_FIST_LEAST_ELSE : VR_FIST_LEAST, seconds))
		{
			if (fist->closed > 0.0f)
				input->swing[hand] = input->swing_own[hand] = 0.0f;
			continue;
		}
		input->swing[hand] = input->swing_own[hand] = 0.0f;
		memcpy(input->punch[hand], fist->peak, sizeof(input->punch[hand]));
		input->punches[hand]++;
		/* (a claw that the clenching hand shot is not what it meant) */
		input->hook[hand].out = 0;
	}
}

/* once a frame: a hand closed on nothing, its trigger the grappling hook's
(vr_hook_hand.c). All else that a grip takes comes first: the weapon, by any
part of it, one on the ground or in its place, a vehicle, a magazine, the
helmet; and a grenade in the hand */
static void vr_hooking(struct vr_input *input, struct vr_frame const *frame, struct vr_input_settings const *settings,
	int hand, unsigned char bindings[VR_CONTROL_COUNT], unsigned char gestures[VR_CONTROL_COUNT], float seconds)
{
	struct vr_hand const *state = &frame->hand[hand];
	struct vr_hook_hand *hook = &input->hook[hand];
	unsigned long was = input->held[hand], shots = hook->shots;
	int free, trigger = (state->buttons & VR_BUTTON_TRIGGER) != 0;

	/* (how often it was fired stays: the game has seen so many, and would
	take another count for a shot) */
	if (!settings->hook || !settings->gestures || !settings->walking || settings->handles)
	{
		memset(hook, 0, sizeof(*hook));
		hook->shots = shots;
		input->hook_pulled &= ~(1 << hand);
		return;
	}
	/* (the weapon's hand not seen for a moment, on_foot is not known: no new
	hook, and the one that is out stays) */
	free = vr_hand_free(input, frame, settings, hand);
	vr_hook_hand_update(hook, (state->buttons & VR_BUTTON_GRIP) != 0, (was & VR_BUTTON_GRIP) != 0,
		/* (a foe at arm's length is punched, not hooked, and so is the vehicle
		of one) */
		trigger, (was & VR_BUTTON_TRIGGER) != 0 || (settings->fists && (settings->touching[hand] == VR_TOUCH_FOE ||
			settings->board_hold[hand])), free,
		settings->grip_toggle,
		input->hook_ended[hand], seconds);
	{
		static float const local_forward[3] = { 0.0f, 0.0f, -1.0f }, still[3] = { 0.0f, 0.0f, 0.0f };
		float looks[3], points[3];

		vr_rotate(frame->head.orientation, local_forward, looks);
		vr_rotate(state->aim.orientation, local_forward, points);
		vr_hook_hand_mark(hook, looks[0] * points[0] + looks[1] * points[1] + looks[2] * points[2],
			vr_distance(input->hand_velocity[hand], still), input->run.running || input->punch_calm > 0.0f ||
			input->fist[hand].wait > 0.0f || input->fist[!hand].wait > 0.0f || ((frame->hand[!hand].buttons & VR_BUTTON_GRIP) &&
			!input->hook[!hand].out && vr_hand_free(input, frame, settings, !hand)), seconds);
	}
	/* (nor is the pull that drew it in the shot of the weapon it brought, or
	a grenade's, until it is let go) */
	if (!(state->buttons & VR_BUTTON_TRIGGER))
		input->hook_pulled &= ~(1 << hand);
	else if (hook->out)
		input->hook_pulled |= 1 << hand;
	if (hook->ready || hook->out || (input->hook_pulled & (1 << hand)))
		bindings[VR_CONTROL_TRIGGER] = gestures[VR_CONTROL_TRIGGER] = VR_BIND_NONE;
}

/* once a frame: the arms swing for a run (vr_run.c) */
static void vr_running(struct vr_input *input, struct vr_frame const *frame, struct vr_input_settings const *settings,
	int main_index, int off_index, float const stick[2], float seconds)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	struct vr_hand const *main_hand = &frame->hand[main_index], *off_hand = &frame->hand[off_index];
	float forward[3], blend = seconds < VR_RUN_FACING ? seconds / VR_RUN_FACING : 1.0f, place[3], length, swing = 0.0f;
	int way = VR_RUN_NONE, axis;

	vr_rotate(frame->head.orientation, local_forward, forward);
	if (!input->run_ahead[0] && !input->run_ahead[1])
		blend = 1.0f;
	input->run_ahead[0] += (forward[0] - input->run_ahead[0]) * blend;
	input->run_ahead[1] += (forward[2] - input->run_ahead[1]) * blend;
	length = sqrtf(input->run_ahead[0] * input->run_ahead[0] + input->run_ahead[1] * input->run_ahead[1]);
	/* (a hand that fires, holds a grenade, hangs by the hook or works on the
	weapon is no runner's, nor is one not seen. A trigger that fires nothing, a
	fist's or a sword's, hinders no run) */
	if (settings->run_gesture && settings->on_foot && length > 0.1f && !input->crouch.crouched && !input->crouch_on &&
		!input->grenade_held[main_index] && !input->grenade_held[off_index] && !input->magazine &&
		!(settings->reload & VR_RELOAD_BEGUN) && !input->hook[main_index].out && !input->hook[off_index].out &&
		!((main_hand->buttons & VR_BUTTON_TRIGGER) && !settings->blade[main_index] && (input->holding || !input->physical)) &&
		!((off_hand->buttons & VR_BUTTON_TRIGGER) && !settings->blade[off_index] &&
			(input->off_holding || input->supporting || !input->physical)) && off_hand->tracked && !off_hand->guessed)
	{
		way = !input->supporting ? VR_RUN_ONE : main_hand->tracked && !main_hand->guessed ? VR_RUN_BOTH : VR_RUN_NONE;
		for (axis = 0; axis < 3; axis++)
		{
			place[axis] = (way == VR_RUN_BOTH ? 0.5f * (off_hand->grip.position[axis] + main_hand->grip.position[axis]) :
				off_hand->grip.position[axis]) - frame->head.position[axis];
		}
		swing = way == VR_RUN_BOTH ?
			(place[2] * input->run_ahead[0] - place[0] * input->run_ahead[1]) / length :
			place[1] + VR_RUN_FORE * (place[0] * input->run_ahead[0] + place[2] * input->run_ahead[1]) / length;
	}
	vr_run_update(&input->run, way, swing, stick, seconds);
}

void vr_input_update(struct vr_input *input, struct vr_frame const *frame, struct vr_input_settings const *settings,
	int menus, float seconds, struct vr_pad *pad)
{
	int main_index, off_index, menu_held, hand, move_index, turn_index, layout_index;
	struct vr_hand const *main_hand, *off_hand;
	unsigned long off_pressed, main_pressed;
	unsigned char bindings[VR_ROLE_COUNT][VR_CONTROL_COUNT], gesture_bindings[VR_ROLE_COUNT][VR_CONTROL_COUNT];
	unsigned char hand_bindings[VR_HAND_COUNT][VR_CONTROL_COUNT], hand_gestures[VR_HAND_COUNT][VR_CONTROL_COUNT];
	int role, control, throw_gesture, both_hands;

	/* (the setting's hand, from when it changes; until then the hands may
	have swapped) */
	if (!input->left_handed_valid || input->setting_left_handed != settings->left_handed)
	{
		input->left_handed = settings->left_handed != 0;
		input->setting_left_handed = settings->left_handed;
		input->left_handed_valid = 1;
	}
	/* the runtime's own menu or another program has the controllers (the
	session not focused): their buttons read as none, which is no letting go.
	Nothing is pressed and the hands hold what they held; the buttons are
	taken as they are when the focus comes back, pressed or not, without a
	press or a release */
	if (!frame->focused)
	{
		memset(pad, 0, sizeof(*pad));
		input->turn = 0.0f;
		input->talking = 0;
		input->reload[VR_ROLE_MAIN] = input->reload[VR_ROLE_OFF] = 0;
		input->unfocused = 1;
		return;
	}
	if (input->unfocused)
	{
		input->held[VR_HAND_LEFT] = frame->hand[VR_HAND_LEFT].buttons;
		input->held[VR_HAND_RIGHT] = frame->hand[VR_HAND_RIGHT].buttons;
		input->hand_place_valid[VR_HAND_LEFT] = input->hand_place_valid[VR_HAND_RIGHT] = 0;
		/* (the headset may have been taken off, held high, and put on by a
		player who sits now) */
		input->standing_valid = 0;
		input->unfocused = 0;
	}
	if (settings->on_foot)
		vr_standing(input, frame, seconds);
	else
		input->standing_valid = 0;
	/* (a fist that takes a foe's vehicle is still closed in its seat) */
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (!(frame->hand[hand].buttons & VR_BUTTON_TRIGGER))
			input->seat_closed &= ~(1 << hand);
		else if (settings->seated && input->walked && (input->held[hand] & VR_BUTTON_TRIGGER))
			input->seat_closed |= 1 << hand;
	}
	if (settings->seated)
		input->walked = 0;
	else if (settings->walking)
		input->walked = 1;
	/* (in a seat, dead or in the menus before play, the hands hold as the
	game's; back on foot, the weapon is held, not by its grip) */
	if (!settings->on_foot)
		input->punch_calm = VR_PUNCH_CALM;
	input->physical = settings->physical && settings->gestures && settings->on_foot;
	input->places = input->physical && settings->places;
	if (!input->physical)
	{
		hand = input->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT;
		/* (the weapon's hand not seen for a moment, on_foot is not known: what
		the hands hold they hold still, by a grip that opens meanwhile no more) */
		input->main_unseen = !frame->hand[hand].tracked ? VR_UNSEEN_UPDATES : input->main_unseen > 0 ? input->main_unseen - 1 : 0;
		if (settings->physical && settings->gestures && settings->walking && !settings->handles && input->main_unseen)
		{
			input->gripped = input->gripped && (settings->grip_toggle || (frame->hand[hand].buttons & VR_BUTTON_GRIP));
			input->off_gripped = input->off_gripped &&
				(settings->grip_toggle || (frame->hand[!hand].buttons & VR_BUTTON_GRIP));
		}
		else
		{
			input->holding = settings->physical && settings->gestures;
			input->gripped = input->off_holding = input->off_gripped = 0;
			input->fore = 0;
		}
		input->supporting = input->off_at_weapon = 0;
		input->off_on_weapon = 0;
	}
	else
	{
		input->main_unseen = 0;
	}
	input->stick_moving = 0;
	/* (recentred: the hands' places before are in another space, no motion) */
	if (input->places_recentres != frame->recentres)
	{
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
			input->hand_place_valid[hand] = input->throw_from_valid[hand] = 0;
		vr_whip_lost(&input->whip[VR_HAND_LEFT]);
		vr_whip_lost(&input->whip[VR_HAND_RIGHT]);
		input->move_yaw_valid = 0;
		input->path_valid = 0;
		input->places_recentres = frame->recentres;
	}
	vr_hand_velocities(input, frame, menus ? 0.0f : seconds);
	if (!menus)
		vr_helmet_grips(input, frame, settings, seconds);
	vr_grenade_grips(input, frame, settings, menus, seconds);
	vr_two_hands(input, frame, settings, menus, seconds);
	if (input->physical && !menus)
	{
		vr_physical_hands(input, frame, settings, seconds);
		vr_magazine(input, frame, settings, seconds);
		/* (nor does a hand bringing a magazine from the hip punch, or one at
		work on the weapon) */
		if (input->magazine || (settings->reload & VR_RELOAD_BEGUN))
			input->punch_calm = VR_PUNCH_CALM;
		vr_reload_whips(input, frame, settings, seconds);
	}
	else
	{
		input->magazine = 0;
		vr_whip_lost(&input->whip[VR_HAND_LEFT]);
		vr_whip_lost(&input->whip[VR_HAND_RIGHT]);
	}
	vr_pulls(input, frame, settings, menus, seconds);
	if (!settings->dual)
		input->off_holding = 0;
	input->off_trigger = input->off_holding && !menus ?
		frame->hand[input->left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT].trigger : 0.0f;
	main_index = input->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT;
	off_index = main_index == VR_HAND_LEFT ? VR_HAND_RIGHT : VR_HAND_LEFT;
	main_hand = &frame->hand[main_index];
	off_hand = &frame->hand[off_index];
	/* (the buttons stay on their controllers, the setting's: the weapon
	passing to the other hand takes its trigger and grip along, not the
	sticks nor the face buttons) */
	layout_index = settings->left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT;
	move_index = vr_move_index(settings);
	turn_index = !move_index;
	off_pressed = off_hand->buttons & ~input->held[off_index];
	main_pressed = main_hand->buttons & ~input->held[main_index];
	memset(pad, 0, sizeof(*pad));
	input->moved_turn_valid = 0;
	input->turn = 0.0f;
	input->talking = 0;
	input->reload[VR_ROLE_MAIN] = input->reload[VR_ROLE_OFF] = 0;
	input->acting = 0;
	if (!(seconds > 0.0f && seconds < 1.0f))
		seconds = 0.0f;
	if (input->melee_wait > 0.0f)
		input->melee_wait -= seconds;
	if (input->punch_calm > 0.0f)
		input->punch_calm -= seconds;
	if (input->grab_pending > 0.0f)
		input->grab_pending -= seconds;

	/* the menu button: Start for a short press, Back held after a long one */
	menu_held = ((main_hand->buttons | off_hand->buttons) & VR_BUTTON_MENU) != 0;
	if (menu_held)
	{
		input->menu_seconds += seconds;
		if (input->menu_seconds >= VR_MENU_LONG_SECONDS)
			input->menu_long = 1;
	}
	else
	{
		if (input->menu_seconds > 0.0f && !input->menu_long)
			input->start_seconds = VR_PRESS_SECONDS;
		input->menu_seconds = 0.0f;
		input->menu_long = 0;
	}
	if (input->start_seconds > 0.0f)
	{
		pad->buttons |= VR_PAD_START;
		input->start_seconds -= seconds;
	}
	if (menu_held && input->menu_long)
		pad->buttons |= VR_PAD_BACK;

	if (menus)
	{
		/* (the main hand points as a menu opens; another hand's trigger
		makes it the pointer, without a click) */
		if (!input->menus)
		{
			input->pointer_hand = main_index;
			input->clicks = 0;
		}
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			struct vr_hand const *state = &frame->hand[hand];
			unsigned long pressed = state->buttons & ~input->held[hand];

			vr_press(pad, VR_PAD_A, (state->buttons & VR_BUTTON_LOWER) != 0);
			vr_press(pad, VR_PAD_B, (state->buttons & VR_BUTTON_UPPER) != 0);
			vr_merge_stick(&pad->thumb[0], state->stick);
			if (pressed & VR_BUTTON_TRIGGER)
			{
				if (hand == input->pointer_hand)
					input->clicks++;
				else
					input->pointer_hand = hand;
			}
		}
		input->snapped = 0;
		input->melee_seconds = input->tap_seconds = input->light_seconds = input->throw_seconds = 0.0f;
		input->act_seconds = 0.0f;
		input->reload_seconds[VR_ROLE_MAIN] = input->reload_seconds[VR_ROLE_OFF] = 0.0f;
		input->room_walking = 0;
		input->grabbing[VR_HAND_LEFT] = input->grabbing[VR_HAND_RIGHT] = 0;
		input->talk_at_helmet = 0;
		/* (the hands' speeds start again after the menus, from where the
		hands are then: vr_hand_velocities) */
		vr_grenades_kept(input);
		input->punch_calm = 0.0f;
		input->swing[VR_HAND_LEFT] = input->swing[VR_HAND_RIGHT] = 0.0f;
		input->swing_own[VR_HAND_LEFT] = input->swing_own[VR_HAND_RIGHT] = 0.0f;
	}
	else
	{
		/* (the main grip pressed at a shoulder puts the weapon away there or
		draws the one there, vr_view.c; by a weapon on the ground, takes it;
		held on, it strikes nothing) */
		if ((main_pressed & VR_BUTTON_GRIP) && settings->gestures && !input->physical && !settings->handles)
		{
			int side = settings->hip_holsters && settings->grab_reach[main_index] ? -1 :
				vr_at_holster(frame, settings, main_hand);

			if (vr_boards(input, frame, settings, main_index))
			{
				vr_board(input, settings, main_index);
			}
			else if (side >= 0)
			{
				input->holster = 1;
				vr_shoulder(input, VR_SHOULDER_PRESS, side);
			}
			else if (settings->grab_reach[main_index])
			{
				vr_grab(input, main_index);
			}
		}
		if (!(main_hand->buttons & VR_BUTTON_GRIP))
			input->holster = 0;
		/* (a grenade thrown with the arm: its buttons held press nothing,
		the throw presses it; not in a seat, where the button is the seat's
		secondary trigger, held as a pad's; bare hands neither fire nor
		zoom) */
		throw_gesture = settings->throw_gesture && !settings->seated;
		both_hands = input->physical ? input->supporting : settings->gestures && settings->on_foot &&
			!settings->bare_hands && input->hold != VR_HELD_ONE;
		memcpy(bindings, settings->bindings, sizeof(bindings));
		/* (the hands as they hold: a trigger fires in the hand that holds the
		weapon, holds a grenade in an empty one, throws one where the weapon
		points in one that holds the weapon too) */
		if (input->physical)
		{
			for (role = 0; role < VR_ROLE_COUNT; role++)
			{
				int action = bindings[role][VR_CONTROL_TRIGGER];

				if (action != VR_BIND_FIRE && action != VR_BIND_THROW_GRENADE)
					continue;
				if (role == VR_ROLE_MAIN)
					action = input->holding ? VR_BIND_FIRE : VR_BIND_THROW_GRENADE;
				else
					action = input->off_holding ? VR_BIND_NONE : VR_BIND_THROW_GRENADE;
				bindings[role][VR_CONTROL_TRIGGER] = (unsigned char)action;
			}
		}
		/* (a hand on a wheel: a finger on the trigger is a foot on a pedal) */
		if (settings->wheel & (1 << main_index))
			bindings[VR_ROLE_MAIN][VR_CONTROL_TRIGGER] = VR_BIND_NONE;
		if (settings->wheel & (1 << !main_index))
			bindings[VR_ROLE_OFF][VR_CONTROL_TRIGGER] = VR_BIND_NONE;
		memcpy(gesture_bindings, bindings, sizeof(bindings));
		for (role = 0; role < VR_ROLE_COUNT; role++)
		{
			for (control = 0; control < VR_CONTROL_COUNT; control++)
			{
				int action = bindings[role][control];

				if ((throw_gesture && action == VR_BIND_THROW_GRENADE) ||
					((settings->bare_hands || (input->physical && !input->holding)) &&
						(action == VR_BIND_FIRE || action == VR_BIND_ZOOM)))
				{
					bindings[role][control] = VR_BIND_NONE;
				}
			}
		}
		/* (a stick's trigger is its guns', either hand's, and a handle's) */
		if ((settings->sticks | settings->turret) & (1 << main_index))
			bindings[VR_ROLE_MAIN][VR_CONTROL_TRIGGER] = VR_BIND_FIRE;
		if ((settings->sticks | settings->turret) & (1 << !main_index))
			bindings[VR_ROLE_OFF][VR_CONTROL_TRIGGER] = VR_BIND_FIRE;
		/* (one closed since before the seat fires nothing of the seat's) */
		if (settings->seated && (input->seat_closed & (1 << main_index)))
			bindings[VR_ROLE_MAIN][VR_CONTROL_TRIGGER] = VR_BIND_NONE;
		if (settings->seated && (input->seat_closed & (1 << !main_index)))
			bindings[VR_ROLE_OFF][VR_CONTROL_TRIGGER] = VR_BIND_NONE;
		/* (each controller's face buttons its role's, the setting's; a
		stick's click the stick's; the trigger and the grip the role's of the
		weapon's hand or the other's) */
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			int layout = hand == layout_index ? VR_ROLE_MAIN : VR_ROLE_OFF;
			int stick = hand == turn_index ? VR_ROLE_MAIN : VR_ROLE_OFF;
			int weapon = hand == main_index ? VR_ROLE_MAIN : VR_ROLE_OFF;

			memcpy(hand_bindings[hand], bindings[layout], sizeof(hand_bindings[hand]));
			memcpy(hand_gestures[hand], gesture_bindings[layout], sizeof(hand_gestures[hand]));
			hand_bindings[hand][VR_CONTROL_CLICK] = bindings[stick][VR_CONTROL_CLICK];
			hand_gestures[hand][VR_CONTROL_CLICK] = gesture_bindings[stick][VR_CONTROL_CLICK];
			hand_bindings[hand][VR_CONTROL_TRIGGER] = bindings[weapon][VR_CONTROL_TRIGGER];
			hand_bindings[hand][VR_CONTROL_GRIP] = bindings[weapon][VR_CONTROL_GRIP];
			hand_gestures[hand][VR_CONTROL_TRIGGER] = gesture_bindings[weapon][VR_CONTROL_TRIGGER];
			hand_gestures[hand][VR_CONTROL_GRIP] = gesture_bindings[weapon][VR_CONTROL_GRIP];
		}
		/* (a trigger pulled at a scope's lamp is the lamp's, vr_view.c, until
		it is let go: no grenade, no microphone) */
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			unsigned long pulled = frame->hand[hand].buttons & VR_BUTTON_TRIGGER;

			if (!pulled)
				input->scope_pulled &= ~(1 << hand);
			else if ((pulled & ~input->held[hand]) && (settings->scope & (1 << hand)))
				input->scope_pulled |= 1 << hand;
			if (input->scope_pulled & (1 << hand))
			{
				hand_bindings[hand][VR_CONTROL_TRIGGER] = VR_BIND_NONE;
				hand_gestures[hand][VR_CONTROL_TRIGGER] = VR_BIND_NONE;
			}
		}
		/* (the off hand's trigger pressed at the helmet talks and does nothing
		else while it is held; pressed away from it and brought there, as a
		grenade's wind-up is, it stays the grenade's) */
		if (!(off_hand->buttons & VR_BUTTON_TRIGGER) || !settings->talk_gesture)
			input->talk_at_helmet = 0;
		else if ((off_pressed & VR_BUTTON_TRIGGER) && !input->off_holding && vr_at_head(frame, off_hand) &&
			!vr_grip_taken(input, off_index) &&
			!(input->scope_pulled & (1 << off_index)))
		{
			input->talk_at_helmet = 1;
		}
		if (input->talk_at_helmet)
		{
			hand_bindings[off_index][VR_CONTROL_TRIGGER] = VR_BIND_NONE;
			hand_gestures[off_index][VR_CONTROL_TRIGGER] = VR_BIND_NONE;
			input->talking = 1;
		}
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
			vr_hooking(input, frame, settings, hand, hand_bindings[hand], hand_gestures[hand], seconds);
		/* (both hands on the weapon: the grenade's button throws as it is
		pressed, where the weapon points) */
		if (throw_gesture && both_hands)
		{
			for (hand = 0; hand < VR_HAND_COUNT; hand++)
			{
				for (control = 0; control < VR_CONTROL_COUNT; control++)
				{
					if (hand_gestures[hand][control] != VR_BIND_THROW_GRENADE)
						continue;
					hand_gestures[hand][control] = VR_BIND_NONE;
					/* (the finger of a hand that steadies the weapon throws
					nothing: of an evening's 16, none was meant) */
					if (settings->grenades && !(control == VR_CONTROL_TRIGGER && input->physical) && (frame->hand[hand].buttons & ~input->held[hand] & vr_control_buttons[control]))
					{
						input->throw_seconds = VR_PRESS_SECONDS;
						input->aimed_throws++;
					}
				}
			}
		}
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			for (control = 0; control < VR_CONTROL_COUNT; control++)
			{
				unsigned long pressed = frame->hand[hand].buttons & vr_control_buttons[control];

				/* (a weapon whose magazine is out does not fire, nor one with
				no hand on its handle) */
				if (hand_bindings[hand][control] == VR_BIND_ACTION && (pressed & ~input->held[hand]))
					input->action_presses++;
				if (hand == main_index && hand_bindings[hand][control] == VR_BIND_FIRE && input->holding &&
					(settings->reload & VR_RELOAD_WAITS) && (pressed & ~input->held[hand]))
				{
					input->fire_kept = VR_FIRE_KEPT;
				}
				if (hand == main_index && hand_bindings[hand][control] == VR_BIND_FIRE &&
					((settings->reload & (VR_RELOAD_DRY | VR_RELOAD_PUMP)) || input->fore))
				{
					hand_bindings[hand][control] = VR_BIND_NONE;
				}
				if (hand_bindings[hand][control] == VR_BIND_TALK && pressed)
					input->talking = 1;
				if (hand_bindings[hand][control] == VR_BIND_RECENTRE && (pressed & ~input->held[hand]))
					input->recentre_presses++;
				/* (a press crouches till another; the grips' are held) */
				if (hand_bindings[hand][control] == VR_BIND_CROUCH && settings->crouch_toggle && settings->walking &&
					control != VR_CONTROL_GRIP)
				{
					hand_bindings[hand][control] = VR_BIND_NONE;
					if (pressed & ~input->held[hand])
						input->crouch_on = !input->crouch_on;
				}
			}
		}
		if (settings->reload & (VR_RELOAD_DRY | VR_RELOAD_PUMP) || !input->holding)
			input->fire_kept = 0.0f;
		if (input->fire_kept > 0.0f)
		{
			vr_bind(pad, VR_BIND_FIRE, 1.0f);
			input->fire_kept -= seconds;
			if (!(settings->reload & VR_RELOAD_WAITS) && input->fire_kept > VR_FIRE_READY)
				input->fire_kept = VR_FIRE_READY;
		}
		if (!settings->crouch_toggle || !settings->walking)
			input->crouch_on = 0;
		if (input->crouch_on)
			vr_bind(pad, VR_BIND_CROUCH, 1.0f);
		/* (in a seat with a view behind it the move hand's click switches the
		view, vr_view.c, and presses nothing: a seated player's crouch only
		moves the chase camera) */
		if (settings->seat_switch)
		{
			hand_bindings[move_index][VR_CONTROL_CLICK] = VR_BIND_NONE;
			if (frame->hand[move_index].buttons & ~input->held[move_index] & VR_BUTTON_STICK)
				input->view_switches++;
		}
		/* (a weapon in each hand: the buttons of the action and of the switch
		each reload the weapon of the hand they are under, nothing else's. The
		main hand's action is the game's own, which acts or, with nothing to
		act on, reloads that hand's weapon; the other hand's acts alone, and
		reloads its own. The grenades' switch, which full hands have no use
		for, reloads the weapon of the hand it is not under) */
		if (input->off_holding || input->fore)
		{
			for (hand = 0; hand < VR_HAND_COUNT; hand++)
			{
				role = hand == main_index ? VR_ROLE_MAIN : VR_ROLE_OFF;
				for (control = VR_CONTROL_LOWER; control < VR_CONTROL_COUNT; control++)
				{
					int action = hand_bindings[hand][control];
					int across = !input->fore && action == VR_BIND_SWITCH_GRENADE;
					unsigned long pressed = frame->hand[hand].buttons & vr_control_buttons[control];

					/* (no hand on the handle of the one weapon: the action
					reloads nothing) */
					if (input->fore ? action != VR_BIND_ACTION :
						!across && action != VR_BIND_SWITCH_WEAPON && (action != VR_BIND_ACTION || role == VR_ROLE_MAIN))
					{
						continue;
					}
					hand_bindings[hand][control] = VR_BIND_NONE;
					if (action == VR_BIND_ACTION && pressed)
						input->acting = 1;
					if (!input->fore && (pressed & ~input->held[hand]))
						input->reload_seconds[across ? !role : role] = VR_RELOAD_SECONDS;
				}
			}
		}
		/* (the weapons in their places: the switch button presses nothing, it
		is the main hand's exchange with a shoulder, vr_view.c; and a tank's
		driver has no weapon to switch: it is their hatch's) */
		if (input->places || settings->hatch)
		{
			static unsigned long const control_buttons[VR_CONTROL_COUNT] =
				{ 0, 0, VR_BUTTON_LOWER, VR_BUTTON_UPPER, VR_BUTTON_STICK };

			for (hand = 0; hand < VR_HAND_COUNT; hand++)
			{
				for (control = VR_CONTROL_LOWER; control < VR_CONTROL_COUNT; control++)
				{
					if (hand_bindings[hand][control] != VR_BIND_SWITCH_WEAPON)
						continue;
					hand_bindings[hand][control] = VR_BIND_NONE;
					if (frame->hand[hand].buttons & ~input->held[hand] & control_buttons[control])
						input->weapon_switches++;
				}
			}
		}
		vr_bind_hand(pad, main_hand, hand_bindings[main_index],
			input->physical || input->holster || input->grabbing[main_index] || settings->handles ? VR_BIND_NONE :
			bindings[VR_ROLE_MAIN][VR_CONTROL_GRIP]);
		/* (with the gestures the off grip's action is at the head alone; on a
		gun's handles, none) */
		vr_bind_hand(pad, off_hand, hand_bindings[off_index],
			settings->gestures || settings->handles ? VR_BIND_NONE : bindings[VR_ROLE_OFF][VR_CONTROL_GRIP]);
		if (!throw_gesture)
			vr_grenades_kept(input);
		for (hand = 0; throw_gesture && hand < VR_HAND_COUNT; hand++)
		{
			if (vr_thrown(input, frame, settings, hand, hand_gestures[hand], seconds))
			{
				/* (by a VR server's rules the arm throws it, not the game) */
				if (!settings->drop)
					input->throw_seconds = VR_PRESS_SECONDS;
				input->throws++;
				input->hand_throws[hand]++;
				input->throw_hand = hand;
				memcpy(input->throw_place[hand], frame->hand[hand].grip.position, sizeof(input->throw_place[hand]));
			}
		}
		{
			float toward, cosine, sine;
			float move[2];

			move[0] = frame->hand[move_index].stick[0];
			move[1] = frame->hand[move_index].stick[1];
			/* (room scale: with the off stick still, the body walks after the
			head) */
			input->stick_moving = move[0] * move[0] + move[1] * move[1] >= VR_ROOM_STILL * VR_ROOM_STILL;
			input->room_walking = settings->room && !input->stick_moving &&
				vr_room_walk(input, frame, settings->room_offset, move);
			toward = vr_move_turn(input, frame, settings, move_index, seconds);
			input->moved_turn = settings->move_turn;
			input->moved_turn_valid = settings->walking &&
				(input->room_walking || settings->move_toward != VR_MOVE_WEAPON);
			cosine = cosf(toward);
			sine = sinf(toward);
			/* (turned to the left by that: ahead of the head; driving,
			the throttle alone, but with the hands on a vehicle's sticks, which
			goes to the sides) */
			if (settings->drive && !settings->sticks)
				move[0] = 0.0f;
			/* (a hand on the wheel, its trigger: the right's the throttle, the
			left's the brake, and backward) */
			if (settings->wheel & (1 << VR_HAND_RIGHT))
				move[1] += frame->hand[VR_HAND_RIGHT].trigger;
			if (settings->wheel & (1 << VR_HAND_LEFT))
				move[1] -= frame->hand[VR_HAND_LEFT].trigger;
			if (settings->sticks)
			{
				move[0] += settings->stick_push[0];
				move[1] += settings->stick_push[1];
			}
			move[0] = move[0] > 1.0f ? 1.0f : move[0] < -1.0f ? -1.0f : move[0];
			move[1] = move[1] > 1.0f ? 1.0f : move[1] < -1.0f ? -1.0f : move[1];
			if (settings->walking && !input->room_walking && !settings->sticks)
				vr_push_past_dead_range(move);
			pad->thumb[0] = vr_thumb(move[0] * cosine - move[1] * sine);
			pad->thumb[1] = vr_thumb(move[0] * sine + move[1] * cosine);
			if (settings->walking || input->room_walking || (settings->sticks && !input->stick_moving))
			{
				pad->thumb[0] = vr_thumb_past_dead_range(pad->thumb[0]);
				pad->thumb[1] = vr_thumb_past_dead_range(pad->thumb[1]);
			}
		}
		if (settings->seat_stick)
		{
			pad->thumb[2] = vr_thumb(frame->hand[turn_index].stick[0]);
			pad->thumb[3] = vr_thumb(frame->hand[turn_index].stick[1]);
			input->snapped = 0;
		}
		else if (settings->sticks & (1 << turn_index))
		{
			/* (a fist on a vehicle's stick aims with it: a thumb that lies on
			the thumbstick turns nothing, nor once the hand lets go) */
			input->snapped = 1;
		}
		else
		{
			input->turn = vr_stick_turn(input, settings, frame->hand[turn_index].stick[0], seconds);
		}

		input->crouch_button = (pad->buttons & VR_PAD_LEFT_THUMB) != 0;
		vr_swings(input, frame, settings, seconds);
		/* (the other hand let go of the weapon it held too: no strike from
		how both swung it) */
		if (input->supporting)
			input->swing[off_index] = input->swing_own[off_index] = 0.0f;
		vr_fists(input, frame, settings, settings->gestures ? seconds : 0.0f);
		/* (nor from the pull on a hook's rope; the other hand strikes) */
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			if (input->hook[hand].out)
				input->swing[hand] = input->swing_own[hand] = 0.0f;
		}
		if (settings->gestures)
		{
			/* (with the hands as they hold, the other hand's strike too, but
			while it holds the weapon with the main; none while a grenade is
			held or just thrown) */
			int main_punched = vr_punched(input, settings, main_index, input->physical && !input->holding &&
				(settings->board_reach[main_index] || settings->grab_reach[main_index]));
			int off_punched = input->physical && !input->supporting && vr_punched(input, settings, off_index,
				!input->off_holding && (settings->board_reach[off_index] || settings->grab_reach[off_index]));

			if (main_punched || off_punched)
			{
				input->melee_seconds = VR_PRESS_SECONDS;
				input->melee_wait = VR_PUNCH_WAIT;
				input->melee_hand = main_punched ? main_index : off_index;
				input->struck[input->melee_hand] = 1;
				input->strikes++;
			}
			/* (the off grip's action on a press at the head, a tap: the
			flashlight toggles; at the main hand, the main grip let go, it
			takes the weapon there: vr_physical_hands' with the hands as they
			hold) */
			if ((off_pressed & VR_BUTTON_GRIP) && off_hand->tracked && !input->physical && !settings->handles)
			{
				if (vr_boards(input, frame, settings, off_index))
				{
					vr_board(input, settings, off_index);
				}
				else if (vr_at_head(frame, off_hand))
				{
					vr_head_tapped(input);
				}
				else if (main_hand->tracked && !(main_hand->buttons & VR_BUTTON_GRIP) &&
					vr_distance(off_hand->grip.position, main_hand->grip.position) < VR_SWAP_REACH)
				{
					input->handover = 1;
					input->handover_seconds = 0.0f;
					memcpy(input->handover_main, main_hand->grip.position, sizeof(input->handover_main));
					memcpy(input->handover_off, off_hand->grip.position, sizeof(input->handover_off));
				}
				else if (settings->grab_reach[off_index])
				{
					vr_grab(input, off_index);
				}
			}
			/* (a weapon or a vehicle taken: the action held while the grip is,
			there; once in the seat no more, where it would get out) */
			for (hand = 0; hand < VR_HAND_COUNT; hand++)
			{
				if (!(frame->hand[hand].buttons & VR_BUTTON_GRIP))
					input->grabbing[hand] = 0;
				if (input->grabbing[hand])
				{
					input->grab_seconds[hand] += seconds;
					if (input->grab_seconds[hand] <= VR_GRAB_SECONDS &&
						(settings->board_reach[hand] || (settings->grab_reach[hand] && !input->places)))
						vr_bind(pad, VR_BIND_ACTION, 1.0f);
				}
			}
			/* (the hand-over: the main hand pulls away from the weapon the off
			holds, the hands swap; held together, both hold it) */
			if (input->handover)
			{
				input->handover_seconds += seconds;
				if (!(off_hand->buttons & VR_BUTTON_GRIP) || !off_hand->tracked || !main_hand->tracked ||
					(main_hand->buttons & VR_BUTTON_GRIP) || input->handover_seconds > VR_HANDOVER_SECONDS)
				{
					input->handover = 0;
				}
				else if (vr_distance(off_hand->grip.position, main_hand->grip.position) > VR_HANDOVER_APART &&
					vr_distance(main_hand->grip.position, input->handover_main) >
						vr_distance(off_hand->grip.position, input->handover_off))
				{
					vr_swap_hands(input);
				}
			}
			if (vr_crouch_head(&input->crouch, input->standing - frame->head.position[1],
				settings->fair ? VR_CROUCH_DEPTH_FAIR : VR_CROUCH_DEPTH, seconds))
				vr_bind(pad, VR_BIND_CROUCH, 1.0f);
			vr_running(input, frame, settings, main_index, off_index, frame->hand[move_index].stick, seconds);
			vr_jumping(input, frame, settings, seconds);
			if (input->jump_seconds > 0.0f)
			{
				vr_bind(pad, VR_BIND_JUMP, 1.0f);
				input->jump_seconds -= seconds;
			}
		}
		else
		{
			memset(&input->crouch, 0, sizeof(input->crouch));
			input->jump_seconds = 0.0f;
			memset(&input->jump, 0, sizeof(input->jump));
			memset(&input->run, 0, sizeof(input->run));
			input->handover = 0;
			input->grabbing[VR_HAND_LEFT] = input->grabbing[VR_HAND_RIGHT] = 0;
		}
		if (input->melee_seconds > 0.0f)
		{
			vr_bind(pad, VR_BIND_MELEE, 1.0f);
			input->melee_seconds -= seconds;
		}
		if (input->tap_seconds > 0.0f)
		{
			vr_bind(pad, settings->bindings[VR_ROLE_OFF][VR_CONTROL_GRIP], 1.0f);
			input->tap_seconds -= seconds;
		}
		if (input->act_seconds > 0.0f)
		{
			vr_bind(pad, VR_BIND_ACTION, 1.0f);
			input->act_seconds -= seconds;
		}
		if (input->light_wait > 0.0f)
			input->light_wait -= seconds;
		if (input->light_seconds > 0.0f)
		{
			vr_bind(pad, VR_BIND_FLASHLIGHT, 1.0f);
			input->light_seconds -= seconds;
		}
		/* (a gesture's or a button's, its own hand's weapon's) */
		for (role = 0; role < VR_ROLE_COUNT; role++)
		{
			input->reload[role] = input->reload_seconds[role] > 0.0f;
			if (input->reload[role])
				input->reload_seconds[role] -= seconds;
		}
		if (input->throw_seconds > 0.0f)
		{
			vr_bind(pad, VR_BIND_THROW_GRENADE, 1.0f);
			input->throw_seconds -= seconds;
		}
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (!(frame->hand[hand].buttons & VR_BUTTON_GRIP))
			input->boarding[hand] = 0;
	}
	input->menus = menus;
	input->held[VR_HAND_LEFT] = frame->hand[VR_HAND_LEFT].buttons;
	input->held[VR_HAND_RIGHT] = frame->hand[VR_HAND_RIGHT].buttons;
}

void vr_input_light(struct vr_input *input)
{
	input->light_seconds = VR_PRESS_SECONDS;
	input->light_wait = VR_LIGHT_WAIT;
	input->tap_seconds = 0.0f;
}

void vr_input_weapon_taken(struct vr_input *input)
{
	/* (the left hand takes it to aim with, or the right) */
	if (input->grab_pending > 0.0f && (input->grab_hand == VR_HAND_LEFT) != (input->left_handed != 0))
	{
		vr_swap_hands(input);
	}
	/* (the hands as they hold: the main hand holds it, by the grip that took
	it) */
	if (input->physical)
	{
		if (input->grab_pending > 0.0f)
			input->gripped = 1;
		input->holding = 1;
	}
	input->grab_pending = 0.0f;
}

int vr_input_off_taken(struct vr_input *input)
{
	if (!input->physical || !input->holding || input->off_holding)
		return 0;
	input->off_holding = 1;
	input->off_gripped = vr_gripping(input, input->left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT);
	input->off_side = -1;
	return 1;
}

void vr_input_hand_taken(struct vr_input *input, int hand)
{
	if (!input->physical || hand < 0 || hand >= VR_HAND_COUNT)
		return;
	if ((hand == VR_HAND_LEFT) != (input->left_handed != 0))
	{
		vr_swap_hands(input);
		input->fore = 0;
	}
	if (!input->holding)
	{
		input->holding = 1;
		input->gripped = vr_gripping(input, hand);
	}
	input->grab_pending = 0.0f;
}

void vr_input_bare(struct vr_input *input)
{
	if (input->physical)
		input->holding = input->gripped = input->fore = 0;
}

void vr_hand_pointing(struct vr_hand const *hand, float pitch, float orientation[4])
{
	float turn[4];

	/* (a turn about x by a positive angle takes -z toward +y) */
	turn[0] = sinf(pitch * 0.5f);
	turn[1] = turn[2] = 0.0f;
	turn[3] = cosf(pitch * 0.5f);
	vr_quaternion_multiply(hand->aim.orientation, turn, orientation);
}

void vr_held_aim(struct vr_held_aim *aim, struct vr_frame const *frame, int left_handed, int held,
	float const place[3], float pitch, float orientation[4])
{
	struct vr_hand const *main_hand = &frame->hand[left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT];
	struct vr_hand const *off_hand = &frame->hand[left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT];
	float pointing[4], inverse[4], target[4], share;
	int axis, follows = 0;

	if (aim->valid && aim->frame == frame->index)
	{
		memcpy(orientation, aim->aim, sizeof(aim->aim));
		return;
	}
	vr_hand_pointing(main_hand, pitch, pointing);
	if (!aim->valid || aim->frame + 1 != frame->index)
	{
		memset(aim, 0, sizeof(*aim));
		aim->turn[3] = 1.0f;
		aim->held = held;
		aim->followed = 1;
	}
	memcpy(target, pointing, sizeof(target));
	/* (the line to a hand kept where it was is not where the barrel points) */
	if (held == VR_HELD_BOTH && off_hand->tracked && !off_hand->kept && !main_hand->kept)
	{
		float lies[3], turn[4], apart = vr_distance(off_hand->grip.position, main_hand->grip.position);
		float length = sqrtf(place[0] * place[0] + place[1] * place[1] + place[2] * place[2]);

		share = (apart - VR_HOLD_NEAR) / (VR_HOLD_APART - VR_HOLD_NEAR);
		if (share > 0.0f && length > 0.0f)
		{
			float toward[3], along = 0.0f;

			vr_rotate(pointing, place, lies);
			for (axis = 0; axis < 3; axis++)
			{
				lies[axis] /= length;
				toward[axis] = (off_hand->grip.position[axis] - main_hand->grip.position[axis]) / apart;
				along += lies[axis] * toward[axis];
			}
			/* (nearly opposite, the shortest turn is any) */
			follows = along > -0.9f;
			if (follows)
			{
				vr_quaternion_between(lies, toward, turn);
				vr_quaternion_multiply(turn, pointing, target);
				if (share < 1.0f)
					vr_quaternion_toward(pointing, target, share, target);
			}
		}
	}
	else if (held == VR_HELD_SUPPORT && off_hand->tracked)
	{
		float off_pointing[4], other[4], angle;

		vr_hand_pointing(off_hand, pitch, off_pointing);
		if (held != aim->held || !aim->offset_valid)
		{
			/* (the turn from the other hand's pointing to the main's: the
			conjugate's, the poses' turns being of length 1) */
			inverse[0] = -off_pointing[0];
			inverse[1] = -off_pointing[1];
			inverse[2] = -off_pointing[2];
			inverse[3] = off_pointing[3];
			vr_quaternion_multiply(inverse, pointing, aim->offset);
			aim->offset_valid = 1;
			aim->steady.valid = 0;
		}
		vr_quaternion_multiply(off_pointing, aim->offset, other);
		angle = vr_quaternion_angle(pointing, other);
		share = angle < VR_HOLD_AGREE ? 1.0f : (VR_HOLD_DISAGREE - angle) / (VR_HOLD_DISAGREE - VR_HOLD_AGREE);
		vr_quaternion_toward(pointing, other, share > 0.0f ? 0.5f * share : 0.0f, target);
		vr_steady(&aim->steady, target, frame->display_period, target);
		follows = 1;
	}
	/* (as a hand takes hold, lets go or is seen again, from where it was) */
	if (held == VR_HELD_ONE)
		follows = 1;
	else if (!follows)
		vr_quaternion_multiply(pointing, aim->turn, target);
	if (held != aim->held || (follows && !aim->followed))
	{
		memcpy(aim->from, aim->turn, sizeof(aim->from));
		aim->ease = VR_HOLD_EASE;
	}
	if (held != VR_HELD_SUPPORT)
		aim->offset_valid = 0;
	aim->held = held;
	aim->followed = follows;
	if (aim->ease > 0.0f)
	{
		float from[4], left = aim->ease / VR_HOLD_EASE;

		vr_quaternion_multiply(pointing, aim->from, from);
		vr_quaternion_toward(target, from, left * left * (3.0f - 2.0f * left), target);
		aim->ease -= frame->display_period > 0.0f ? frame->display_period : 1.0f / 90.0f;
	}
	inverse[0] = -pointing[0];
	inverse[1] = -pointing[1];
	inverse[2] = -pointing[2];
	inverse[3] = pointing[3];
	vr_quaternion_multiply(inverse, target, aim->turn);
	memcpy(aim->aim, target, sizeof(aim->aim));
	memcpy(orientation, target, sizeof(aim->aim));
	aim->frame = frame->index;
	aim->valid = 1;
}

void vr_rumble_hands(float const body[2], float const weapon[2], float const other[2], int left_handed, int held,
	float motors[VR_HAND_COUNT][2])
{
	int main_index = left_handed ? VR_HAND_LEFT : VR_HAND_RIGHT;
	int hand, motor;

	if (!held)
		held = 1 << main_index;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		int holds = (held & (1 << hand)) != 0;

		motors[hand][0] = body[0];
		motors[hand][1] = holds ? body[1] : 0.0f;
		for (motor = 0; motor < 2; motor++)
		{
			if (holds && weapon[motor] > motors[hand][motor])
				motors[hand][motor] = weapon[motor];
			if (hand != main_index && other[motor] > motors[hand][motor])
				motors[hand][motor] = other[motor];
		}
	}
}

/* the pitch of the light motor alone and of the heavy one alone (Hz):
inside what the controllers play (a Rift's 160 and 320, wider the later
ones), and a runtime brings another to what its own plays */
#define VR_RUMBLE_LIGHT 300.0f
#define VR_RUMBLE_HEAVY 110.0f

void vr_rumble_feel(float const motors[2], float previous, float *amplitude, float *frequency)
{
	float strongest = motors[0] > motors[1] ? motors[0] : motors[1];

	*amplitude = 0.0f;
	*frequency = 0.0f;
	if (!(strongest > 0.0f))
		return;
	*amplitude = strongest < previous ? strongest * strongest / previous : strongest;
	*frequency = VR_RUMBLE_LIGHT + (VR_RUMBLE_HEAVY - VR_RUMBLE_LIGHT) * motors[0] / (motors[0] + motors[1]);
}

void vr_haptic_mix_add(struct vr_haptic_mix *mix, double now, float amplitude, float seconds, float frequency)
{
	int index, place = 0;

	if (!(amplitude > 0.0f) || !(seconds > 0.0f))
		return;
	/* (over one that has ended, or else the weakest) */
	for (index = 0; index < VR_HAPTIC_VOICES; index++)
	{
		if (mix->voices[index].end <= now)
		{
			place = index;
			break;
		}
		if (mix->voices[index].amplitude < mix->voices[place].amplitude)
			place = index;
	}
	if (mix->voices[place].end > now && mix->voices[place].amplitude > amplitude)
		return;
	mix->voices[place].amplitude = amplitude < 1.0f ? amplitude : 1.0f;
	mix->voices[place].frequency = frequency;
	mix->voices[place].end = now + seconds;
}

void vr_haptic_mix_motors(struct vr_haptic_mix *mix, double now, float amplitude, float seconds, float frequency)
{
	mix->motors.amplitude = amplitude < 1.0f ? amplitude : 1.0f;
	mix->motors.frequency = frequency;
	mix->motors.end = amplitude > 0.0f && seconds > 0.0f ? now + seconds : 0.0;
}

int vr_haptic_mix_next(struct vr_haptic_mix *mix, double now, float *amplitude, float *seconds, float *frequency)
{
	struct vr_haptic_voice const *strongest = mix->motors.end > now ? &mix->motors : NULL;
	int index;

	for (index = 0; index < VR_HAPTIC_VOICES; index++)
	{
		struct vr_haptic_voice const *voice = &mix->voices[index];

		if (voice->end > now && (!strongest || voice->amplitude > strongest->amplitude ||
			(voice->amplitude == strongest->amplitude && voice->end > strongest->end)))
		{
			strongest = voice;
		}
	}
	if (!strongest || (mix->end == strongest->end && mix->amplitude == strongest->amplitude &&
		mix->frequency == strongest->frequency))
	{
		return 0;
	}
	mix->amplitude = *amplitude = strongest->amplitude;
	mix->frequency = *frequency = strongest->frequency;
	mix->end = strongest->end;
	*seconds = (float)(mix->end - now);
	return 1;
}

/* the shake of the camera whose kick is the strongest: the rocket
launcher's (world units, radians). The longest kick, however long the
camera shakes: the weapon's own rumble is the rest of it. A tick */
#define VR_KICK_TRANSLATION 0.03f
#define VR_KICK_ROTATION 0.035f
#define VR_KICK_SECONDS 0.15f
#define VR_KICK_TICK (1.0f / 30.0f)

static float vr_kick_now(struct vr_kick const *kick)
{
	return kick->elapsed < kick->seconds ? kick->strength * (1.0f - kick->elapsed / kick->seconds) : 0.0f;
}

void vr_kick_start(struct vr_kick *kick, float translation, float rotation, float seconds)
{
	float strength = translation / VR_KICK_TRANSLATION, turned = rotation / VR_KICK_ROTATION;

	if (turned > strength)
		strength = turned;
	if (strength > 1.0f)
		strength = 1.0f;
	if (!(seconds > 0.0f) || !(strength > vr_kick_now(kick)))
		return;
	kick->strength = strength;
	kick->seconds = seconds < VR_KICK_SECONDS ? seconds : VR_KICK_SECONDS;
	kick->elapsed = 0.0f;
}

float vr_kick_next(struct vr_kick *kick)
{
	float now = vr_kick_now(kick);

	kick->elapsed += VR_KICK_TICK;
	return now;
}

int vr_ray_panel(struct vr_pose const *aim, struct vr_pose const *panel, float width, float height, float *u,
	float *v)
{
	static float const local_forward[3] = { 0.0f, 0.0f, -1.0f };
	float inverse[4], relative[3], origin[3], ray[3], direction[3], t, x, y;

	inverse[0] = -panel->orientation[0];
	inverse[1] = -panel->orientation[1];
	inverse[2] = -panel->orientation[2];
	inverse[3] = panel->orientation[3];
	relative[0] = aim->position[0] - panel->position[0];
	relative[1] = aim->position[1] - panel->position[1];
	relative[2] = aim->position[2] - panel->position[2];
	vr_rotate(inverse, relative, origin);
	vr_rotate(aim->orientation, local_forward, ray);
	vr_rotate(inverse, ray, direction);
	/* (from before the panel's face, toward it) */
	if (!(origin[2] > 0.0f) || !(direction[2] < -1e-4f) || !(width > 0.0f) || !(height > 0.0f))
		return 0;
	t = -origin[2] / direction[2];
	x = origin[0] + direction[0] * t;
	y = origin[1] + direction[1] * t;
	*u = x / width + 0.5f;
	*v = 0.5f - y / height;
	return *u >= 0.0f && *u <= 1.0f && *v >= 0.0f && *v <= 1.0f;
}

#ifndef VR_INPUT_HARNESS

static struct vr_input vr_input_state;
static float vr_input_move_turn;
/* a menu is up, with controllers or without */
static int vr_input_menus_up;
/* the buttons' settings as vr_input_bindings_parse reads them, and then
vr.bindings, which comes after them and so has the last word */
static void vr_input_bindings_text(char *text, size_t size)
{
	static char const *const settings[][2] =
	{
		{ "main.lower", "vr.main_lower" }, { "main.upper", "vr.main_upper" }, { "main.click", "vr.main_click" },
		{ "off.lower", "vr.off_lower" }, { "off.upper", "vr.off_upper" }, { "off.click", "vr.off_click" }
	};
	size_t used = 0;
	int index;

	for (index = 0; index < (int)(sizeof(settings) / sizeof(settings[0])) && used < size; index++)
		used += (size_t)snprintf(text + used, size - used, "%s=%s ", settings[index][0], config_string(settings[index][1]));
	if (used < size)
		snprintf(text + used, size - used, "%s", config_string("vr.bindings"));
}

static int vr_input_magazine_was, vr_input_kept_hands;
static unsigned long vr_input_magazines, vr_input_reloads, vr_input_whips[VR_HAND_COUNT];
/* vr.bindings, as it was last read */
static unsigned char vr_input_bindings[VR_ROLE_COUNT][VR_CONTROL_COUNT];
static unsigned long vr_input_bindings_read_at;
static int vr_input_bindings_valid;
static unsigned long vr_input_swaps, vr_input_throws, vr_input_aimed_throws, vr_input_grenades;
static unsigned long vr_input_touches, vr_input_triggers, vr_input_helmet_offs, vr_input_helmet_ons, vr_input_helmet_moves;
/* the weapon is held with both hands (vr_view.c) */
static int vr_input_held_hands;
/* the vibration: the kicks of the weapon in hand's shots and of the other
hand's, each hand's strongest motor and its pitch at the last tick, and
whether that tick is still to be felt */
static struct
{
	struct vr_kick kicks[2];
	float strongest[VR_HAND_COUNT];
	float frequency[VR_HAND_COUNT];
	int fresh;
} vr_input_felt;

void platform_log(char const *format, ...);

/* which hand aims, and whose stick moves */
static void vr_sticks_read(struct vr_input_settings *settings)
{
	char const *stick = config_string("vr.move_stick");

	settings->left_handed = config_boolean("vr.left_handed");
	settings->move_stick = !strcmp(stick, "left") ? 1 + VR_HAND_LEFT : !strcmp(stick, "right") ? 1 + VR_HAND_RIGHT : 0;
}

/* the buttons' settings alone: their actions, hands and gestures */
static void vr_input_bindings_read(struct vr_input_settings *settings)
{
	if (!vr_input_bindings_valid || vr_input_bindings_read_at != config_changes())
	{
		char text[1024];
		int bad;

		vr_input_bindings_text(text, sizeof(text));
		bad = vr_input_bindings_parse(text, vr_input_bindings);
		if (bad)
			platform_log("vr: vr.bindings: %d items not understood, left out", bad);
		vr_input_bindings_read_at = config_changes();
		vr_input_bindings_valid = 1;
	}
	memcpy(settings->bindings, vr_input_bindings, sizeof(vr_input_bindings));
	vr_sticks_read(settings);
	settings->gestures = config_boolean("vr.gestures");
}

static void vr_input_settings_read(struct vr_input_settings *settings)
{
	double snap = config_real("vr.snap_turn");
	double rate = config_real("vr.smooth_turn_speed");
	int hand;

	vr_input_bindings_read(settings);
	/* (snaps of no angle turn smoothly) */
	settings->snap_angle = !strcmp(config_string("vr.turning"), "smooth") || snap <= 0.0 ? 0.0f :
		(float)((snap <= 180.0 ? snap : 30.0) * 0.017453292519943);
	settings->turn_rate = (float)((rate > 0.0 && rate <= 720.0 ? rate : 120.0) * 0.017453292519943);
	settings->reload_gesture = config_boolean("vr.reload_gesture");
	settings->can_reload[VR_ROLE_MAIN] = vr_render_can_reload(VR_ROLE_MAIN);
	settings->can_reload[VR_ROLE_OFF] = vr_render_can_reload(VR_ROLE_OFF);
	settings->reload = vr_render_reload(&settings->reload_presses);
	settings->hip_holsters = !strcmp(config_string("vr.holsters"), "hips");
	settings->helmet = config_boolean("vr.helmet") && vr_render_helmet_known();
	settings->grenades = vr_render_grenades(&settings->grenade_type, &settings->grenades_other);
	settings->talk_gesture = settings->gestures && vr_render_talks() && !strcmp(config_string("audio.voice_chat"), "push_to_talk");
	settings->move_turn = vr_input_move_turn;
	settings->move_toward = !strcmp(config_string("vr.move_toward"), "hand") ? VR_MOVE_HAND :
		!strcmp(config_string("vr.move_toward"), "weapon") ? VR_MOVE_WEAPON :
		!strcmp(config_string("vr.move_toward"), "path") ? VR_MOVE_PATH : VR_MOVE_HEAD;
	settings->walking = vr_render_walking();
	settings->crouch_toggle = config_boolean("vr.crouch_toggle");
	settings->punch_speed = !strcmp(config_string("vr.punch"), "light") ? VR_PUNCH_LIGHT :
		!strcmp(config_string("vr.punch"), "hard") ? VR_PUNCH_HARD : VR_PUNCH_SPEED;
	settings->touching[VR_HAND_LEFT] = vr_render_touching(VR_HAND_LEFT, &settings->touch_along[VR_HAND_LEFT],
		settings->strike_way[VR_HAND_LEFT]);
	settings->touching[VR_HAND_RIGHT] = vr_render_touching(VR_HAND_RIGHT, &settings->touch_along[VR_HAND_RIGHT],
		settings->strike_way[VR_HAND_RIGHT]);
	settings->fists = vr_render_fists();
	settings->blade[VR_HAND_LEFT] = vr_render_blade(VR_HAND_LEFT);
	settings->blade[VR_HAND_RIGHT] = vr_render_blade(VR_HAND_RIGHT);
	settings->seat_stick = vr_render_seat_stick();
	settings->drive = vr_render_drive();
	settings->handles = vr_render_handles();
	settings->turret = vr_render_turret_held();
	settings->wheel = vr_render_wheel_held();
	settings->sticks = vr_render_sticks_held(settings->stick_push);
	settings->scope = vr_render_scope_hands();
	settings->seat_switch = vr_render_seat_switch();
	settings->hatch = vr_render_hatch();
	settings->room = vr_render_room(settings->room_offset);
	settings->aim_pitch = vr_render_aim_pitch();
	settings->weapon = vr_render_off_place(settings->off_place);
	settings->handle_known = vr_render_weapon_handle(settings->handle);
	settings->throw_gesture = config_boolean("vr.throw_gesture");
	settings->jump_gesture = config_boolean("vr.jump_gesture");
	settings->run_gesture = config_boolean("vr.run_gesture") && vr_render_can_run();
	settings->hook = config_boolean("vr.hook") && vr_hook_allowed();
	vr_input_state.hook_worn = settings->hook && settings->gestures;
	settings->bare_hands = vr_render_bare_hands();
	settings->board_reach[VR_HAND_LEFT] = vr_render_board_reach(VR_HAND_LEFT);
	settings->board_reach[VR_HAND_RIGHT] = vr_render_board_reach(VR_HAND_RIGHT);
	settings->board_hold[VR_HAND_LEFT] = vr_render_board_hold(VR_HAND_LEFT);
	settings->board_hold[VR_HAND_RIGHT] = vr_render_board_hold(VR_HAND_RIGHT);
	settings->board_pull[VR_HAND_LEFT] = vr_render_board_pull(VR_HAND_LEFT);
	settings->board_pull[VR_HAND_RIGHT] = vr_render_board_pull(VR_HAND_RIGHT);
	settings->grab_reach[VR_HAND_LEFT] = vr_render_grab_reach(VR_HAND_LEFT);
	settings->grab_reach[VR_HAND_RIGHT] = vr_render_grab_reach(VR_HAND_RIGHT);
	settings->pull_target[VR_HAND_LEFT] = vr_render_pull_target(VR_HAND_LEFT);
	settings->pull_target[VR_HAND_RIGHT] = vr_render_pull_target(VR_HAND_RIGHT);
	settings->swap_target[VR_HAND_LEFT] = vr_render_swap_target(VR_HAND_LEFT);
	settings->swap_target[VR_HAND_RIGHT] = vr_render_swap_target(VR_HAND_RIGHT);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		settings->catch_reach[hand] = config_boolean("vr.catch") && vr_render_catch_reach(hand);
		/* (caught this frame, it is the hand's at the view's next) */
		settings->catch_gone[hand] = vr_render_catch_gone(hand) && vr_input_state.caught.hand[hand].seen;
		if (settings->catch_reach[hand] || vr_input_state.caught.hand[hand].held)
			settings->board_reach[hand] = settings->grab_reach[hand] = settings->pull_target[hand] = 0;
	}
	/* (a hand by a part of the weapon takes that, and nothing else) */
	if (settings->reload & VR_RELOAD_NEAR)
	{
		int off = vr_input_state.left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT;

		settings->board_reach[off] = settings->grab_reach[off] = settings->pull_target[off] = 0;
	}
	settings->physical = strcmp(config_string("vr.hands"), "game") != 0;
	settings->grip_toggle = config_boolean("vr.grip_toggle");
	settings->on_foot = vr_render_on_foot();
	settings->seated = vr_render_seated();
	settings->shoulder_full[VR_HAND_LEFT] = vr_render_shoulder_full(VR_HAND_LEFT);
	settings->shoulder_full[VR_HAND_RIGHT] = vr_render_shoulder_full(VR_HAND_RIGHT);
	settings->drop = vr_rules_active();
	settings->fair = !vr_rules_active();
	settings->dual = vr_render_dual_wield();
	settings->places = settings->dual;
}

int vr_input_gamepad(struct vr_pad *pad, int menus)
{
	struct vr_frame const *frame;
	struct vr_input_settings settings;
	double elapsed;

	if (!vr_active())
		return 0;
	vr_input_menus_up = menus != 0;
	frame = vr_frame_get();
	if (!frame->controllers)
		return 0;
	if (vr_render_trimming())
	{
		/* (the free hand is at the weapon's trim: vr_view.c) */
		static struct vr_frame other;
		struct vr_hand *hand = &other.hand[vr_input_state.left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT];

		other = *frame;
		hand->buttons &= ~(unsigned long)(VR_BUTTON_GRIP | VR_BUTTON_TRIGGER);
		hand->trigger = hand->squeeze = 0.0f;
		frame = &other;
	}
	vr_input_settings_read(&settings);
	/* (the time since the last frame shown, not the display's period: at half
	its rate a hand's speed would seem twice what it is; a long stall is no
	time a button was held) */
	if (!vr_frame_seconds(&elapsed))
		elapsed = frame->display_period > 0.0f ? frame->display_period : 1.0f / 90.0f;
	{
		int held = vr_input_state.hold;
		int talked = vr_input_state.talking;
		unsigned long recentred = vr_input_state.recentre_presses, jumped = vr_input_state.jumps;

		vr_input_update(&vr_input_state, frame, &settings, menus != 0, elapsed < 0.1 ? (float)elapsed : 0.1f, pad);
		vr_input_kept_hands = vr_input_kept(&vr_input_state, &settings);
		if (vr_input_state.recentre_presses != recentred)
			vr_recentre();
		/* (the push is felt as the Chief's) */
		if (vr_input_state.jumps != jumped)
		{
			vr_haptic(VR_HAND_LEFT, 0.3f, 0.03f);
			vr_haptic(VR_HAND_RIGHT, 0.3f, 0.03f);
			platform_log("vr: the player jumps");
		}
		/* (the microphone opens: felt in the hand that talks, and told) */
		if (vr_input_state.talking && !talked)
		{
			vr_haptic(vr_input_state.left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT, 0.2f, 0.03f);
			platform_log("vr: the microphone's button is held");
		}
		/* (both hands take hold of the weapon: felt in both, and told) */
		if (vr_input_state.hold && !held)
		{
			vr_haptic(VR_HAND_LEFT, 0.25f, 0.03f);
			vr_haptic(VR_HAND_RIGHT, 0.25f, 0.03f);
		}
		if (vr_input_state.hold != held)
		{
			platform_log("vr: %s, the hands %.0f cm apart (the other's grip %.2f)", vr_input_state.hold == VR_HELD_BOTH ?
				"both hands on the weapon, one on its fore-end" : vr_input_state.hold ?
				"both hands on the weapon, one supporting it" : "one hand on the weapon", (double)(100.0f *
				vr_distance(frame->hand[VR_HAND_LEFT].grip.position, frame->hand[VR_HAND_RIGHT].grip.position)),
				(double)frame->hand[vr_input_state.left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT].squeeze);
		}
	}
	/* (a magazine taken: felt in the hand; brought to the weapon: in both) */
	if (vr_input_state.magazines_taken != vr_input_magazines)
	{
		vr_input_magazines = vr_input_state.magazines_taken;
		vr_haptic(vr_input_state.left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT, 0.25f, 0.03f);
		platform_log("vr: a magazine in the free hand");
	}
	if (vr_input_state.magazine)
	{
		vr_input_magazine_was = 1;
	}
	else if (vr_input_magazine_was)
	{
		vr_input_magazine_was = 0;
		if (vr_input_state.reloads == vr_input_reloads)
		{
			struct vr_hand const *off = &frame->hand[vr_input_state.left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT];

			platform_log("vr: the magazine let go on its way (the hand's grip %.2f, %s)", (double)off->squeeze,
				off->tracked ? "seen" : "not seen");
		}
	}
	if (vr_input_state.reloads != vr_input_reloads)
	{
		vr_input_reloads = vr_input_state.reloads;
		vr_haptic(VR_HAND_LEFT, 0.4f, 0.05f);
		vr_haptic(VR_HAND_RIGHT, 0.4f, 0.05f);
		platform_log("vr: the magazine goes in: the reload");
	}
	/* (a weapon reloaded in its own hand: felt there) */
	{
		int hand;

		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			if (vr_input_state.whips[hand] == vr_input_whips[hand])
				continue;
			vr_input_whips[hand] = vr_input_state.whips[hand];
			vr_haptic(hand, 0.8f, 0.06f);
			platform_log("vr: the %s hand whips its weapon: the reload", hand == VR_HAND_LEFT ? "left" : "right");
		}
	}
	/* (the hands swapped the weapon: felt in both) */
	if (vr_input_state.swaps != vr_input_swaps)
	{
		vr_input_swaps = vr_input_state.swaps;
		vr_haptic(VR_HAND_LEFT, 0.5f, 0.06f);
		vr_haptic(VR_HAND_RIGHT, 0.5f, 0.06f);
		platform_log("vr: the weapon changes to the %s hand%s", vr_input_state.left_handed ? "left" : "right",
			vr_input_state.fore ? ", by its fore-end" : "");
	}
	/* (a grenade taken: felt in the hand that holds it) */
	if (vr_input_state.grenades_taken != vr_input_grenades)
	{
		vr_input_grenades = vr_input_state.grenades_taken;
		vr_haptic(vr_input_state.grenade_hand, 0.25f, 0.03f);
		platform_log("vr: a grenade in the %s hand, %s", vr_input_state.grenade_hand == VR_HAND_LEFT ? "left" : "right",
			vr_input_state.grenade_held[vr_input_state.grenade_hand] == VR_GRENADE_GRIP ? "by its grip" : "by the button");
	}
	/* (the helmet off or on: felt in the hands on it) */
	if (vr_input_state.helmet.offs != vr_input_helmet_offs || vr_input_state.helmet.ons != vr_input_helmet_ons ||
		vr_input_state.helmet.moves != vr_input_helmet_moves)
	{
		int moved = vr_input_state.helmet.offs == vr_input_helmet_offs && vr_input_state.helmet.ons == vr_input_helmet_ons;
		int hand;

		if (!moved)
			platform_log("vr: the helmet %s", vr_input_state.helmet.offs != vr_input_helmet_offs ? "off" : "on");
		vr_input_helmet_offs = vr_input_state.helmet.offs;
		vr_input_helmet_ons = vr_input_state.helmet.ons;
		vr_input_helmet_moves = vr_input_state.helmet.moves;
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			if (vr_helmet_grip(&vr_input_state.helmet, hand))
				vr_haptic(hand, moved ? 0.25f : 0.6f, moved ? 0.03f : 0.06f);
		}
	}
	/* (the grenades at the chest touched, lightly; one's trigger pulled) */
	if (vr_input_state.pouch.touches != vr_input_touches)
	{
		vr_input_touches = vr_input_state.pouch.touches;
		vr_haptic(vr_input_state.pouch.touch_hand, 0.12f, 0.02f);
	}
	if (vr_input_state.pouch.triggers != vr_input_triggers)
	{
		vr_input_triggers = vr_input_state.pouch.triggers;
		vr_haptic(vr_input_state.pouch.trigger_hand, 0.5f, 0.025f);
	}
	/* (one thrown where the weapon points: felt in the hand that let it go) */
	if (vr_input_state.aimed_throws != vr_input_aimed_throws)
	{
		vr_input_aimed_throws = vr_input_state.aimed_throws;
		vr_haptic(vr_input_state.left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT, 0.3f, 0.04f);
		platform_log("vr: a grenade thrown where the weapon points");
	}
	/* (a grenade thrown: felt in the hand that threw it) */
	if (vr_input_state.throws != vr_input_throws)
	{
		vr_input_throws = vr_input_state.throws;
		vr_haptic(vr_input_state.throw_hand, 0.3f, 0.04f);
	}
	return 1;
}

int vr_prompts(void)
{
	return vr_active() && vr_frame_get()->controllers;
}

int vr_prompt_label(int icon, char *label, unsigned int size)
{
	struct vr_input_settings settings;

	if (!vr_prompts())
		return 0;
	memset(&settings, 0, sizeof(settings));
	vr_input_bindings_read(&settings);
	return vr_input_label(&settings, vr_input_left_handed() ? VR_HAND_LEFT : VR_HAND_RIGHT, vr_frame_get()->lettered,
		icon, label, size);
}

int vr_input_left_off(void)
{
	static int worn;

	if (vr_active() && vr_frame_get()->focused)
	{
		worn = 1;
		return 0;
	}
	if (!worn)
		return 0;
	worn = 0;
	return 1;
}

struct vr_hook_hand const *vr_input_hook(int hand)
{
	return &vr_input_state.hook[hand == VR_HAND_LEFT ? VR_HAND_LEFT : VR_HAND_RIGHT];
}

void vr_input_hook_end(int hand)
{
	if (hand == VR_HAND_LEFT || hand == VR_HAND_RIGHT)
		vr_input_state.hook_ended[hand]++;
}

int vr_input_hook_worn(void)
{
	return vr_input_state.hook_worn;
}

int vr_input_talking(void)
{
	return vr_active() && vr_input_state.talking;
}

int vr_input_left_handed(void)
{
	return vr_input_state.left_handed_valid ? vr_input_state.left_handed : config_boolean("vr.left_handed");
}

/* (the game sets the motors every frame, but they change once a tick: a
pulse a tick, that lasts till a late frame's next one. A pulse again each
frame, or a longer one, runs the shots into each other) */
#define VR_RUMBLE_SECONDS 0.05f

void vr_input_rumble(float left, float right)
{
	if (!vr_input_felt.fresh)
		return;
	vr_input_felt.fresh = 0;
	vr_haptic_motors(VR_HAND_LEFT, left, VR_RUMBLE_SECONDS, vr_input_felt.frequency[VR_HAND_LEFT]);
	vr_haptic_motors(VR_HAND_RIGHT, right, VR_RUMBLE_SECONDS, vr_input_felt.frequency[VR_HAND_RIGHT]);
}

void vr_input_rumble_hands(float const body[2], float const weapon[2], float const other[2], float hands[2])
{
	float motors[VR_HAND_COUNT][2], shots[2][2];
	int pitched = config_boolean("vr.vibration_pitch");
	int hand;

	/* (a kick is the heavy motor's) */
	shots[0][0] = weapon[0] + vr_kick_next(&vr_input_felt.kicks[0]);
	shots[0][1] = weapon[1];
	shots[1][0] = other[0] + vr_kick_next(&vr_input_felt.kicks[1]);
	shots[1][1] = other[1];
	vr_rumble_hands(body, shots[0], shots[1], vr_input_left_handed(), vr_input_held_hands, motors);
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		vr_rumble_feel(motors[hand], vr_input_felt.strongest[hand], &hands[hand], &vr_input_felt.frequency[hand]);
		vr_input_felt.strongest[hand] = motors[hand][0] > motors[hand][1] ? motors[hand][0] : motors[hand][1];
		if (!pitched)
			vr_input_felt.frequency[hand] = 0.0f;
	}
	vr_input_felt.fresh = 1;
}

void vr_input_kick(int other, float translation, float rotation, float seconds)
{
	vr_kick_start(&vr_input_felt.kicks[other != 0], translation, rotation, seconds);
}

void vr_input_weapon_hands(int hands)
{
	vr_input_held_hands = hands;
}

unsigned long vr_input_shoulder_grabs(int *side, int *kind)
{
	*side = vr_input_state.shoulder_side;
	*kind = vr_input_state.shoulder_kind;
	return vr_input_state.shoulder_grabs;
}

int vr_input_shoulder_hand(void)
{
	return vr_input_state.shoulder_hand;
}

int vr_input_melee_hand(void)
{
	return vr_input_state.melee_wait > 0.0f ? vr_input_state.melee_hand : -1;
}

unsigned long vr_input_punches(int hand, float velocity[3])
{
	memcpy(velocity, vr_input_state.punch[hand], sizeof(vr_input_state.punch[hand]));
	return vr_input_state.punches[hand];
}

unsigned long vr_input_strikes(void)
{
	return vr_input_state.strikes;
}

int vr_input_fist(int hand)
{
	return vr_input_state.fist[hand].closed > 0.0f;
}

void vr_input_fist_way(int hand, float way[3])
{
	memcpy(way, vr_input_state.fist[hand].velocity, sizeof(vr_input_state.fist[hand].velocity));
}

int vr_input_stirring(int hand)
{
	static float const still[3] = { 0.0f, 0.0f, 0.0f };

	return vr_distance(vr_input_state.hand_velocity[hand], still) > VR_PUNCH_STIR || vr_input_state.swing[hand] > 0.0f ||
		vr_input_state.swing_own[hand] > 0.0f;
}

int vr_input_off_holding(int *side, float *trigger, unsigned long *transfers)
{
	*side = vr_input_state.off_side;
	*trigger = vr_input_state.off_trigger;
	*transfers = vr_input_state.off_transfers;
	return vr_input_state.off_holding;
}

unsigned long vr_input_off_released(int *side, float velocity[3])
{
	*side = vr_input_state.off_release_side;
	memcpy(velocity, vr_input_state.off_drop_velocity, sizeof(vr_input_state.off_drop_velocity));
	return vr_input_state.off_releases;
}

int vr_input_grab_pending(void)
{
	return vr_input_state.grab_pending > 0.0f;
}

int vr_input_off_take(void)
{
	return vr_input_off_taken(&vr_input_state);
}

void vr_input_hand_takes(int hand)
{
	vr_input_hand_taken(&vr_input_state, hand);
}

void vr_input_hands_bare(void)
{
	vr_input_bare(&vr_input_state);
}

unsigned long vr_input_passes(void)
{
	return vr_input_state.passes;
}

int vr_input_fore(void)
{
	return vr_input_state.fore;
}

int vr_input_weapon_held(void)
{
	return vr_input_state.hold;
}

int vr_input_at_weapon(int hand)
{
	/* (nor is one that holds a grenade or the helmet offered any) */
	if (vr_grip_taken(&vr_input_state, hand))
		return 1;
	return vr_input_state.off_on_weapon && hand == (vr_input_state.left_handed ? VR_HAND_RIGHT : VR_HAND_LEFT);
}

int vr_input_pull_armed(int hand)
{
	return hand >= 0 && hand < VR_HAND_COUNT && vr_input_state.pull_armed[hand];
}

int vr_input_swap_open(int hand)
{
	return hand >= 0 && hand < VR_HAND_COUNT && vr_input_state.swap_open[hand] > 0.0f;
}

unsigned long vr_input_grab_request(int *hand, int *pulled)
{
	*hand = vr_input_state.grab_request_hand;
	*pulled = vr_input_state.grab_request_pulled;
	return vr_input_state.grab_requests;
}

unsigned long vr_input_off_exchanges(int *side)
{
	*side = vr_input_state.off_exchange_side;
	return vr_input_state.off_exchanges;
}

unsigned long vr_input_weapon_switches(void)
{
	return vr_input_state.weapon_switches;
}

void vr_input_drop_velocity(float velocity[3])
{
	memcpy(velocity, vr_input_state.drop_velocity, sizeof(vr_input_state.drop_velocity));
}

unsigned long vr_input_throw(int hand, float velocity[3], float place[3], int *type)
{
	memcpy(velocity, vr_input_state.throw_velocity[hand], sizeof(vr_input_state.throw_velocity[hand]));
	memcpy(place, vr_input_state.throw_place[hand], sizeof(vr_input_state.throw_place[hand]));
	*type = vr_input_state.throw_type[hand];
	return vr_input_state.hand_throws[hand];
}

unsigned long vr_input_thrown(int *hand)
{
	*hand = vr_input_state.throw_hand;
	return vr_input_state.throws;
}

int vr_input_grenade(int hand, int *type, int *live, float *seconds)
{
	*type = vr_input_state.pouch.hand[hand].type;
	*live = vr_input_state.pouch.hand[hand].live;
	*seconds = vr_input_state.pouch.hand[hand].seconds;
	return vr_input_grenade_held(hand);
}

struct vr_helmet const *vr_input_helmet(void)
{
	return &vr_input_state.helmet;
}

float vr_input_hud_power(void)
{
	return !vr_active() || !vr_input_state.helmet.powered ? 1.0f : vr_input_state.helmet.power;
}

int vr_input_catch_held(int hand)
{
	return vr_input_state.caught.hand[hand].held;
}

unsigned long vr_input_catches(int hand)
{
	/* (the view has asked: from now on it says whether the grenade is there) */
	vr_input_state.caught.hand[hand].seen = vr_input_state.caught.hand[hand].held;
	return vr_input_state.caught.catches[hand];
}

unsigned long vr_input_catch_throws(int hand, float velocity[3])
{
	memcpy(velocity, vr_input_state.caught.velocity[hand], sizeof(vr_input_state.caught.velocity[hand]));
	return vr_input_state.caught.throws[hand];
}

int vr_input_grenade_passed(int hand)
{
	return vr_input_state.pouch.hand[hand].passed;
}

int vr_input_grenades_worn(void)
{
	return vr_active() && vr_input_state.grenades_worn;
}

unsigned long vr_input_grenades_back(int hand, int *type)
{
	*type = vr_input_state.pouch.hand[hand].type;
	return vr_input_state.grenades_back[hand];
}

int vr_input_grenade_held(int hand)
{
	return vr_active() && vr_input_state.grenade_held[hand];
}

int vr_input_grips_kept(void)
{
	return vr_input_kept_hands;
}

int vr_input_magazine_held(unsigned long *reloads)
{
	if (reloads)
		*reloads = vr_input_state.reloads;
	return vr_active() && vr_input_state.magazine;
}

int vr_input_reload(int role)
{
	return vr_active() && vr_input_state.reload[role];
}

int vr_input_acting(void)
{
	return vr_active() && vr_input_state.acting;
}

unsigned long vr_input_whipped(int hand)
{
	return vr_input_state.whips[hand];
}

unsigned long vr_input_action_presses(void)
{
	return vr_input_state.action_presses;
}

int vr_input_move_hand(void)
{
	struct vr_input_settings settings;

	vr_sticks_read(&settings);
	return vr_move_index(&settings);
}

float vr_input_moved_since(void)
{
	return vr_input_state.moved_turn_valid ? vr_input_move_turn - vr_input_state.moved_turn : 0.0f;
}

int vr_input_physical(void)
{
	return vr_input_state.physical;
}

float vr_input_run(void)
{
	return vr_input_state.run.scale > 1.0f ? vr_input_state.run.scale : 1.0f;
}

int vr_input_boarding(int hand)
{
	return vr_input_state.boarding[hand];
}

int vr_input_holding(void)
{
	return vr_input_state.holding;
}

void vr_input_weapon_came(void)
{
	vr_input_weapon_taken(&vr_input_state);
}

void vr_input_act(void)
{
	vr_input_state.act_seconds = VR_PRESS_SECONDS;
}

void vr_input_scope_tapped(void)
{
	vr_input_light(&vr_input_state);
}

void vr_input_aim_turn(float radians)
{
	vr_input_move_turn = radians;
}

int vr_input_standing(float *height)
{
	*height = vr_input_state.standing;
	return vr_input_state.standing_valid;
}

int vr_input_crouching(int *button)
{
	*button = vr_input_state.crouch_button;
	return vr_input_state.crouch.crouched;
}

int vr_input_stick_moving(void)
{
	return vr_input_state.stick_moving;
}

int vr_input_room_walking(void)
{
	return vr_input_state.room_walking;
}

unsigned long vr_input_view_switches(void)
{
	return vr_input_state.view_switches;
}

float vr_input_turn(void)
{
	float turn = vr_input_state.turn;

	vr_input_state.turn = 0.0f;
	return turn;
}

/* where the pointing hand meets the panel, while a menu is up */
static int vr_input_pointing(float *u, float *v)
{
	struct vr_frame const *frame;
	struct vr_hand const *hand;
	struct vr_pose panel;
	float width, height;

	if (!vr_active() || !vr_input_state.menus)
		return 0;
	frame = vr_frame_get();
	hand = &frame->hand[vr_input_state.pointer_hand];
	return frame->controllers && hand->tracked && vr_panel_pose(&panel, &width, &height) &&
		vr_ray_panel(&hand->aim, &panel, width, height, u, v);
}

int vr_input_pointer(float *u, float *v, int *clicks)
{
	*clicks = vr_input_state.clicks;
	vr_input_state.clicks = 0;
	if (!vr_input_pointing(u, v))
	{
		*clicks = 0;
		return 0;
	}
	return 1;
}

int vr_input_menus(void)
{
	return vr_input_menus_up;
}

int vr_input_pointer_shown(float *u, float *v)
{
	return vr_input_pointing(u, v);
}

int vr_input_pointer_hand(void)
{
	struct vr_frame const *frame;

	if (!vr_active() || !vr_input_state.menus)
		return -1;
	frame = vr_frame_get();
	if (!frame->controllers || !frame->hand[vr_input_state.pointer_hand].tracked)
		return -1;
	return vr_input_state.pointer_hand;
}

#endif

#endif
