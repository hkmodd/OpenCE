/*
VR_SHELLS.H

A weapon loaded shell after shell, by the player's hand: the shells, and the
pump under the second hand (vr_shells.c).
*/

#ifndef __VR_SHELLS_H
#define __VR_SHELLS_H

#include "vr_reload.h"

/* the steps of the two scripts below, each heard as its own piece of its
animation's sound */
enum
{
	_vr_shell_taken,
	_vr_shell_set
};

enum
{
	_vr_pump_starts,
	_vr_pump_back,
	_vr_pump_home
};

struct vr_shells_script
{
	/* the shell into the weapon, and the pump (its count 0: none), as the
	animations do them; their places from the gun */
	struct vr_reload_script shell, pump;
	/* the pump's node, its way back (of length 1) and how long that is, in
	the animations' units */
	short part;
	real_vector3d way;
	real travel;
};

/* the scripts from the animation that loads one shell, whose node is
`shell`, and the one that works the pump (`pump_frames` 0: none);
vr_reload_learn's arguments. FALSE: no hand brings a shell */
boolean vr_shells_learn(struct vr_shells_script *script, short frames, short pump_frames, short count,
	short const *parents, short gun, short shell, real metre, vr_reload_frame_proc get_frame, void *data,
	void *pump_data);

/* what the hands and the weapon do this frame */
struct vr_shells_hand
{
	/* the free hand's palm and the shell in it, from the gun; that hand is
	seen, and not on the weapon; its grip is closed; it took a shell at the
	pouch and has it */
	real_point3d palm, shell;
	boolean valid, shell_valid, free;
	boolean closed, taken;
	/* the shells the weapon has room for and the player to put there; it has
	none; the game loads it */
	short room;
	boolean empty, loading;
	/* its trigger is held */
	boolean trigger;
	/* the pump is the player's to work (vr.pump): a shot was fired just now;
	the pump is worked for them (one hand's whip, the reload's button) */
	boolean manual, shot, worked;
	/* the second hand holds it by the pump, how firmly (0 to 1); how far
	apart the two hands are, and where each is in the room (metres) */
	boolean on_pump;
	real squeeze;
	real apart;
	real_point3d main, off;
	real seconds;
	real metre;
};

/* what comes of it, a bit for each */
enum
{
	_vr_shells_set_bit,
	_vr_shells_fresh_bit,
	_vr_shells_let_go_bit,
	_vr_shells_pump_starts_bit,
	_vr_shells_pump_back_bit,
	_vr_shells_pump_home_bit,
	/* ... the pump's of a weapon that was empty before its shells */
	_vr_shells_chambered_bit
};

struct vr_shells
{
	/* the free hand has a shell; its grip has not opened since it set one */
	boolean in_hand, again;
	/* how long since the shell in the hand was taken (seconds) */
	real carried;
	/* shells in the weapon that the game has not counted yet; how long the
	last was in the hand */
	short set;
	real set_carried;
	/* the weapon was empty as its first went in, and was not pumped since */
	boolean due;
	/* it does not fire before its pump has been back and home: it fired, or
	was empty; and the case of the shot is in it yet */
	boolean unpumped, spent;
	/* how long the pump has gone by itself (seconds; 0: it does not); and the
	game has loaded shells that no hand set */
	real working, loads;

	/* the pump: the hand works it; it was all the way back; how far back it
	is (0 to 1) */
	boolean pumping, back;
	real pump;
	real pump_seconds;
	/* the hands' distance and places as it began, their distance in the last
	frame (less than 0: none) and how fast that shrinks */
	real apart_from, apart_last, speed;
	real_point3d main_from, off_from;
};

void vr_shells_reset(struct vr_shells *shells);
/* a frame; the bits above */
unsigned long vr_shells_update(struct vr_shells *shells, struct vr_shells_script const *script,
	struct vr_shells_hand const *hand);
/* the game has loaded a round: TRUE if it goes no further, the hand having
set no other; FALSE too for a reload that is the game's own */
boolean vr_shells_loaded(struct vr_shells *shells);
/* a reload `elapsed` ticks old, of `whole`, ends now, in a game of the
player's own: `soonest` of its time has gone by since the shell was taken */
boolean vr_shells_ends(struct vr_shells const *shells, real elapsed, real whole, real tick_seconds, real soonest);

#endif
