/*
VR_MAGAZINE.H

The magazine in the free hand, and the weapon as it is reloaded by hand
(vr_magazine.c).
*/

#ifndef VR_MAGAZINE_H
#define VR_MAGAZINE_H

#include "math/real_math.h"

struct animation;
struct animation_graph;
struct model;

/* the weapon in hand this frame, for vr_magazine_weapon */
struct vr_magazine_frame
{
	/* the weapon (an object's index), its first-person animations, and the
	hands' model */
	long weapon_index;
	struct animation_graph *graph;
	struct model *hands;
	/* its reloads, empty and not (NULL: it has none) */
	struct animation *animations[2];
	/* how long a frame of each is in the game (0: a tick) */
	real frame_seconds[2];
	/* the camera it was posed from */
	real_matrix4x3 camera;
	/* it is loaded a round at a time (the shotgun): the hand has a round;
	and with `steps`, the hand loads each (vr_shells.c), a server's game
	left out: how many it takes yet, its pump's animation (NULL: none) and
	how long a frame of that is */
	boolean one_round;
	boolean shells;
	short room;
	struct animation *pump;
	real pump_seconds;
	/* the player's hand works that after each shot (vr.pump), or has it worked
	(the reload's button); its shot's animation, and which frame of that it
	is in (NONE: it does not fire) */
	boolean pump_by_hand, pump_worked;
	struct animation *fire;
	short fire_frame;
	/* the second hand holds it, how firmly (0 to 1); its trigger is held; the
	two hands' places in the room (metres: the weapon's, the other) */
	boolean on_pump, trigger_held;
	real squeeze;
	real_point3d places[2];
	/* it is idle; the game reloads it */
	boolean idle, reloading;
	/* the hand that holds it whipped it this frame, which reloads it */
	boolean whipped;
	/* the free hand holds a magazine, and how many it has brought to a
	weapon so far (vr_input.c) */
	boolean held;
	unsigned long reloads;
	/* the reload by the weapon's own steps (vr.reload_steps): the middle of the
	free hand's closed palm (as the game's arms are, where they are mirrored),
	seen; that hand may take a part, and its grip is closed */
	boolean steps;
	real_point3d palm;
	boolean palm_valid;
	boolean hand_free, hand_closed;
	/* the weapon can be reloaded, is empty; the game reloads it; its trigger
	was pulled this frame */
	boolean wanted, empty, game_reloads, trigger;
	/* since the last frame */
	real seconds;
};

/* the reload by the weapon's own steps, for vr_view.c */
struct vr_magazine_reload
{
	/* the weapon in hand has them */
	boolean steps;
	/* it has no magazine that its animations show a hand to hold: none is in
	the player's either */
	boolean unheld;
	/* the free hand has a part or is by one it would take; it has one */
	boolean near, part;
	/* begun; the new magazine just went in; the weapon is not whole */
	boolean begun, fed, dry;
	/* the hand has done all of it */
	boolean done;
	/* it fires again only once its pump was worked; the case of its last shot
	is in it yet; its pump is the player's, the game's is neither seen nor
	heard */
	boolean unpumped, spent, pump_by_hand;
	short step;
};

/* the weapon's node matrices as the game posed them, before the arms are
posed (and mirrored): while it is reloaded by hand, as it rests in the hand.
What the hand did to its parts (vr_reload.h's bits, and vr_shells.h's from
VR_MAGAZINE_SHELLS on) */
#define VR_MAGAZINE_SHELLS 16
unsigned long vr_magazine_weapon(real_matrix4x3 *matrices, short count, struct vr_magazine_frame const *frame);
void vr_magazine_reload(struct vr_magazine_reload *out);
/* the steps of the reload that is done, and the animation they are learnt
from (NULL: none is begun); the step to be heard (vr_reload.h's sounded) */
struct vr_reload_script;
struct animation;
struct vr_reload_script const *vr_magazine_script(struct animation const **animation, short *sounded);
/* the game's sound of the reload is not heard, the hand's is */
boolean vr_magazine_heard(void);
/* the frames of the game's reload that a whip has already done (0: none) */
short vr_magazine_ahead(void);
/* a round loaded for one that the hand set (vr_shells.c); a shell waits for
the game to load it; and is loaded by now, `elapsed` of `whole` ticks gone */
boolean vr_magazine_shell_loaded(long weapon_index);
boolean vr_magazine_shell_waits(long weapon_index);
boolean vr_magazine_shell_ends(real elapsed, real whole, real tick_seconds, real soonest);
/* the free hand holds a magazine this frame */
boolean vr_magazine_in_hand(void);
/* the weapon is reloaded by hand: the free hand stays the player's */
boolean vr_magazine_by_hand(void);
/* the free hand's nodes from its wrist (as many as the graph's, the others'
not set), closed about the weapon's magazine; NULL if its animations show no
such hold */
real_matrix4x3 const *vr_magazine_hold(void);
/* the arms posed: the magazine in the free hand and not in the weapon, or on
its way from the one into the other */
void vr_magazine_place(real_matrix4x3 *matrices, short count);
/* the weapon's nodes with nothing of it but the magazine in the free hand,
to be drawn too; NULL with none there */
real_matrix4x3 const *vr_magazine_drawn(void);
/* the graph's node that is its weapon's magazine (NONE: none has the name) */
short vr_magazine_find(struct animation_graph *graph, short count);
/* the magazine that vr_magazine_weapon said was let fall
(_vr_reload_dropped_bit), where it was: the weapon's nodes, those of the
magazine alone set; and whether it was in the hand */
real_matrix4x3 const *vr_magazine_fallen(boolean *from_hand);
/* no weapon in hand this frame */
void vr_magazine_none(void);
/* a new map, a new view */
void vr_magazine_reset(void);

#endif
