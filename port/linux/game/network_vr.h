#ifndef NETWORK_VR_H
#define NETWORK_VR_H
#include "cseries.h"
#include "network_vr_hands.h"
/* the headsets' players' heads and hands in a VR server's game
(network.vr_rules, network_vr.c): each VR player's machine sends its pose
to the host once a tick, which checks it and sends it on to the machines
that can see that player, so that each draws the player's body as its
headset poses it; a pose not heard for a second is none */

/* a pose: the head's and each hand's place from the unit's (its
position, world units, along the world's axes) and their axes; a hand's
only with its bit; and the slot of the weapon the other hand holds
(dual_wield.c; NONE: none) and that hand's trigger (0 to 1) */
enum
{
	_network_vr_pose_left_hand_bit,
	_network_vr_pose_right_hand_bit,
	/* the left hand holds the weapon */
	_network_vr_pose_left_handed_bit,
	/* no hand holds the weapon (the hands bare) */
	_network_vr_pose_bare_bit,
	/* the weapons in their places (vr.hands "physical"): the player carries
	four and takes them with the hand alone (network_vr_grab) */
	_network_vr_pose_places_bit,
	/* the weapon in the other hand is to reload (it alone) */
	_network_vr_pose_off_reload_bit,
	/* an empty weapon waits for the player's hand to reload it
	(vr.empty_reload) */
	_network_vr_pose_reload_waits_bit,
	/* the melee pressed of late is a strike by the hand, through `strike`;
	what it touched there is a surface that breaks, no object */
	_network_vr_pose_strike_bit,
	_network_vr_pose_strike_surface_bit,
	/* the energy sword in each hand is put out (energy_sword.c) */
	_network_vr_pose_left_dark_bit,
	_network_vr_pose_right_dark_bit,
	NUMBER_OF_NETWORK_VR_POSE_BITS
};

struct network_vr_pose
{
	word flags;
	real_vector3d head;
	real_vector3d head_forward;
	real_vector3d head_up;
	real_vector3d hands[2];
	real_vector3d hand_forwards[2];
	real_vector3d hand_ups[2];
	struct network_vr_fingers fingers[2];
	short off_slot;
	real off_trigger;
	/* how much faster than the game the player goes, running with their arms
	(0: not at all, 1: all of NETWORK_VR_RUN) */
	real run;
	/* the place touched, from the unit's (its bit alone) */
	real_vector3d strike;
};

/* an energy sword in a player's hand that put its blade out: this machine's
player's, or by another's pose */
boolean network_vr_sword_dark(long weapon_index);

/* how far from the unit a head may be, and a hand from the head (world
units: 1.5 m and 1.2 m) */
#define NETWORK_VR_HEAD_REACH 0.5f
#define NETWORK_VR_HAND_REACH 0.4f
/* ... and a strike's place from the head (3 m: the game's melee reaches
2.4, and what was touched may move off before the blow) */
#define NETWORK_VR_STRIKE_REACH 1.0f
/* the fastest a player runs with their arms, over the game's run (vr_run.h's
VR_RUN_SPRINT less one): what a pose can say, whatever sent it */
#define NETWORK_VR_RUN 0.86f
/* a pose's life: the ticks after it was taken */
#define NETWORK_VR_POSE_TICKS 30
/* a weapon let fall: the fastest it is thrown (world units a tick: 27
m/s), and the ticks before a player's next */
#define NETWORK_VR_DROP_SPEED 0.3f
#define NETWORK_VR_DROP_TICKS 15
/* a grenade thrown with the arm: the ticks it may wait for the unit to be
able to throw, the least between two of a player's, the ticks a throw of the
game's going on may take it in, and its speed: the game's own throw's for a hand's firm
throw, NETWORK_VR_THROW_FULL (world units a tick: 4 m/s, a player's in the
headset being 2.8 to 4.2; the game's
throw, 30 m/s by the world's metres, is no hand's), a softer or a harder
one's in proportion, up to NETWORK_VR_THROW_MOST of the game's; slower than NETWORK_VR_THROW_FALLS (1.6
m/s, no throw: vr_input.c's least is 1.8) it falls from the hand */
#define NETWORK_VR_THROW_WAIT 10
#define NETWORK_VR_THROW_APART 8
#define NETWORK_VR_THROW_TICKS 30
#define NETWORK_VR_THROW_FULL 0.0437f
/* what a hand's speed (world units a tick) is multiplied by, with the
game's own throw as fast as `game_speed` */
real network_vr_throw_scale(real speed, real game_speed);
#define NETWORK_VR_THROW_FALLS 0.0175f
#define NETWORK_VR_THROW_MOST 1.25f
/* a weapon taken from the ground by a hand: no further than this from the
posed hand along its length (world units: 0.6 m, the headset's 0.25 m with
room for a pose's age), or pulled from no further than this from the eyes
(1.9: 5.8 m, the 3.5 m a headset keeps one to with room for a player running
off during its flight, 0.32 seconds, and a pose's age), and the ticks before
a player's next */
#define NETWORK_VR_GRAB_REACH 0.197f
#define NETWORK_VR_PULL_REACH 1.9f
#define NETWORK_VR_GRAB_TICKS 6
/* where the eyes must see a weapon pulled, above its middle, and how far
above the place of the one taken the one laid down is let go (world units: 10
and 3 cm) */
#define NETWORK_VR_SEEN_ABOVE 0.033f
#define NETWORK_VR_LAID_ABOVE 0.01f

