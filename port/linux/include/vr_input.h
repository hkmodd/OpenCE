/*
VR_INPUT.H

The headset's controllers as the game's controller (display.vr,
port/linux/src/vr_input.c). Each frame their buttons, sticks and gestures
make an Xbox controller's state, merged into the first controller's
(xinput_sdl.c), so that the game, the menus and the player's chosen button
preset take them as they take a pad's; the main hand's stick turns the
heading (vr_view.c); and while a menu is up a hand points at its panel
(d3d8_gl.c's halo_ui_pointer_update). vr_input_update is a function of the
frame and of its own state alone, for the harness.
*/

#ifndef VR_INPUT_H
#define VR_INPUT_H

#include "halo_vr.h"
#include "vr_crouch.h"
#include "vr_jump.h"
#include "vr_run.h"
#include "vr_fist.h"
#include "vr_whip.h"
#include "vr_hook_hand.h"
#include "vr_pouch.h"
#include "vr_catch.h"
#include "vr_helmet.h"

#ifndef HALO_GLES

/* the controller's buttons, as XInput's (port/include/xdk/xdk_xbox.h) */
enum
{
	VR_PAD_DPAD_UP = 0x0001,
	VR_PAD_DPAD_DOWN = 0x0002,
	VR_PAD_DPAD_LEFT = 0x0004,
	VR_PAD_DPAD_RIGHT = 0x0008,
	VR_PAD_START = 0x0010,
	VR_PAD_BACK = 0x0020,
	VR_PAD_LEFT_THUMB = 0x0040,
	VR_PAD_RIGHT_THUMB = 0x0080,
};

/* its analog buttons, as XInput's */
enum
{
	VR_PAD_A,
	VR_PAD_B,
	VR_PAD_X,
	VR_PAD_Y,
	VR_PAD_BLACK,
	VR_PAD_WHITE,
	VR_PAD_LEFT_TRIGGER,
	VR_PAD_RIGHT_TRIGGER,
	VR_PAD_ANALOG_COUNT
};

struct vr_pad
{
	unsigned short buttons;
	unsigned char analog[VR_PAD_ANALOG_COUNT];
	/* the left stick's x and y, then the right's, as XInput's (+y up) */
	short thumb[4];
};

/* what a controller's button does in the game (vr.bindings): an action of
the keys' (controls.<action>), as the standard preset's pad button for it */
enum
{
	VR_BIND_NONE,
	VR_BIND_FIRE,
	VR_BIND_THROW_GRENADE,
	VR_BIND_JUMP,
	VR_BIND_ACTION,
	VR_BIND_MELEE,
	VR_BIND_SWITCH_WEAPON,
	VR_BIND_SWITCH_GRENADE,
	VR_BIND_FLASHLIGHT,
	VR_BIND_CROUCH,
	VR_BIND_ZOOM,
	VR_BIND_SCOREBOARD,
	/* (no pad button: the microphone, vr_input_talking) */
	VR_BIND_TALK,
	/* (nor this: the player faces ahead anew, vr_recentre) */
	VR_BIND_RECENTRE,
	VR_BIND_COUNT
};

/* what a hand, or the weapon in it, touches (vr_melee.c) */
enum
{
	VR_TOUCH_NONE,
	/* a friend, a body, a vehicle, glass that breaks */
	VR_TOUCH_ANY,
	/* a living enemy */
	VR_TOUCH_FOE
};

/* which way the moving stick's push goes (vr.move_toward) */
enum
{
	VR_MOVE_HEAD,
	VR_MOVE_HAND,
	VR_MOVE_WEAPON,
	VR_MOVE_PATH
};

/* the buttons bound, of each hand: the trigger, the grip, the lower and
upper face buttons and the stick's click; and the hands, the one that aims
(main) and the other (off) */
enum
{
	VR_CONTROL_TRIGGER,
	VR_CONTROL_GRIP,
	VR_CONTROL_LOWER,
	VR_CONTROL_UPPER,
	VR_CONTROL_CLICK,
	VR_CONTROL_COUNT
};

enum
{
	VR_ROLE_MAIN,
	VR_ROLE_OFF,
	VR_ROLE_COUNT
};

/* the reload by the weapon's own steps (vr_reload.c, vr_view.c) */
enum
{
	/* the weapon in hand has steps to reload it by */
	VR_RELOAD_HAS_STEPS = 1,
	/* the free hand has a part of it, or its grip would take one */
	VR_RELOAD_NEAR = 2,
	/* begun; the new magazine is in; the weapon is not whole and does not
	fire */
	VR_RELOAD_BEGUN = 4,
	VR_RELOAD_FED = 8,
	VR_RELOAD_DRY = 16,
	/* it has no magazine that a hand could be seen to hold (the needler, the
	flamethrower): none is taken at the hip, a whip reloads it */
	VR_RELOAD_WHIPPED = 32,
	/* its pump has to be worked before it fires (vr.pump): by the second
	hand, a whip or the reload's button; it was, and the game's own time
	between two shots is not over yet */
	VR_RELOAD_PUMP = 64,
	VR_RELOAD_WAITS = 128
};
/* `can_reload` of a weapon with nothing left in it */
#define VR_RELOAD_EMPTY 2

