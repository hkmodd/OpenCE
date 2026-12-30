/*
VR_RELOAD.H

The true reload: the steps of the weapon's own animation, done by the
player's hand on the weapon (vr_reload.c).
*/

#ifndef __VR_RELOAD_H
#define __VR_RELOAD_H

#include "math/real_math.h"
#include "models/model_animation_definitions.h"

enum
{
	/* a lever taken from its place by the hand, and home again */
	_vr_reload_pull,
	_vr_reload_home,
	/* the magazine out of the weapon, one set in it, and struck home */
	_vr_reload_out,
	_vr_reload_in,
	_vr_reload_knock,
	/* a part that moves with no hand near it, by itself */
	_vr_reload_own
};

#define VR_RELOAD_STEPS 12

struct vr_reload_step
{
	short kind;
	/* the node that moves, over these frames of the animation */
	short part;
	short from, to;
	/* the middle of the animation's free palm as it begins and ends, and the
	part's place, from the gun */
	real_point3d palm, palm_to;
	real_point3d place, place_to;
	/* the magazine cannot come out before it, nor it go home before the
	magazine is in (the rocket launcher's body) */
	boolean around;
};

struct vr_reload_script
{
	short gun, magazine;
	short frames;
	/* a frame of it, in the game (0: a tick; a PAL map's are longer) */
	real frame_seconds;
	/* each step is heard from just before its own loudest (the shotgun's,
	whose shells rattle on their way: vr_reload_sound.c) */
	boolean clacks;
	short count;
	struct vr_reload_step steps[VR_RELOAD_STEPS];
};

/* a frame of the animation, for vr_reload_learn: every node, and the middle
of the free palm; FALSE if the hands have none */
typedef boolean (*vr_reload_frame_proc)(void *data, short frame, real_matrix4x3 *matrices, real_point3d *palm);

/* the steps of an animation of `frames` frames and `count` nodes, whose
magazine is the node `magazine` of the gun `gun`; `metre` in its units.
FALSE: no magazine comes out and goes in */
boolean vr_reload_learn(struct vr_reload_script *script, short frames, short count, short const *parents,
	short gun, short magazine, real metre, vr_reload_frame_proc get_frame, void *data);

/* the step of a part that is back as the reload begins, by itself at once or
only ever sent home (NONE) */
short vr_reload_locked(struct vr_reload_script const *script);
/* the part is a lever that the hand works, seen wherever it is */
boolean vr_reload_lever(struct vr_reload_script const *script, short part);
/* it ends with a part that the hand sends home after the magazine */
boolean vr_reload_levered(struct vr_reload_script const *script);

/* what the hand and the weapon do this frame, for vr_reload_update */
struct vr_reload_hand
{
	/* the free hand's palm from the gun, and how it moves there (a second);
	seen, and free to take a part */
	real_point3d palm;
	real_vector3d velocity;
	boolean valid, free;
	/* its grip is closed; it holds a new magazine from the hip */
	boolean closed;
	boolean magazine;
	/* the weapon can be reloaded; the game reloads it; it has the rounds */
	boolean wanted, reloading;
	/* its trigger is pulled */
	boolean trigger;
	real seconds;
	real metre;
};

/* what comes of it, a bit for each */
enum
{
	/* the game is to reload: its button's press */
	_vr_reload_press_bit,
	/* a part was taken, reached its end, or went home by a blow */
	_vr_reload_touched_bit,
	_vr_reload_done_bit,
	_vr_reload_struck_bit,
	/* the old magazine was let fall; the hand has a new one */
	_vr_reload_dropped_bit,
	_vr_reload_fresh_bit,
	/* the trigger was pulled on a weapon not whole */
	_vr_reload_dry_bit,
	/* the weapon is whole again */
	_vr_reload_whole_bit
};

struct vr_reload
{
	/* begun; the step that waits (script->count: none left) */
	boolean begun;
	short next;
	/* the hand has the part of the step that waits, from where its palm was */
	boolean held;
	real_point3d held_from;
	real held_progress;
	/* how far the waiting step's part is, 0 to 1, and whether it goes on by
	itself; how long one of the weapon's own has waited for its time */
	real progress;
	boolean moving;
	real delay;
	/* the magazine is in the hand, out of the weapon; it is a full one */
	boolean out, in_hand, fresh;
	/* each step was passed over */
	boolean skipped[VR_RELOAD_STEPS];
	/* the hand's grip as it was; the last step done, for its sound (NONE) */
	boolean closed;
	short sounded;
	/* the game reloaded it since it was begun, and how long ago it ended;
	the weapon finishes by itself */
	boolean reloaded;
	real ready_seconds;
	real waited;
	boolean finishing;
	/* the game was asked to reload; the weapon was told whole */
	boolean pressed, whole;
};

void vr_reload_reset(struct vr_reload *reload);
/* a frame; the bits above */
unsigned long vr_reload_update(struct vr_reload *reload, struct vr_reload_script const *script,
	struct vr_reload_hand const *hand);
/* the step the free hand is by, that its grip would take (NONE) */
short vr_reload_reach(struct vr_reload const *reload, struct vr_reload_script const *script,
	struct vr_reload_hand const *hand);
/* the frame of the animation a part is as in, while the reload is begun */
real vr_reload_part_frame(struct vr_reload const *reload, struct vr_reload_script const *script, short part);

/* how long a frame of its animation is, in the game */
real vr_reload_frame_seconds(struct vr_reload_script const *script);

#endif