void network_vr_reset(void);
/* the game, this machine's or its host's, is a VR server's (network.vr_rules):
in every build, one with no headset too */
boolean network_vr_server(void);
/* any player's pose was taken this game (none: no body to pose) */
boolean network_vr_poses_kept(void);
/* (a VR player's machine, once a tick) this machine's player's pose, of
its unit (player: the player's datum index) */
void network_vr_send(long player, struct network_vr_pose const *pose);
/* a wire entry's size, and its two messages' handlers: a client's pose to
the host, and the host's to a client */
word network_vr_entry_size(void);
void network_vr_handle_up(long machine_index, long game_time, void const *entries, short count);
void network_vr_handle_down(long game_time, void const *entries, short count);
/* the pose of a player to draw (another machine's: a VR server's), NULL
for none; what it says the other hand holds, every machine's copy of the
unit holds there (dual_wield.c) */
struct network_vr_pose const *network_vr_pose_get(long player);
/* whether a pose is fit to take: its head near the unit, its hands near
the head, its axes whole */
boolean network_vr_pose_valid(struct network_vr_pose const *pose);
/* units.c: where another machine's headset's player's melee strike goes:
through the place its hand touched, as its pose tells (the world's;
`surface`: a surface that breaks, no object); FALSE for none (no pose, the
melee's button: the unit's aim) */
boolean network_vr_melee_point(long unit_index, real_point3d *point, boolean *surface);
/* (a headset's player's machine) the weapon in the player's hand (slot
NONE), or the other hand's (its slot), let fall, thrown with a velocity
(the world's axes, world units a tick): by a game with no network itself,
by a VR server's host when it asks, which checks it; nothing on another
server */
void network_vr_drop(long player, real_vector3d const *velocity, short slot);
/* the request's entry size and its handler (the host: over the
machine's stream alone) */
word network_vr_drop_entry_size(void);
void network_vr_handle_drop(long machine_index, void const *entries, short count, boolean stream);
/* (players.c) the unit carries four weapons, not two, taken with the hand
alone (the game's action takes none): this machine's headset's player's by
a VR server's rules (or in a game with no network) with the weapons in
their places, or a VR server's player whose pose says so */
boolean network_vr_carries_four(long unit_index);
/* (bipeds.c) how fast a unit goes over the game's speed, 1 for the game's: a
headset's player who runs with their arms (vr.run_gesture), this machine's or,
by a VR server's rules, as their pose says; `airborne`: the unit is in the
air, where it keeps the speed it left the ground with */
real network_vr_player_run(long unit_index, boolean airborne);
/* (weapons.c) an empty weapon of the unit's is not reloaded by the game but
by the player's hand (or button), as said above: a unit on foot */
boolean network_vr_reload_waits(long unit_index);
/* (a headset's player's machine, the weapons in their places) the weapon
on the ground taken by the player's hand (0 the left, 1 the right), within
its reach or pulled from afar, added as the game adds one, readied by
nothing: by a game with no network itself, by a VR server's host when it
asks, which checks it; nothing on another server. `lay`: the inventory's
slot of the weapon that hand holds, laid down where the other lay (NONE: the
hand is empty) */
void network_vr_grab(long player, long weapon_index, short hand, boolean pulled, short lay);
/* the weapon may be pulled by a hand seen from `eyes`: within
NETWORK_VR_PULL_REACH, no wall between (the unit's own body not one) */
boolean network_vr_pull_sight(real_point3d const *eyes, long weapon_index, long unit_index);
/* the request's entry size and its handler (the host: over the
machine's stream alone) */
word network_vr_grab_entry_size(void);
void network_vr_handle_grab(long machine_index, void const *entries, short count, boolean stream);
/* the distance squared from `point` to the segment from `a` to `b` (a
hand's reach of a weapon along its length: vr_view.c's too) */
real network_vr_segment_distance_squared(real_point3d const *point, real_point3d const *a, real_point3d const *b);
/* (a headset's player's machine) the player's grenade thrown with the
arm (vr.throw_gesture): the hand's velocity and its place from the eyes as
it let go (the world's axes: world units a tick, world units), and its
kind: thrown by the unit's next update (units.c), in a game with no network
by itself, in a VR server's on this machine and, told, on the host, which
checks it and tells the other machines; nothing on another server */
void network_vr_throw(long player, real_vector3d const *velocity, real_vector3d const *offset, short type);
/* (units.c) a throw with the arm waits for the unit's player, to leave the
hand now (one a hand, which may both leave in one tick); and its kind, FALSE (and it waits no more) if the player has none
of it to throw (another's player on a client: the host says so) */
boolean network_vr_throw_waits(long unit_index);
boolean network_vr_throw_type(long unit_index, short *type);
/* the word's entry size and its handler (the host: over the machine's
stream alone) */
word network_vr_throw_entry_size(void);
void network_vr_handle_throw(long machine_index, void const *entries, short count, boolean stream);
/* (a client) another's player's throw, by the host's word */
void network_vr_handle_thrown(void const *entries, short count, boolean stream);
/* (units.c, the game's throw of a player's grenade) a throw with the arm
kept for the unit's player (taken once): `velocity`, the game's, becomes
the hand's way, as fast as the hand (between the least and the most of
the game's), and `origin` the hand's place unless a wall stands between
it and the eyes; FALSE (both untouched) if none is kept */
boolean network_vr_grenade_throw(long unit_index, real_point3d *origin, real_vector3d *velocity);
#endif