struct vr_input_settings
{
	/* the left hand aims and fires, and the right moves (until the hands
	swap the weapon) */
	int left_handed;
	/* the stick that moves (vr.move_stick): 0 the hand's that does not aim, or
	1 plus a hand (VR_HAND_); the other's turns, and each takes its click
	along, not the face buttons */
	int move_stick;
	/* each hand's buttons' actions (vr_input_bindings_parse) */
	unsigned char bindings[VR_ROLE_COUNT][VR_CONTROL_COUNT];
	/* the free hand takes a magazine at the hip and brings it to the weapon
	(vr.reload_gesture), and the weapon in the hand has one to take
	(vr_view.c: not full, some left, not reloading; VR_RELOAD_EMPTY as said) */
	int reload_gesture;
	int can_reload[VR_ROLE_COUNT];
	/* its own steps (VR_RELOAD_), and how often the hands have begun them */
	int reload;
	unsigned long reload_presses;
	/* the weapons are kept at the hips, and the magazines over the shoulders
	(vr.holsters "hips"); else the other way round */
	int hip_holsters;
	/* the off hand's trigger pressed at the helmet talks (audio.voice_chat
	push to talk, with the gestures) */
	int talk_gesture;
	/* the main hand's stick turns by this a push (radians), or, at 0,
	smoothly at turn_rate (radians a second) */
	float snap_angle;
	float turn_rate;
	/* the hands' and head's motions: a punch is a melee attack, the off
	hand's grip at the head its action (the flashlight), with the palms
	together it swaps the hands, the head lowered a crouch */
	int gestures;
	/* the head's yaw from the aiming hand's (radians to the left): the off
	stick moves where the head faces, the game's facing being the hand's */
	float move_turn;
	/* which way the moving stick's push goes (vr.move_toward): where the
	head faces, where the hand on that stick points, where the weapon does,
	the game's own facing, or along the way it began, which a look aside
	leaves and the head turned for longer takes along */
	int move_toward;
	/* the player's own body stands in the world, in no seat (vr_view.c), and
	a press of the crouch's button crouches till another (vr.crouch_toggle) */
	int walking;
	int crouch_toggle;
	/* how fast a hand must strike, metres a second (vr.punch); what each
	touches (VR_TOUCH_: vr_view.c, vr_melee.c), where along its weapon
	(metres from the grip, toward the muzzle), and the way its weapon
	strikes (from the head: x right, y up, z back) */
	float punch_speed;
	int touching[VR_HAND_COUNT];
	float touch_along[VR_HAND_COUNT];
	float strike_way[VR_HAND_COUNT][3];
	/* a closed fist's punch is its own blow, as hard as it is fast, and not
	the game's melee (vr_punch.c: this machine decides what it does) */
	int fists;
	/* each hand holds the energy sword, whose trigger fires nothing */
	int blade[VR_HAND_COUNT];
	/* in a seat (vr.vehicle_aim "stick"): the main hand's stick is the
	pad's right stick, not a turn */
	int seat_stick;
	/* a driver steered by the off stick (vr.vehicle_steering "drive"): its
	sideways push turns the facing (vr_view.c), its forward push is the
	throttle, and the pad's left stick has no sideways (no strafing) */
	int drive;
	/* a gunner's seat aimed by its handles (vr_turret.c): the grips hold
	them, pressing nothing and making no gesture; and the hands that do, a
	bit for each: their triggers are the gun's */
	int handles;
	int turret;
	/* the hands that hold a wheel (vr_wheel.c), a bit for each: their
	triggers are the pedals */
	int wheel;
	/* the hands that hold a vehicle's sticks (vr_wheel.c), a bit for each:
	their triggers fire, and the moving stick's push is the pad's left stick */
	int sticks;
	float stick_push[2];
	/* the hands at the scope's lamp, or on the fore-end of a weapon whose
	scope the eye is at (vr_scope.c), a bit for each: their triggers are its */
	int scope;
	/* in a seat with a view of the game's own behind it (vr_view.c): the
	move hand's stick click switches between that view and the seat's, and
	presses nothing */
	int seat_switch;
	/* a tank's driver with a hatch (vr_view.c): the switch button moves it
	(vr_input_weapon_switches) and presses nothing */
	int hatch;
	/* room scale (vr.roomscale), on foot: how far the head has stepped from
	where the body stands (LOCAL x and z, metres), which the body walks
	after while the off stick is still */
	int room;
	float room_offset[2];
	/* the weapon's barrel from the grip pose's pointing (vr.aim_pitch,
	radians, up positive); the weapon in the hand that both may hold (0:
	none, or each hand has its own), whichever it is, and where the other
	hand holds it: its palm from the main hand's, along the aim (x right, y
	up, -z ahead, metres), as the game's own animations hold it (vr_view.c) */
	float aim_pitch;
	int weapon;
	float off_place[3];
	/* where that weapon's handle is as it is drawn (LOCAL space), for the
	hand that let go of it to take it again (vr_view.c) */
	int handle_known;
	float handle[3];
	/* a grenade is thrown with the arm (vr.throw_gesture): its button held
	takes it, let go in a swing throws it, let go otherwise keeps it; with
	both hands on the weapon, pressed, it throws where the weapon points; and
	whether the player has one (vr_view.c) */
	int throw_gesture;
	/* a real jump is the game's (vr.jump_gesture; vr_jump.c) */
	int jump_gesture;
	/* the arms' swing runs (vr.run_gesture, where the game lets it; vr_run.c) */
	int run_gesture;
	/* a hand closed on nothing fires the grappling hook (vr.hook, where the
	game lets it: vr_hook.c) */
	int hook;
	/* the helmet comes off by both hands (vr.helmet, and the body has one:
	vr_view.c) */
	int helmet;
	/* the grenades left of the kind chosen, that kind, and the ones of the
	other (vr_view.c) */
	int grenades;
	int grenade_type;
	int grenades_other;
	/* the weapon is put away, the hands bare (vr_view.c): it neither fires
	nor zooms */
	int bare_hands;
	/* a weapon lies within each hand's reach (vr_view.c): the hand's grip
	pressed there takes it */
	int grab_reach[VR_HAND_COUNT];
	/* a vehicle's wheel, handles or seat, which the player may take, lies
	within each hand's reach (vr_view.c): the hand's grip there gets in */
	int board_reach[VR_HAND_COUNT];
	/* and on a vehicle that a foe drives (vr_board.c): its grip is that's alone */
	int board_hold[VR_HAND_COUNT];
	/* ... and has hold of its driver, to pull him off: no fist's blow */
	int board_pull[VR_HAND_COUNT];
	/* ... or, the weapons in their places, each empty hand points at one
	further off (vr_view.c): its grip pressed then the hand flicked takes
	it, pulled (vr_input_grab_request) */
	int pull_target[VR_HAND_COUNT];
	/* ... or a live grenade is at the hand, to catch, and the one it caught is
	no more (vr.catch, vr_catch_live.c) */
	int catch_reach[VR_HAND_COUNT], catch_gone[VR_HAND_COUNT];
	/* ... or a hand that holds one is over another on the ground, within its
	reach or pointed at (vr_view.c): opened and closed there, it takes that
	one and lays its own down in its place */
	int swap_target[VR_HAND_COUNT];
	/* the hands hold as hands do (vr.hands "physical", with the gestures):
	the weapon held by its grip, let go put back at its shoulder; and a
	press of the grip holds, another lets go (vr.grip_toggle) */
	int physical;
	int grip_toggle;
	/* the player is on foot, the weapon in the hand (vr_view.c): in a seat
	the hands hold as the game's */
	int on_foot;
	/* the player sits in a vehicle's seat (vr_view.c): the grenade's button
	is the seat's secondary trigger (the Scorpion's machine gun, the
	Banshee's fuel rod), held as a pad's, never thrown with the arm */
	int seated;
	/* each shoulder (VR_HAND_LEFT, VR_HAND_RIGHT) keeps a weapon not in the
	hand, for a grip there to draw (vr_view.c) */
	int shoulder_full[VR_HAND_COUNT];
	/* another's server, by no VR rules: the unit crouches with the head only
	where the eyes see little more than its own (vr_crouch.h) */
	int fair;
	/* the game plays by a VR server's rules (vr_rules_active): the weapon
	let go at no shoulder falls, thrown as the hand moved */
	int drop;
	/* ... and the other hand may hold a weapon of its own (dual_wield.c) */
	int dual;
	/* ... with the hands as they hold, the weapons in their places
	(vr_view.c's): an empty hand's grip asks for the weapon within its
	reach (vr_input_grab_request), the game's action never pressed for it;
	a weapon let go at a shoulder that keeps another is exchanged for it,
	which the hand then holds; the switch button is the main hand's
	exchange (vr_input_weapon_switches) and presses nothing */
	int places;
};

