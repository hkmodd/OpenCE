/*
NETWORK_VR_HOOK.H

The grappling hook (vr.hook) in a network game: a VR server's (network.vr_rules)
whose host lets it be fired (network.vr_hook), and no other. Its player's
machine flies them (vr_hook.c) and tells what each hand's hook does once a
tick; the host checks what the claw bit, lets the player go as far and as fast
as the rope takes them, brings the weapon it holds, and sends it on to the
machines that see them (network_vr_hook.c).
*/

#ifndef NETWORK_VR_HOOK_H
#define NETWORK_VR_HOOK_H

#include "cseries.h"
#include "math/real_math.h"

struct biped_physics;
struct network_game;

/* ---------- constants */

enum
{
	_network_vr_hook_none,
	/* the claw flies, holds, and goes back (vr_hook.h's cable) */
	_network_vr_hook_flies,
	_network_vr_hook_holds,
	_network_vr_hook_returns,
	NUMBER_OF_NETWORK_VR_HOOK_STATES
};

/* what the claw flies to or bit (vr_hook.c) */
enum
{
	_network_vr_hook_nothing,
	_network_vr_hook_level,
	_network_vr_hook_object,
	_network_vr_hook_foe,
	_network_vr_hook_item,
	NUMBER_OF_NETWORK_VR_HOOK_KINDS
};

/* the cable's bends between the hand and the claw, the hand's end first */
#define NETWORK_VR_HOOK_BENDS 5

/* how far from the hand a claw may bite (world units: the hook's 50 m, and what
its player flies while the claw does), and how far the player may be from one
that holds (60 m of rope: no more than a bend's place in a word goes) */
#define NETWORK_VR_HOOK_REACH 20.5f
#define NETWORK_VR_HOOK_LONGEST 20.5f
/* the fastest the rope takes a player, across, up or down (world units a
tick: vr_rope.h's VR_ROPE_FASTEST, 30 m/s, and a tick's gravity) */
#define NETWORK_VR_HOOK_SPEED 0.34f
/* how far over the claw a player still hangs by it: the ledge it is under */
#define NETWORK_VR_HOOK_OVER 2.2f
/* a hand's bites no nearer than this (ticks) */
#define NETWORK_VR_HOOK_APART 6
/* the words of one bite the host reads before it refuses it: the hand's own
pose may come after the claw's first */
#define NETWORK_VR_HOOK_TRIES 5
/* a hook not heard of for so long is none (ticks) */
#define NETWORK_VR_HOOK_TICKS 10
/* a fall does no harm till the player has stood so long (ticks) */
#define NETWORK_VR_HOOK_SOFT_TICKS 30

/* ---------- structures */

/* a hand's hook */
struct network_vr_hook
{
	short state;
	short kind;
	/* it draws the player in */
	boolean reels;
	/* the claw's way so far, of all of it, and how much of the cable's length
	hangs loose (0 to 1 both) */
	real way, slack;
	/* the hand's shots so far, a byte's worth */
	byte shots;
	/* the claw, where it bit or is to: the level's in the world, a thing's in
	its node */
	long object_index;
	short node_index;
	real_point3d claw;
	/* of what it bit, there: the world's */
	real_vector3d normal;
	short bend_count;
	real_point3d bends[NETWORK_VR_HOOK_BENDS];
};

/* ---------- prototypes/NETWORK_VR_HOOK.C */

void network_vr_hook_reset(void);
/* (network_distributed.c: the host) a player neither on foot nor alive: their
hooks hold nothing, and what they flew by before is no reason to land unhurt */
void network_vr_hook_forget(short player_index);
/* (a host, its game set up) whether its players may use the hook, by its
network.vr_hook: "auto", in co-op if its own player does (vr.hook) */
boolean network_vr_hook_served(boolean vr_rules, boolean cooperative);
/* this network game lets the headsets' players use the hook */
boolean network_vr_hook_rules(void);
/* (its player's machine, every frame: told once a tick) the two hands' */
void network_vr_hook_send(long player, struct network_vr_hook const hooks[2]);
word network_vr_hook_entry_size(void);
void network_vr_hook_handle_up(long machine_index, long game_time, void const *entries, short count);
void network_vr_hook_handle_down(long game_time, void const *entries, short count);
/* another machine's player's hand's hook as last told, NULL for none; and
where its claw is now, FALSE if what it bit is gone */
struct network_vr_hook const *network_vr_hook_get(long player, short hand);
boolean network_vr_hook_place(struct network_vr_hook const *hook, real_point3d *place);
/* (network_distributed.c: the host) a client's player on foot is on the hook's
rope or flies from it, and may go NETWORK_VR_HOOK_SPEED; `hangs`: from where
the host has them, as from the ground */
boolean network_vr_hook_flying(short player_index, long unit_index, boolean *hangs);
/* (bipeds.c, by vr_hook.c) a client's player's biped's tick on the host:
before its movement, and as it lands */
void network_vr_hook_biped_prepare(struct biped_physics *physics);
void network_vr_hook_biped_land(struct biped_physics *physics);
/* (the host) a client's player's unit comes off a vehicle in the air (vr_board.c):
as off the rope, whether or not this game has the hook */
void network_vr_hook_lands_softly(long unit_index);
/* (the host) what a client's player's claw holds, in that hand; or NONE */
long network_vr_hook_held(long unit_index, short hand);

#endif