struct vr_input
{
	/* the left hand holds the weapon and aims: the setting's (as it was last
	read), until the hands pass the weapon between them; and how many times
	they have (the buttons stay on their controllers, the setting's: only
	the trigger and the grip go with the weapon) */
	int left_handed;
	int setting_left_handed;
	int left_handed_valid;
	unsigned long swaps;
	/* each hand's buttons in the last frame */
	unsigned long held[VR_HAND_COUNT];
	/* the player was out of a seat when last seen; the hands (1 << hand) whose
	trigger was closed as a seat took them, and has not opened since: it was
	for what the hand did before, not for the seat's guns */
	int walked;
	int seat_closed;
	/* the menu button: how long it has been held, and whether that was long
	enough for Back; Start's press after a short one, in seconds left */
	float menu_seconds;
	int menu_long;
	float start_seconds;
	/* the stick pushed far enough to snap, not yet let back */
	int snapped;
	/* the crouch's button left it crouched (the settings' crouch_toggle) */
	int crouch_on;
	/* the presses of the recentre's button */
	unsigned long recentre_presses;
	/* the yaw the moving hand last pointed at, LOCAL's (it points up or down:
	kept), and whether it has */
	float move_yaw;
	/* the turn of the weapon from the head that the moving stick was turned
	by (the settings' move_turn; not toward the weapon) */
	float moved_turn;
	int moved_turn_valid;
	int move_yaw_valid;
	/* the way the walk goes (LOCAL's yaw, to the left), as the stick was pushed
	and as the head took it along since, and for how long the head has looked
	away from it (seconds: vr.move_toward's "path") */
	float path_yaw, path_away;
	int path_valid;
	/* the frame's recentres as last seen: the hands' places before another
	are in another space */
	unsigned long places_recentres;
	/* this frame's turn, radians to the left */
	float turn;
	/* the melee's press and the time until another, the press of the off
	grip's action at the head, in seconds */
	float melee_seconds, melee_wait, tap_seconds;
	/* the action, pressed by a hand on a switch (vr_input_act) */
	float act_seconds;
	/* the light pressed by a finger on the scope, for this much longer; and
	for how long the grip at the head presses none */
	float light_seconds, light_wait;
	/* the hand that punched last (VR_HAND_LEFT or VR_HAND_RIGHT, the main's
	when both did; -1: none): its strike, vr_input_melee_hand */
	int melee_hand;
	/* the strikes by hand so far; for how long each hand's swing is still one
	(seconds): one fast enough, and one of the weapon's own way, fast enough
	for a foe; the hand struck, and has not drawn back since */
	unsigned long strikes;
	float swing[VR_HAND_COUNT], swing_own[VR_HAND_COUNT];
	/* ... how far each hand's motion has gone since it was still, its longest
	frame's (metres), and how long the hand has not been seen (seconds) */
	float swing_path[VR_HAND_COUNT], swing_step[VR_HAND_COUNT], unseen[VR_HAND_COUNT];
	int struck[VR_HAND_COUNT];
	/* each closed fist (vr_fist.c), its punches so far, and the last's
	velocity at its fastest (LOCAL's axes, metres a second) */
	struct vr_fist fist[VR_HAND_COUNT];
	unsigned long punches[VR_HAND_COUNT];
	float punch[VR_HAND_COUNT][3];
	/* the main grip was pressed at a shoulder: weapons, not a melee; how
	many times, and the last's shoulder (VR_HAND_LEFT or VR_HAND_RIGHT, the
	head's sides) */
	int holster;
	unsigned long shoulder_grabs;
	int shoulder_side;
	int shoulder_kind;
	/* ... and the hand that did it (the main one then, or the other that
	drew and so became it) */
	int shoulder_hand;
	/* the hands as they hold (settings' physical, as last updated): the
	main hand holds the weapon, by its grip (letting go, it lets go of it:
	a weapon that came to the hand otherwise is held until its grip is
	pressed and let go); the other hand holds it too; the other hand's
	last position (its punch) */
	int physical;
	int holding;
	int gripped;
	int supporting;
	int off_at_weapon;
	/* how both hands hold the weapon (VR_HELD_*: vr_two_hands), and which
	weapon; how they did as the other hand's grip let go, which closed again
	within hold_again (seconds), still there (hold_from, from the main hand),
	holds it on */
	int hold;
	int hold_weapon;
	int hold_was;
	float hold_again;
	float hold_from[3];
	/* by a VR server's rules the other hand holds a weapon of its own,
	drawn from a shoulder (dual_wield.c): which, its trigger (0 to 1), and
	the times its weapon went to the main hand as the main one let go */
	int off_holding;
	int off_side;
	float off_trigger;
	unsigned long off_transfers;
	/* ... the times it let go of its weapon, and the last time's shoulder
	(a free one it was let go at, which keeps it; -1: none, it falls,
	thrown with the hand's velocity then) */
	unsigned long off_releases;
	int off_release_side;
	float off_drop_velocity[3];
	/* ... by its grip (as the main hand's: one that came to it otherwise
	is held until its grip is pressed and let go); and, the weapons in
	their places, the times it let go of its weapon at a shoulder that
	keeps another, exchanged for it, and the last time's shoulder */
	int off_gripped;
	/* updates left to take the weapon's hand, seen again, as one not seen
	(settings->on_foot follows with the next frame drawn) */
	int main_unseen;
	unsigned long off_exchanges;
	int off_exchange_side;
	/* each hand's grip took a weapon within its reach: the action held
	while it is held there, VR_GRAB_SECONDS at most, and for how long; the
	last hand to take one, and the seconds since (a weapon that comes to
	the player then goes to that hand) */
	int grabbing[VR_HAND_COUNT];
	float grab_seconds[VR_HAND_COUNT];
	int grab_hand;
	float grab_pending;
	/* each hand's grip pressed to get in a vehicle, held on since: it takes
	hold of the wheel once there (vr_wheel.c) */
	int boarding[VR_HAND_COUNT];
	/* the weapons in their places (the settings' places, as last updated):
	the weapons asked for by a hand's grip, and the last one's hand; the
	switch button's presses */
	int places;
	unsigned long grab_requests;
	int grab_request_hand;
	int grab_request_pulled;
	/* a grip just closed on nothing, the seconds left for a weapon to come
	under the hand; and one that closed on a pull, held on since: it takes no
	hold of the weapon in the other hand meanwhile */
	float grab_early[VR_HAND_COUNT];
	int pull_closed[VR_HAND_COUNT];
	/* the other hand on the weapon in hand itself, not only where its grip
	would hold it (off_at_weapon) */
	int off_on_weapon;
	unsigned long weapon_switches;
	/* the pull: each hand's grip pressed pointing at a weapon (armed), the
	seconds since, the hand's distance from the head then and last and how
	fast it falls (metres a second), its pointing's last pitch (radians, up
	positive) and how fast that rises (radians a second) */
	int pull_armed[VR_HAND_COUNT];
	float pull_seconds[VR_HAND_COUNT];
	float pull_start[VR_HAND_COUNT];
	float pull_distance[VR_HAND_COUNT];
	float pull_speed[VR_HAND_COUNT];
	float pull_pitch[VR_HAND_COUNT];
	float pull_turn[VR_HAND_COUNT];
	/* the grenade's throw (vr.throw_gesture): what each hand holds one by
	(VR_GRENADE_*, vr_pouch.h, and the chest they are taken from), and how
	many were taken, the last by which; where each hand's swing began; the
	throw's press in seconds, the throws and the last hand to throw, and the
	ones thrown where the weapon points, both hands on it */
	int grenade_held[VR_HAND_COUNT];
	struct vr_pouch pouch;
	/* the live ones the hands caught (vr_catch.c) */
	struct vr_catch caught;
	/* the helmet, on the head or off it (vr_helmet.c) */
	struct vr_helmet helmet;
	/* they hang on the chest: a hand could take one there */
	int grenades_worn;
	unsigned long grenades_taken;
	int grenade_hand;
	float throw_from[VR_HAND_COUNT][3];
	int throw_from_valid[VR_HAND_COUNT];
	float throw_seconds;
	unsigned long throws;
	int throw_hand;
	unsigned long aimed_throws;
	/* each hand's smoothed velocity at its fastest of late in a swing, and
	that speed (falling by VR_THROW_FALL a second); each hand's throws, its
	last one's velocity (metres a second), its place as it let go (LOCAL's)
	and the kind; the ones each hand gave back, not thrown; while a hand holds
	a grenade and a moment after, the seconds left in which no punch strikes */
	float throw_peak[VR_HAND_COUNT][3];
	float throw_peak_speed[VR_HAND_COUNT];
	unsigned long hand_throws[VR_HAND_COUNT];
	float throw_velocity[VR_HAND_COUNT][3];
	float throw_place[VR_HAND_COUNT][3];
	int throw_type[VR_HAND_COUNT];
	unsigned long grenades_back[VR_HAND_COUNT];
	float punch_calm;
	/* what was left of it as each hand's button took its grenade */
	float clench_calm[VR_HAND_COUNT];
	/* each hand's velocity of late (metres a second, LOCAL's axes, its
	frames' over VR_DROP_SMOOTH seconds) and last place; the velocity of
	the hand that last let the weapon fall (VR_SHOULDER_DROP) */
	float hand_velocity[VR_HAND_COUNT][3];
	/* ... and this frame's alone, for a punch */
	float hand_moving[VR_HAND_COUNT][3];
	/* where each hand points, and how that changes a second, of late and
	this frame: what a metre along its weapon moves more than the hand */
	float hand_ahead[VR_HAND_COUNT][3];
	float hand_turned[VR_HAND_COUNT][3], hand_turning[VR_HAND_COUNT][3];
	/* a weapon let go by a hand nearly still: the seconds until it falls */
	float let_go_wait[VR_HAND_COUNT];
	/* ... over another weapon: the seconds it has been open (0: not so) */
	float swap_open[VR_HAND_COUNT];
	float hand_place[VR_HAND_COUNT][3];
	int hand_place_valid[VR_HAND_COUNT];
	float drop_velocity[3];
	/* the off grip took the weapon at the main hand: the weapon goes to it
	if the main hand pulls away from it while it holds on (a hand-over);
	for how long, and where both hands were as it took it */
	int handover;
	float handover_seconds;
	float handover_main[3], handover_off[3];
	/* the head's height standing (as the runtime last recentred, or higher
	since for a while: `risen`, for `risen_seconds`), and the crouch it
	makes; the crouch's button held, or left on (crouch_on) */
	float standing;
	int standing_valid;
	float risen, risen_seconds;
	unsigned long recentres;
	struct vr_crouch crouch;
	int crouch_button;
	/* the player's jumps: the head followed, how many, and the button's
	press in seconds left */
	struct vr_jump jump;
	unsigned long jumps;
	float jump_seconds;
	/* the run by the arms, and the way the player faces, along the floor (x,
	z), slow enough that a look aside is no swing */
	struct vr_run run;
	float run_ahead[2];
	/* each hand's grappling hook, and how often the game ended one */
	struct vr_hook_hand hook[VR_HAND_COUNT];
	unsigned long hook_ended[VR_HAND_COUNT];
	/* the triggers pulled for a hook and not let go yet, a bit a hand */
	int hook_pulled;
	/* the launchers are on the arms */
	int hook_worn;
	/* the menus: the hand that points, and its trigger's clicks since the
	menus last read them */
	int pointer_hand;
	int clicks;
	int menus;
	/* the body walks after the head this frame (room scale) */
	int room_walking;
	/* the off stick is pushed (past VR_ROOM_STILL) on foot */
	int stick_moving;
	/* the microphone's button held (VR_BIND_TALK), or the trigger pressed at
	the helmet still held (which then does nothing else) */
	int talking;
	int talk_at_helmet;
	/* the triggers pulled at a scope and not let go yet, a bit a hand */
	int scope_pulled;
	/* the session was not focused last frame (vr_input_update) */
	int unfocused;
	/* the free hand holds a magazine (taken at the hip, its grip held);
	the press of the reload it became, and how many of each so far */
	int magazine;
	/* ... and for how long it has not been sure of it (seconds) */
	float magazine_unsure;
	float reload_seconds[VR_ROLE_COUNT];
	unsigned long magazines_taken, reloads;
	/* the reloads the hands have begun on the weapon itself (the settings') */
	unsigned long reload_presses;
	/* each hand's turns of late, how much the two swing one against the other,
	the hands' weapons and blows as they were, no whip for so long (seconds),
	and the reloads by a whip so far */
	struct vr_whip whip[VR_HAND_COUNT];
	float whip_against, whip_calm;
	int whip_held;
	unsigned long whip_weapon, whip_strikes;
	/* the presses of the main hand's action (the reload's button) so far; a
	pull of the trigger while the weapon only waits is kept for so long yet
	(seconds) */
	unsigned long action_presses;
	float fire_kept;
	unsigned long whips[VR_HAND_COUNT];
	/* this frame's reloads, each hand's own weapon's (vr_input_reload) */
	int reload[VR_ROLE_COUNT];
	/* the hand on the weapon's handle opened and the other, on its fore-end,
	keeps it (the main hand now), and which weapon; it does not fire so */
	int fore, fore_weapon;
	/* the main hand's grip opened, or never closed, on a weapon the other
	holds too, and its finger alone, on the trigger, has it still: which
	weapon, 0 none; and that the hand took it so, and may lie on it still
	(its thumb on the controller) with the finger off */
	int finger_weapon, finger_took;
	/* the main hand has the weapon since it was passed to it, no closer
	than it held it as the other hand (vr_input_kept) */
	int passed;
	/* the times the weapon was left in the other hand or taken back from it
	(vr_input_passes) */
	unsigned long passes;
	/* the action held that reloads nothing: under the other hand while it
	holds a weapon, or with no hand on the weapon's handle (vr_input_acting) */
	int acting;
	/* the move hand's clicks that switched a seat's view (the settings'
	seat_switch), for vr_view.c to take */
	unsigned long view_switches;
};

/* the rate of `rates` nearest `wanted`; 0 (no preference) for none wanted or
none listed */
float vr_nearest_refresh_rate(const float *rates, unsigned long count, float wanted);

/* a trackpad's click as a button (a Vive's and a Windows Mixed Reality's
controllers have no two face buttons): with the finger `y` up the pad (-1 to
1), the upper one at its top, the lower one at its bottom, `middle` (a
VR_BUTTON_ bit) between; from `was`, what the click was in the frame before,
which it stays till let go, wherever the finger slides. 0: not pressed */
unsigned long vr_trackpad_button(int pressed, float y, unsigned long middle, unsigned long was);

/* the pad of this frame's controllers; `menus` while a menu is up, and the
seconds since the last frame */
void vr_input_update(struct vr_input *input, struct vr_frame const *frame, struct vr_input_settings const *settings,
	int menus, float seconds, struct vr_pad *pad);

/* a weapon came to the player's hand (vr_view.c): one a hand's grip took
just now goes to that hand, which then aims; with the hands as they hold,
the main hand holds it */
void vr_input_weapon_taken(struct vr_input *input);
/* the weapons in their places (vr_view.c, as vr_input_off_take,
vr_input_hand_takes and vr_input_hands_bare say) */
int vr_input_off_taken(struct vr_input *input);
void vr_input_hand_taken(struct vr_input *input, int hand);
void vr_input_bare(struct vr_input *input);

/* what a grip did at a shoulder (vr_input's shoulder_kind): pressed there
(vr.hands "game": vr_view.c puts the weapon away or draws one), drew the
weapon kept there, or let the weapon go there (or, at no shoulder, back to
the one that keeps it), or at no shoulder let it fall (a VR server's
rules: vr_input_drop_velocity), or, the weapons in their places, let it go
at a shoulder that keeps another, exchanged for it */
enum
{
	VR_SHOULDER_PRESS,
	VR_SHOULDER_DRAW,
	VR_SHOULDER_PUT,
	VR_SHOULDER_DROP,
	VR_SHOULDER_EXCHANGE
};

/* each hand's buttons' actions: the defaults (the table of vr_input.c), with
each item of `text` in place of its default ("main.lower=action
off.click=none": the hand, the button, the action, separated by spaces,
commas or semicolons); the count of items not understood, which are left
out */
int vr_input_bindings_parse(char const *text, unsigned char bindings[VR_ROLE_COUNT][VR_CONTROL_COUNT]);

/* what a prompt's icon is on the controllers (vr_prompt_label), by the
settings' buttons, their hands (left_handed) and gestures, the hand that
holds the weapon (weapon_hand: the triggers' and the grips'), and whether
the buttons are lettered (struct vr_frame) */
int vr_input_label(struct vr_input_settings const *settings, int weapon_hand, int lettered, int icon, char *label,
	unsigned int size);

/* where `position` (LOCAL's) is from the head along its yaw, in metres:
to its right, up and back (0: the head looks straight up or down) */
int vr_input_from_head(struct vr_frame const *frame, float const position[3], float out[3]);

/* where a hand points a weapon: its aim pose (the runtime's pointing ray
for the controller; the grip pose's -z runs along the handle, 60 degrees
above it on a Touch controller), its barrel turned `pitch` up (radians)
about the aim's x */
void vr_hand_pointing(struct vr_hand const *hand, float pitch, float orientation[4]);

/* how the hands hold the weapon in hand: the main one alone; the other
supporting it beside or under the main hand, the weapon pointing as that
points; or by its fore-end, the weapon lying from hand to hand */
enum
{
	VR_HELD_ONE,
	VR_HELD_SUPPORT,
	VR_HELD_BOTH
};

/* where the weapon points while it is held (vr_held_aim), from frame to
frame: how it is held and since when; its turn from the main hand's
pointing, kept while the other hand cannot say (not tracked, or past the
main hand); the other hand's pointing from the main one's as it took hold;
and the aim it comes from, so that it does not jump as a hand takes hold or
lets go */
struct vr_held_aim
{
	int valid;
	unsigned long frame;
	int held;
	int followed;
	int offset_valid;
	float offset[4];
	float turn[4];
	float from[4];
	float ease;
	float aim[4];
	struct vr_steady steady;
};

/* the weapon's orientation held as `held` (VR_HELD_*), `place` where the
other hand holds it (struct vr_input_settings' off_place). By its fore-end
it is turned, the shortest way from where the main hand points, until that
place is toward the other hand: any way the two hands turn it. Supported,
it points between the two hands' turns, steadied, less by the other hand
the more that turns away. Once a frame, however often it is asked for */
void vr_held_aim(struct vr_held_aim *aim, struct vr_frame const *frame, int left_handed, int held,
	float const place[3], float pitch, float orientation[4]);

/* each hand's motors (0 to 1: the left, heavy, and the right, light) for
the game's: `held` has a bit for each hand that holds the weapon (0: the
weapon's hand alone). The body's (hits, blasts) a hand on the weapon feels
both, a free one the heavy; the weapon in hand's shots the hands on it
feel; the other hand's weapon's shots that hand */
void vr_rumble_hands(float const body[2], float const weapon[2], float const other[2], int left_handed, int held,
	float motors[VR_HAND_COUNT][2]);

/* a controller has one motor: as strong as the stronger of the two, and
as low as the heavy one's share of them (Hz). Fading from `previous` (the
tick before's stronger motor), it fades faster than they do, so that an
automatic weapon's shots are felt one by one */
void vr_rumble_feel(float const motors[2], float previous, float *amplitude, float *frequency);

/* what a hand's controller is asked to play. A runtime plays one vibration
at a time, a new one in place of the last: a light tick would cut a shot
short. Each asked for is kept with its end (seconds, any clock's); the
strongest plays, and once it ends the strongest of what is left of the
others */
#define VR_HAPTIC_VOICES 6
struct vr_haptic_mix
{
	struct vr_haptic_voice
	{
		float amplitude;
		float frequency;
		double end;
	} voices[VR_HAPTIC_VOICES], motors;
	/* the voice playing, as it was sent (`end` 0: none) */
	float amplitude;
	float frequency;
	double end;
};

/* the game's motors, a voice of their own: each tick's in place of the
last one's, a weaker one too, or none */
void vr_haptic_mix_motors(struct vr_haptic_mix *mix, double now, float amplitude, float seconds, float frequency);
/* another asked for, now */
void vr_haptic_mix_add(struct vr_haptic_mix *mix, double now, float amplitude, float seconds, float frequency);
/* what to send the controller now, 0 if what it plays is right: each frame,
and after each add */
int vr_haptic_mix_next(struct vr_haptic_mix *mix, double now, float *amplitude, float *seconds, float *frequency);

/* a shot's kick, felt in the hand for the camera's that a headset's view
is spared: its strength when it starts and how long it lasts (seconds) */
struct vr_kick
{
	float strength;
	float seconds;
	float elapsed;
};

/* a kick for a shot whose damage effect shakes the camera so far (world
units, radians) for so long: a stronger one still felt is kept */
void vr_kick_start(struct vr_kick *kick, float translation, float rotation, float seconds);
/* this tick's strength (0 to 1), and on to the next */
float vr_kick_next(struct vr_kick *kick);

/* where a hand's ray (its aim pose, -z along the ray) meets a panel (width
by height metres, centred on `panel`, its face toward +z), as fractions of
the panel from its top left: 1 if it does */
int vr_ray_panel(struct vr_pose const *aim, struct vr_pose const *panel, float width, float height, float *u,
	float *v);

/* ---------- the game's (vr_input.c's state) */

/* xinput_sdl.c: the controllers' pad for the first controller, once a
frame; 0 (pad untouched) while the session is not running or has no
controllers */
int vr_input_gamepad(struct vr_pad *pad, int menus);
/* xinput_sdl.c's halo_push_to_talk_held: the controllers' talk held */
int vr_input_talking(void);
/* xinput_sdl.c's XInputSetState: the first controller's rumble, each
motor's speed 0 to 1, felt in the hand on its side (the game's motors as
vr_input_rumble_hands made them) */
void vr_input_rumble(float left, float right);
/* vr_view.c (player_rumble.c's): the left and the right controllers'
vibration for the game's motors' speeds (the left and the right, 0 to 1)
of the body's impulses, of the weapon in hand's shots and of the other
hand's weapon's, as this frame holds the weapons (vr_rumble_hands), once a
tick */
void vr_input_rumble_hands(float const body[2], float const weapon[2], float const other[2], float hands[2]);
/* vr_view.c (player_rumble.c's): a shot of the weapon in hand (0) or the
other hand's (1) kicks (vr_kick_start) */
void vr_input_kick(int other, float translation, float rotation, float seconds);
/* vr_view.c: the left hand holds the weapon and aims (vr.left_handed, or
the weapon passed to it) */
int vr_input_left_handed(void);
/* vr_view.c: the hands that hold the weapon that fires, a bit for each (a
mounted gun's grips and a vehicle's sticks too), 0 the weapon's hand alone
(the rumble) */
void vr_input_weapon_hands(int hands);
/* vr_view.c: what grips did at the shoulders (vr.gestures), how many
times, and the last's: its shoulder (VR_HAND_LEFT or VR_HAND_RIGHT; -1 for a
weapon let go at none) and kind (VR_SHOULDER_*) */
unsigned long vr_input_shoulder_grabs(int *side, int *kind);
/* vr_view.c: the hand that did the last of them */
int vr_input_shoulder_hand(void);
/* vr_view.c: the velocity the weapon last let fall was thrown with
(metres a second, LOCAL's axes) */
void vr_input_drop_velocity(float velocity[3]);
/* vr_view.c: the hand (VR_HAND_LEFT or VR_HAND_RIGHT) holds a grenade
(vr.throw_gesture); its kind, whether it was made live, and the seconds since
it was taken; and how many the hand has given back, and the last's kind */
int vr_input_grenade_held(int hand);
int vr_input_grenade(int hand, int *type, int *live, float *seconds);
unsigned long vr_input_grenades_back(int hand, int *type);
/* ... whether the hand's came from the other one; and whether the hands take
them from the chest at all (vr_pouch.c) */
int vr_input_grenade_passed(int hand);
/* vr_view.c, vr_openxr.c: the helmet, and the power the HUD has, 0 (the
helmet is off) to 1 */
struct vr_helmet const *vr_input_helmet(void);
float vr_input_hud_power(void);
int vr_input_grenades_worn(void);
/* vr_catch_live.c: a hand holds a live grenade; how many it caught, and how
many it threw back, with the last's velocity (metres a second, LOCAL's axes) */
int vr_input_catch_held(int hand);
unsigned long vr_input_catches(int hand);
unsigned long vr_input_catch_throws(int hand, float velocity[3]);
/* the free hand holds a magazine, and how many it has brought to a weapon
(unless NULL), for vr_view.c */
int vr_input_magazine_held(unsigned long *reloads);
/* the reload held for the weapon in the main hand (VR_ROLE_MAIN: by a
gesture, xinput_sdl.c gives it the game as the keyboard's reload key) or in
the other (VR_ROLE_OFF: dual_wield.c's), or by the button under that hand
with a weapon in each */
int vr_input_reload(int role);
/* the action held that reloads nothing in the main hand (xinput_sdl.c gives
it the game as the keyboard's action key) */
int vr_input_acting(void);
/* vr_view.c: a hand's punches with the fist so far, and the last's velocity
(LOCAL's axes, metres a second) */
unsigned long vr_input_punches(int hand, float velocity[3]);
/* how many times a hand has whipped its weapon, with one in each */
unsigned long vr_input_whipped(int hand);
/* ... and the presses of the action so far, which reloads */
unsigned long vr_input_action_presses(void);
/* vr_view.c: the grenades a hand has thrown with the arm
(vr.throw_gesture), how many, and the last's velocity (metres a second,
LOCAL's axes), the place of the hand as it let go (LOCAL's) and its kind; and
both hands' together, with the last to throw */
unsigned long vr_input_throw(int hand, float velocity[3], float place[3], int *type);
unsigned long vr_input_thrown(int *hand);
/* vr_view.c: the hand whose stick moves (the settings': it stays
there whichever hand holds the weapon) */
int vr_input_move_hand(void);
/* vr_view.c: the hand whose punch strikes now (until another may: the
melee's key frame comes after the punch), -1 for none (no punch, the
melee's button) */
int vr_input_melee_hand(void);
/* vr_view.c: the strikes by hand so far, each by vr_input_melee_hand's hand;
and whether the hand moves enough to strike soon (what it touches matters) */
unsigned long vr_input_strikes(void);
int vr_input_stirring(int hand);
/* how the closed fist goes now (metres a second, LOCAL's axes; none: 0) */
void vr_input_fist_way(int hand, float way[3]);
/* ... and is a closed fist (vr.fists), whose blows wait for no melee */
int vr_input_fist(int hand);
/* vr_view.c: the other hand holds a weapon of its own (dual_wield.c): the
shoulder it drew it from, its trigger, and the times it went to the main
hand */
int vr_input_off_holding(int *side, float *trigger, unsigned long *transfers);
/* vr_view.c: the times the other hand let go of its weapon, and the last
time's: the free shoulder that keeps it (-1: none, it falls) and the
velocity it is thrown with (metres a second, LOCAL's axes) */
unsigned long vr_input_off_released(int *side, float velocity[3]);
/* vr_view.c: a hand took a weapon from the ground, which is still to come
to it (vr_input_weapon_came) */
int vr_input_grab_pending(void);
/* vr_view.c, the weapons in their places: the other hand holds a weapon
of its own (dual_wield.c), by its grip if that is held; 0 if it cannot
(the main hand holds none, or it holds one) */
int vr_input_off_take(void);
/* vr_view.c, the weapons in their places: the weapon comes to the hand,
which is then the main one, holding it (by its grip if that is held) */
void vr_input_hand_takes(int hand);
/* vr_view.c, the weapons in their places: the main hand holds no weapon */
void vr_input_hands_bare(void);
/* vr_view.c, the weapons in their places: the weapons the hands' grips
asked for, how many, and the last one's hand and whether it was pulled
from afar */
unsigned long vr_input_grab_request(int *hand, int *pulled);
/* vr_view.c: the hand, holding a weapon by its grip, has opened over another
on the ground: closed again it takes that one (the settings' swap_target) */
int vr_input_swap_open(int hand);
/* vr_view.c: how the hands hold the weapon in hand (VR_HELD_*) */
int vr_input_weapon_held(void);
/* vr_view.c: the hand is the other, on the weapon in hand, not to take
another */
int vr_input_at_weapon(int hand);
/* vr_view.c: the hand's grip is armed to pull the weapon it points at */
int vr_input_pull_armed(int hand);
/* vr_view.c, the weapons in their places: the times the other hand let
go of its weapon at a shoulder that keeps another, and the last time's */
unsigned long vr_input_off_exchanges(int *side);
/* vr_view.c, the weapons in their places: the switch button's presses */
unsigned long vr_input_weapon_switches(void);
/* vr_view.c: the hands hold as hands do (vr.hands "physical"), and whether
a hand holds the weapon */
int vr_input_physical(void);
/* vr_view.c: the speed the arms' swing gives the run, 1 the game's own
(vr.run_gesture) */
float vr_input_run(void);
/* vr_hook.c: a hand's grappling hook, and that it holds nothing any more */
struct vr_hook_hand const *vr_input_hook(int hand);
void vr_input_hook_end(int hand);
/* the launchers are on the arms (vr.hook, where it may be) */
int vr_input_hook_worn(void);
/* ... and whether a hand's grip got in the vehicle and is held on since */
int vr_input_boarding(int hand);
int vr_input_holding(void);
/* ... by its fore-end alone, the other hand having let go of its handle */
int vr_input_fore(void);
/* the times it passed from one hand to the other by a hand that opened or
closed on it (the main hand is then the other) */
unsigned long vr_input_passes(void);
/* vr_view.c: a weapon came to the player's hand (vr_input_weapon_taken) */
void vr_input_weapon_came(void);
/* a finger tapped the scope of the weapon (vr_scope.c): the flashlight's
button, which is its night vision while it zooms */
void vr_input_light(struct vr_input *input);
/* the action, pressed (vr_press.c) */
void vr_input_act(void);
void vr_input_scope_tapped(void);
/* vr_view.c: the turn the stick made this frame (radians to the left),
taken */
float vr_input_turn(void);
/* vr_view.c: the body walked after the head this frame (room scale) */
int vr_input_room_walking(void);
/* the off stick moves the unit, on foot */
int vr_input_stick_moving(void);
/* vr_view.c: the head's height as the player stands (LOCAL metres); 0 where
it isn't known, not on foot */
int vr_input_standing(float *height);
/* vr_view.c: the head's own crouch is the unit's, and (`button`) the crouch's
button's */
int vr_input_crouching(int *button);
/* vr_view.c: the clicks that switched a seat's view, how many */
unsigned long vr_input_view_switches(void);
/* vr_view.c: the head's yaw from the aiming hand's (radians to the left), 0
while the head aims */
void vr_input_aim_turn(float radians);
/* vr_view.c: how far the weapon has turned since the moving stick was turned
by it, to turn the push the rest of the way (radians) */
float vr_input_moved_since(void);
/* d3d8_gl.c: where the pointing hand meets the panel shown, as fractions
from its top left, and the trigger's clicks since the last call (taken); 0
if it points elsewhere */
int vr_input_pointer(float *u, float *v, int *clicks);
/* vr_openxr.c: the same point, not taken, for the dot drawn on the panel */
int vr_input_pointer_shown(float *u, float *v);
/* vr_openxr.c: the hand that points while a menu is up (VR_HAND_*), for
its beam; -1 without one */
int vr_input_pointer_hand(void);
/* vr_openxr.c: a menu is up (as the input was last read) */
int vr_input_menus(void);

/* vr_openxr.c: the panel shown last (the HUD's or the flat screen's) in
LOCAL space, and its size in metres; 0 if none */
int vr_panel_pose(struct vr_pose *pose, float *width, float *height);
/* vr_openxr.c: a hand's vibration (0 to 1) for a time */
void vr_haptic(int hand, float amplitude, float seconds);
/* ... in a low tone, a heavy thing's */
void vr_haptic_low(int hand, float amplitude, float seconds);
/* the game's motors this tick, as low or high as this (Hz; 0: as the runtime
sees fit) */
void vr_haptic_motors(int hand, float amplitude, float seconds, float frequency);

/* ... and those of the input's own: the hand with a magazine, and the other
hand on the weapon (each frame, as it was last read) */
int vr_input_kept(struct vr_input const *input, struct vr_input_settings const *settings);
int vr_input_grips_kept(void);

/* the hands that hold something they should not drop for a slack finger, a
bit for each: their grip counts as pressed till it is all but let go
(vr_openxr.c) */
void vr_grips_kept(int hands);

#endif

#endif
