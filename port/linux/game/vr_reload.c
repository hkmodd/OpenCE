/*
VR_RELOAD.C

The true reload, done by the player's hand on the weapon.

The game's own reload animations are scripts of the hand's steps: the assault
rifle's handle pulled back, its magazine out, another set in it and struck
home, the handle sent forward by the open hand. They are found here in the
animation, whatever the weapon is (vr_reload_learn):

- A part is a node that hangs from the gun; a stroke, a run of frames where
  it moves from the node it hangs from.
- The magazine's strokes that take it farther than VR_RELOAD_AWAY from its
  place are its way out and in; what is left to its place after them is a
  knock.
- Any other stroke with the free palm by it is a lever, the player's: a pull
  away from its place, or its way home. One with no hand by it (the pistol's
  slide), or whose hand rests as it moves, is the weapon's own.
- Strokes at one time are one step, the largest's (the rocket launcher's body
  and the bar on it).

A weapon with no magazine to take, or whose animation never has the hand by
it (the needler, the flamethrower), has no script, and reloads as before.

vr_reload_update takes the player through the steps. What the player passes
over is done for them, never asked again: a lever before the magazine is
left where it is, one after it goes home by itself as the weapon is next
fired. The game's own reload runs under the hands, begun at the first step:
its time and its ammunition are the game's, and nothing here goes to another
machine.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_arms.h"
#include "vr_reload.h"
#include "math/real_math.h"
#include "models/model_animation_definitions.h"

#include <math.h>
#include <string.h>

/* ---------- constants */

/* a part moves by more than this in a frame, and over a stroke that is a
step (metres, a turn of ten degrees as a centimetre); what a magazine short
of its place is short by */
#define VR_RELOAD_MOVES 0.0025f
#define VR_RELOAD_TURN_METRES 0.001f
#define VR_RELOAD_STROKE 0.01f
#define VR_RELOAD_SHORT 0.003f
/* the magazine is out of the weapon beyond this (metres) */
#define VR_RELOAD_AWAY 0.15f
/* the palm is by a part (metres): from its place, and from a lid's, whose
place is its hinge (a part that turns more than this: degrees); from the
magazine's as it goes in */
#define VR_RELOAD_BY 0.15f
#define VR_RELOAD_LID 60.0f
#define VR_RELOAD_BY_LID 0.30f
#define VR_RELOAD_BY_MAGAZINE 0.25f
/* and goes with a lever at least this much of its way */
#define VR_RELOAD_WITH 0.3f
/* strokes looked at, of one part and of all but the magazine */
#define VR_RELOAD_STROKES 6
#define VR_RELOAD_OTHERS 24

/* the hand takes a part within this of where the animation's does; the two
nearest on a weapon are 0.28 m apart (metres) */
#define VR_RELOAD_CAPTURE 0.12f
/* a pull has caught this far along (0 to 1) */
#define VR_RELOAD_CATCHES 0.8f
/* ... a lid or a barrel that turns on its hinge falls the rest of the way */
#define VR_RELOAD_CATCHES_LID 0.4f
/* the magazine is free of the weapon (metres) */
#define VR_RELOAD_FREE 0.02f
/* the magazine in the hand is a full one this far from the weapon, and goes
in within this (metres) */
#define VR_RELOAD_FRESH 0.25f
#define VR_RELOAD_SETS 0.10f
/* the old one falls out of the way of one from the hip this near (metres) */
#define VR_RELOAD_LEAVES 0.25f
/* a part struck home: the hand's speed along its way (metres a second), and
how long the part takes (seconds) */
#define VR_RELOAD_BLOW 0.8f
#define VR_RELOAD_BLOW_SECONDS 0.12f
/* each step of a weapon that finishes by itself; how long after the game's
reload it does with the hand away (seconds) */
#define VR_RELOAD_FINISH_SECONDS 0.08f
#define VR_RELOAD_IDLE 1.0f
/* the game begins to reload within this of its button's press, or does not
(seconds) */
#define VR_RELOAD_WAIT 1.0f
/* an animation's frames a second */
#define VR_RELOAD_FRAMES 30.0f

/* ---------- structures */

struct vr_reload_stroke
{
	short part;
	short from, to;
	/* how far from its place it was, is at the end, and was at most, and in
	which frame (metres); how far it turned (degrees) */
	real begins, ends, most;
	short most_frame;
	real turn_begins, turn_ends, turn;
};

struct vr_reload_strokes
{
	short count;
	struct vr_reload_stroke stroke[VR_RELOAD_STROKES];
};

/* ---------- private code */

static float vr_reload_dot(
	float const a[3],
	float const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float vr_reload_apart(
	real_point3d const *a,
	real_point3d const *b)
{
	float d[3];
	int k;

	for (k = 0; k < 3; k++)
		d[k] = a->n[k] - b->n[k];
	return (float)sqrt(vr_reload_dot(d, d));
}

/* the turn from the one's axes to the other's (degrees) */
static real vr_reload_turn(
	real_matrix4x3 const *a,
	real_matrix4x3 const *b)
{
	float cosine = 0.5f * (vr_reload_dot(a->forward.n, b->forward.n) + vr_reload_dot(a->left.n, b->left.n) +
		vr_reload_dot(a->up.n, b->up.n) - 1.0f);

	return cosine >= 1.0f ? 0.0f : cosine <= -1.0f ? 180.0f : (real)(acos(cosine) * 57.2957795f);
}

static boolean vr_reload_under(
	short const *parents,
	short index,
	short gun)
{
	while (index > 0 && index != gun)
		index = parents[index];
	return index == gun;
}

/* `part`'s strokes: where it moves from the node it hangs from, a still
frame between two that move among them */
static void vr_reload_strokes_find(
	struct vr_reload_strokes *strokes,
	short part,
	short parent,
	short frames,
	real metre,
	vr_reload_frame_proc get_frame,
	void *data)
{
	real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION], rest, last, now;
	real_point3d palm;
	struct vr_reload_stroke *stroke = NULL;
	real away = 0.0f, turned = 0.0f;
	short frame, still = 0;

	strokes->count = 0;
	if (!get_frame(data, (short)(frames - 1), matrices, &palm))
		return;
	vr_arms_detach(&matrices[parent], &matrices[part], &rest);
	for (frame = 0; frame < frames; frame++)
	{
		real was_away = away, was_turned = turned, moved;

		if (!get_frame(data, frame, matrices, &palm))
			return;
		vr_arms_detach(&matrices[parent], &matrices[part], &now);
		away = vr_reload_apart(&now.position, &rest.position) / metre;
		turned = vr_reload_turn(&now, &rest);
		if (frame == 0)
		{
			last = now;
			continue;
		}
		moved = vr_reload_apart(&now.position, &last.position) / metre +
			vr_reload_turn(&now, &last) * VR_RELOAD_TURN_METRES;
		last = now;
		if (moved <= VR_RELOAD_MOVES)
		{
			if (stroke && ++still > 1)
				stroke = NULL;
			continue;
		}
		if (!stroke)
		{
			if (strokes->count == VR_RELOAD_STROKES)
				return;
			stroke = &strokes->stroke[strokes->count++];
			stroke->part = part;
			stroke->from = stroke->most_frame = (short)(frame - 1);
			stroke->begins = stroke->most = was_away;
			stroke->turn_begins = was_turned;
		}
		still = 0;
		stroke->to = frame;
		stroke->ends = away;
		stroke->turn_ends = turned;
		stroke->turn = (real)fabs(turned - stroke->turn_begins);
		if (away > stroke->most)
		{
			stroke->most = away;
			stroke->most_frame = frame;
		}
	}
}

/* how far it goes, a turn as above (metres) */
static real vr_reload_extent(
	struct vr_reload_stroke const *stroke)
{
	return (real)fabs(stroke->ends - stroke->begins) + stroke->turn * VR_RELOAD_TURN_METRES;
}

/* they share more than half of the shorter one's frames */
static boolean vr_reload_together(
	short from,
	short to,
	short other_from,
	short other_to)
{
	short first = from > other_from ? from : other_from, last = to < other_to ? to : other_to;
	short shorter = to - from < other_to - other_from ? (short)(to - from) : (short)(other_to - other_from);

	return 2 * (last - first) > shorter;
}

/* a step from the animation's frames, its places from the gun */
static struct vr_reload_step *vr_reload_step_add(
	struct vr_reload_script *script,
	short kind,
	short part,
	short from,
	short to,
	vr_reload_frame_proc get_frame,
	void *data)
{
	struct vr_reload_step step;
	real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION], place, local;
	short end, index;

	if (script->count == VR_RELOAD_STEPS)
		return NULL;
	memset(&step, 0, sizeof(step));
	step.kind = kind;
	step.part = part;
	step.from = from;
	step.to = to;
	for (end = 0; end < 2; end++)
	{
		real_point3d palm;

		if (!get_frame(data, end ? to : from, matrices, &palm))
			return NULL;
		place = matrices[script->gun];
		place.position = palm;
		vr_arms_detach(&matrices[script->gun], &place, &local);
		*(end ? &step.palm_to : &step.palm) = local.position;
		vr_arms_detach(&matrices[script->gun], &matrices[part], &local);
		*(end ? &step.place_to : &step.place) = local.position;
	}
	/* (in the order they begin) */
	for (index = script->count++; index > 0 && script->steps[index - 1].from > from; index--)
		script->steps[index] = script->steps[index - 1];
	script->steps[index] = step;
	return &script->steps[index];
}

/* the step's way: its part's, or the palm's where the part turns about its
own place */
static float vr_reload_way(
	struct vr_reload_step const *step,
	real metre,
	float way[3])
{
	float length;
	int k;

	for (k = 0; k < 3; k++)
		way[k] = step->place_to.n[k] - step->place.n[k];
	length = (float)sqrt(vr_reload_dot(way, way));
	if (length < 0.02f * metre)
	{
		for (k = 0; k < 3; k++)
			way[k] = step->palm_to.n[k] - step->palm.n[k];
		length = (float)sqrt(vr_reload_dot(way, way));
	}
	return length;
}

/* the first step of that kind, or NONE */
static short vr_reload_step_of(
	struct vr_reload_script const *script,
	short kind)
{
	short index;

	for (index = 0; index < script->count; index++)
	{
		if (script->steps[index].kind == kind)
			return index;
	}
	return NONE;
}

/* the step `index` is of a lever that was never pulled */
static boolean vr_reload_unpulled(
	struct vr_reload const *reload,
	struct vr_reload_script const *script,
	short index)
{
	short part = script->steps[index].part;

	if (script->steps[index].kind != _vr_reload_home)
		return FALSE;
	while (--index >= 0)
	{
		if (script->steps[index].part == part)
			return reload->skipped[index];
	}
	return FALSE;
}

/* the step that waits is done: on to the next that is for someone */
static void vr_reload_next(
	struct vr_reload *reload,
	struct vr_reload_script const *script,
	boolean skip)
{
	reload->skipped[reload->next++] = skip;
	reload->progress = reload->delay = 0.0f;
	reload->moving = reload->held = FALSE;
	while (reload->next < script->count && vr_reload_unpulled(reload, script, reload->next))
		reload->skipped[reload->next++] = TRUE;
}

/* the steps up to `index` passed over */
static void vr_reload_pass(
	struct vr_reload *reload,
	struct vr_reload_script const *script,
	short index)
{
	while (reload->next < index)
	{
		short kind = script->steps[reload->next].kind;

		/* (a lever before the magazine is left where it is; after it, it
		goes home) */
		vr_reload_next(reload, script, kind == _vr_reload_pull || kind == _vr_reload_out);
	}
}

/* the hand has the waiting step's part */
static void vr_reload_take(
	struct vr_reload *reload,
	struct vr_reload_hand const *hand)
{
	reload->held = TRUE;
	reload->moving = FALSE;
	reload->held_from = hand->palm;
	reload->held_progress = reload->progress;
}

static unsigned long vr_reload_step_done(
	struct vr_reload *reload,
	struct vr_reload_script const *script,
	unsigned long bit)
{
	reload->sounded = reload->next;
	vr_reload_next(reload, script, FALSE);
	return 1UL << bit;
}

/* ... is as good as done: its part goes the rest of its way by itself */
static unsigned long vr_reload_start(
	struct vr_reload *reload,
	unsigned long bit)
{
	reload->held = FALSE;
	reload->moving = TRUE;
	reload->sounded = reload->next;
	return 1UL << bit;
}

/* the waiting step's part goes on by itself */
static void vr_reload_go(
	struct vr_reload *reload,
	struct vr_reload_script const *script,
	real seconds,
	real whole)
{
	reload->progress += whole > 0.0f ? seconds / whole : 1.0f;
	if (reload->progress >= 1.0f)
		vr_reload_next(reload, script, FALSE);
}

real vr_reload_frame_seconds(
	struct vr_reload_script const *script)
{
	return script->frame_seconds > 0.0f ? script->frame_seconds : 1.0f / VR_RELOAD_FRAMES;
}

/* the steps that need no hand: the weapon's own, and all of them once it
finishes by itself */
static unsigned long vr_reload_by_itself(
	struct vr_reload *reload,
	struct vr_reload_script const *script,
	struct vr_reload_hand const *hand)
{
	struct vr_reload_step const *step = &script->steps[reload->next];
	unsigned long result = 0;
	boolean own = step->kind == _vr_reload_own && !reload->finishing && reload->next > 0;
	real whole = reload->finishing ? VR_RELOAD_FINISH_SECONDS : step->kind == _vr_reload_own ?
		(real)(step->to - step->from) * vr_reload_frame_seconds(script) : VR_RELOAD_BLOW_SECONDS;

	if (!reload->moving)
	{
		/* (a slide goes home as long after the magazine as in the animation) */
		reload->delay += hand->seconds;
		if (own && reload->delay < (real)(step->from - step[-1].to) * vr_reload_frame_seconds(script))
			return 0;
		reload->moving = TRUE;
		reload->sounded = reload->next;
		result = 1UL << (own ? _vr_reload_struck_bit : _vr_reload_done_bit);
		if (step->kind == _vr_reload_in)
			reload->out = reload->in_hand = reload->fresh = FALSE;
	}
	vr_reload_go(reload, script, hand->seconds, whole);
	return result;
}

/* the part in the hand goes with it */
static unsigned long vr_reload_carry(
	struct vr_reload *reload,
	struct vr_reload_script const *script,
	struct vr_reload_hand const *hand)
{
	struct vr_reload_step const *step = &script->steps[reload->next];
	float way[3], moved[3], length;
	int k;

	for (k = 0; k < 3; k++)
		moved[k] = hand->palm.n[k] - reload->held_from.n[k];
	if (step->kind == _vr_reload_out)
	{
		if (vr_reload_dot(moved, moved) < VR_RELOAD_FREE * VR_RELOAD_FREE * hand->metre * hand->metre)
			return 0;
		reload->out = reload->in_hand = TRUE;
		reload->fresh = FALSE;
		return vr_reload_step_done(reload, script, _vr_reload_done_bit);
	}
	length = vr_reload_way(step, hand->metre, way);
	if (length <= 0.0f)
		return vr_reload_step_done(reload, script, _vr_reload_done_bit);
	reload->progress = reload->held_progress + vr_reload_dot(moved, way) / (length * length);
	if (reload->progress < 0.0f)
		reload->progress = 0.0f;
	if (reload->progress < (step->around ? VR_RELOAD_CATCHES_LID : VR_RELOAD_CATCHES))
		return 0;
	if (step->around)
		return vr_reload_start(reload, _vr_reload_done_bit);
	return vr_reload_step_done(reload, script,
		step->kind == _vr_reload_knock ? _vr_reload_struck_bit : _vr_reload_done_bit);
}

/* a lid over the magazine that is not open yet (NONE) */
static short vr_reload_lid(
	struct vr_reload const *reload,
	struct vr_reload_script const *script)
{
	short index;

	for (index = reload->next; index < script->count && script->steps[index].kind != _vr_reload_in; index++)
	{
		if (script->steps[index].around && script->steps[index].kind == _vr_reload_pull)
			return index;
	}
	return NONE;
}

/* the hand has done a step */
static boolean vr_reload_handled(
	struct vr_reload const *reload,
	struct vr_reload_script const *script)
{
	short index;

	for (index = 0; index < reload->next && !reload->finishing; index++)
	{
		if (!reload->skipped[index] && script->steps[index].kind != _vr_reload_own)
			return TRUE;
	}
	return reload->out;
}

/* the open hand goes through the waiting part's place, along its way */
static boolean vr_reload_blow(
	struct vr_reload_step const *step,
	struct vr_reload_hand const *hand)
{
	float way[3], length = vr_reload_way(step, hand->metre, way);

	return (step->kind == _vr_reload_home || step->kind == _vr_reload_knock) && length > 0.0f &&
		(vr_reload_apart(&hand->palm, &step->palm) < VR_RELOAD_CAPTURE * hand->metre ||
			vr_reload_apart(&hand->palm, &step->place) < VR_RELOAD_CAPTURE * hand->metre) &&
		vr_reload_dot(hand->velocity.n, way) / length > VR_RELOAD_BLOW * hand->metre;
}

/* ---------- public code */

boolean vr_reload_learn(
	struct vr_reload_script *script,
	short frames,
	short count,
	short const *parents,
	short gun,
	short magazine,
	real metre,
	vr_reload_frame_proc get_frame,
	void *data)
{
	struct vr_reload_strokes strokes;
	struct vr_reload_stroke others[VR_RELOAD_OTHERS];
	struct vr_reload_step *step;
	short others_count = 0, part, index, out = NONE, in = NONE, away_frame = 0;
	real away = 0.0f;

	memset(script, 0, sizeof(*script));
	script->gun = gun;
	script->magazine = magazine;
	script->frames = frames;
	script->frame_seconds = 0.0f;
	if (frames < 2 || count > MAXIMUM_NODES_PER_ANIMATION || gun < 0 || gun >= count || magazine <= 0 ||
		magazine >= count || magazine == gun || !vr_reload_under(parents, magazine, gun) || !(metre > 0.0f))
	{
		return FALSE;
	}

	vr_reload_strokes_find(&strokes, magazine, parents[magazine], frames, metre, get_frame, data);
	for (index = 0; index < strokes.count; index++)
	{
		if (strokes.stroke[index].most <= VR_RELOAD_AWAY)
			continue;
		if (out == NONE)
			out = index;
		in = index;
		if (strokes.stroke[index].most > away)
		{
			away = strokes.stroke[index].most;
			away_frame = strokes.stroke[index].most_frame;
		}
	}
	/* (it leaves its place, and comes back to it or short of it) */
	if (out == NONE || strokes.stroke[out].begins > VR_RELOAD_AWAY || strokes.stroke[in].ends > VR_RELOAD_AWAY ||
		away_frame <= strokes.stroke[out].from || away_frame >= strokes.stroke[in].to)
	{
		return FALSE;
	}
	step = vr_reload_step_add(script, _vr_reload_in, magazine, away_frame, strokes.stroke[in].to, get_frame, data);
	if (!step || vr_reload_apart(&step->palm_to, &step->place_to) > VR_RELOAD_BY_MAGAZINE * metre)
		return FALSE;
	step = vr_reload_step_add(script, _vr_reload_out, magazine, strokes.stroke[out].from, away_frame, get_frame, data);
	if (!step)
		return FALSE;
	/* (one that falls out by itself is taken as it is put in) */
	if (vr_reload_apart(&step->palm, &step->place) > VR_RELOAD_BY_MAGAZINE * metre)
		step->palm = script->steps[1].palm_to;
	for (index = (short)(in + 1); index < strokes.count; index++)
	{
		struct vr_reload_stroke const *stroke = &strokes.stroke[index];

		if (stroke->begins - stroke->ends > VR_RELOAD_SHORT &&
			!vr_reload_step_add(script, _vr_reload_knock, magazine, stroke->from, stroke->to, get_frame, data))
		{
			return FALSE;
		}
	}

	/* the other parts': the largest of those at one time, and none that is
	the magazine's own way (a round in it) */
	out = strokes.stroke[out].from;
	in = strokes.stroke[in].to;
	for (part = 1; part < count; part++)
	{
		if (part == gun || part == magazine || !vr_reload_under(parents, part, gun))
			continue;
		vr_reload_strokes_find(&strokes, part, parents[part], frames, metre, get_frame, data);
		for (index = 0; index < strokes.count; index++)
		{
			struct vr_reload_stroke const *stroke = &strokes.stroke[index];
			short other;

			if (vr_reload_extent(stroke) <= VR_RELOAD_STROKE ||
				vr_reload_together(stroke->from, stroke->to, out, in))
			{
				continue;
			}
			for (other = 0; other < script->count; other++)
			{
				if (script->steps[other].kind == _vr_reload_knock &&
					vr_reload_together(stroke->from, stroke->to, script->steps[other].from, script->steps[other].to))
				{
					break;
				}
			}
			if (other < script->count)
				continue;
			for (other = 0; other < others_count; other++)
			{
				if (vr_reload_together(stroke->from, stroke->to, others[other].from, others[other].to))
					break;
			}
			if (other == VR_RELOAD_OTHERS)
				return FALSE;
			if (other == others_count)
				others[others_count++] = *stroke;
			else if (vr_reload_extent(stroke) > vr_reload_extent(&others[other]))
				others[other] = *stroke;
		}
	}
	for (index = 0; index < others_count; index++)
	{
		struct vr_reload_stroke const *stroke = &others[index];
		boolean lid = stroke->turn > VR_RELOAD_LID, home;
		real by = (lid ? VR_RELOAD_BY_LID : VR_RELOAD_BY) * metre;

		home = stroke->ends + stroke->turn_ends * VR_RELOAD_TURN_METRES <
			stroke->begins + stroke->turn_begins * VR_RELOAD_TURN_METRES;
		step = vr_reload_step_add(script, home ? _vr_reload_home : _vr_reload_pull, stroke->part, stroke->from,
			stroke->to, get_frame, data);
		if (!step)
			return FALSE;
		if ((vr_reload_apart(&step->palm, &step->place) > by && vr_reload_apart(&step->palm_to, &step->place_to) > by) ||
			vr_reload_apart(&step->palm, &step->palm_to) <
				VR_RELOAD_WITH * vr_reload_apart(&step->place, &step->place_to))
		{
			step->kind = _vr_reload_own;
		}
		else
			step->around = lid;
	}
	return TRUE;
}

short vr_reload_locked(
	struct vr_reload_script const *script)
{
	short index, other;

	for (index = 0; index < script->count; index++)
	{
		if (script->steps[index].kind == _vr_reload_own && script->steps[index].from == 0)
			return index;
		if (script->steps[index].kind != _vr_reload_home)
			continue;
		for (other = 0; other < index && script->steps[other].part != script->steps[index].part; other++)
			;
		if (other == index)
			return index;
	}
	return NONE;
}

boolean vr_reload_lever(
	struct vr_reload_script const *script,
	short part)
{
	short index;

	for (index = 0; index < script->count; index++)
	{
		if (script->steps[index].part == part &&
			(script->steps[index].kind == _vr_reload_pull || script->steps[index].kind == _vr_reload_home))
		{
			return TRUE;
		}
	}
	return FALSE;
}

boolean vr_reload_levered(
	struct vr_reload_script const *script)
{
	return script->count > 0 && (script->steps[script->count - 1].kind == _vr_reload_home ||
		script->steps[script->count - 1].kind == _vr_reload_pull);
}

void vr_reload_reset(
	struct vr_reload *reload)
{
	memset(reload, 0, sizeof(*reload));
	reload->sounded = NONE;
}

short vr_reload_reach(
	struct vr_reload const *reload,
	struct vr_reload_script const *script,
	struct vr_reload_hand const *hand)
{
	short index, nearest = NONE;
	real best = VR_RELOAD_CAPTURE * hand->metre;

	if (!hand->valid || !hand->free || hand->magazine || reload->out || reload->finishing ||
		(!reload->begun && !hand->wanted && !hand->reloading))
	{
		return NONE;
	}
	for (index = reload->next; index < script->count; index++)
	{
		struct vr_reload_step const *step = &script->steps[index];

		if (step->kind == _vr_reload_in)
			break;
		if (step->kind != _vr_reload_own && !vr_reload_unpulled(reload, script, index))
		{
			real_point3d at = step->palm;
			real apart;
			int k;

			/* (a part left halfway is where it was left) */
			for (k = 0; k < 3 && index == reload->next; k++)
				at.n[k] += (step->palm_to.n[k] - step->palm.n[k]) * reload->progress;
			apart = vr_reload_apart(&hand->palm, &at);
			if (apart < best)
			{
				best = apart;
				nearest = index;
			}
		}
		/* (not past the magazine, nor a lid over it) */
		if (step->kind == _vr_reload_out || (step->around && step->kind == _vr_reload_pull))
			break;
	}
	return nearest;
}

unsigned long vr_reload_update(
	struct vr_reload *reload,
	struct vr_reload_script const *script,
	struct vr_reload_hand const *hand)
{
	boolean pressed = hand->closed && !reload->closed;
	unsigned long result = 0;
	short in = vr_reload_step_of(script, _vr_reload_in), reach;

	reload->closed = hand->closed;
	if (in == NONE)
		return 0;
	reach = pressed && !reload->held ? vr_reload_reach(reload, script, hand) : NONE;
	if (!reload->begun)
	{
		if (reach == NONE && !(hand->magazine && hand->valid && (hand->wanted || hand->reloading) &&
			vr_reload_apart(&hand->palm, &script->steps[in].palm_to) < VR_RELOAD_LEAVES * hand->metre))
		{
			return 0;
		}
		vr_reload_reset(reload);
		reload->closed = hand->closed;
		reload->begun = TRUE;
	}

	/* the game's reload */
	if (hand->reloading)
	{
		reload->reloaded = TRUE;
		reload->ready_seconds = 0.0f;
	}
	else if (reload->reloaded)
		reload->ready_seconds += hand->seconds;
	reload->waited += hand->seconds;

	/* a part taken, or a magazine from the hip in the place of the old one */
	if (reach != NONE)
	{
		if (reach != reload->next)
			vr_reload_pass(reload, script, reach);
		vr_reload_take(reload, hand);
		result |= 1UL << _vr_reload_touched_bit;
	}
	if (hand->magazine && hand->valid && reload->next <= in && !reload->finishing)
	{
		short lid = vr_reload_lid(reload, script);

		if (!reload->out && vr_reload_apart(&hand->palm, &script->steps[in].palm_to) < VR_RELOAD_LEAVES * hand->metre)
		{
			/* (a weapon still shut opens for it first) */
			if (lid != NONE)
			{
				vr_reload_pass(reload, script, lid);
				if (!reload->moving)
					result |= vr_reload_start(reload, _vr_reload_done_bit);
			}
			else
			{
				vr_reload_pass(reload, script, vr_reload_step_of(script, _vr_reload_out));
				result |= vr_reload_step_done(reload, script, _vr_reload_done_bit) | 1UL << _vr_reload_dropped_bit;
				reload->out = TRUE;
			}
		}
		if (reload->out)
			reload->in_hand = reload->fresh = TRUE;
	}

	/* the magazine in the hand, until it is in the weapon */
	if (reload->out && !reload->finishing && hand->valid)
	{
		real apart = vr_reload_apart(&hand->palm, &script->steps[in].palm_to) / hand->metre;

		if (reload->in_hand && !hand->closed && !hand->magazine)
		{
			reload->in_hand = reload->fresh = FALSE;
			result |= 1UL << _vr_reload_dropped_bit;
		}
		else if (apart > VR_RELOAD_FRESH && !reload->fresh && hand->free && (reload->in_hand || pressed))
		{
			reload->in_hand = reload->fresh = TRUE;
			result |= 1UL << _vr_reload_fresh_bit;
		}
		else if (reload->in_hand && reload->fresh && apart < VR_RELOAD_SETS)
		{
			reload->out = reload->in_hand = reload->fresh = FALSE;
			result |= vr_reload_step_done(reload, script, _vr_reload_done_bit);
			/* (and pushed home by the same hand, from where that sets it) */
			if (reload->next < script->count && script->steps[reload->next].kind == _vr_reload_knock && hand->closed)
			{
				vr_reload_take(reload, hand);
				reload->held_from = script->steps[in].palm_to;
			}
		}
	}

	/* the trigger, and a weapon left alone */
	if (reload->next < script->count && !reload->finishing)
	{
		if (hand->trigger && reload->out)
			result |= 1UL << _vr_reload_dry_bit;
		else if (hand->trigger || (!reload->held && !reload->in_hand && !hand->reloading &&
			(reload->reloaded ? reload->ready_seconds : reload->waited - VR_RELOAD_WAIT) > VR_RELOAD_IDLE))
		{
			reload->finishing = TRUE;
			reload->held = FALSE;
			/* (the old magazine never left) */
			if (reload->next < in && !reload->out)
				reload->next = script->count;
		}
	}

	if (reload->next < script->count)
	{
		struct vr_reload_step const *step = &script->steps[reload->next];

		if (reload->finishing || reload->moving || step->kind == _vr_reload_own)
			result |= vr_reload_by_itself(reload, script, hand);
		else if (reload->held)
		{
			if (!hand->closed || !hand->free)
				reload->held = FALSE;
			else if (hand->valid)
				result |= vr_reload_carry(reload, script, hand);
		}
		else if (hand->valid && !hand->closed && vr_reload_blow(step, hand))
		{
			result |= vr_reload_start(reload, _vr_reload_struck_bit);
		}
	}

	/* the first step the hand does is the game's button */
	if (!reload->pressed && !hand->reloading && !reload->reloaded && vr_reload_handled(reload, script))
	{
		reload->pressed = TRUE;
		reload->waited = 0.0f;
		result |= 1UL << _vr_reload_press_bit;
	}
	if (reload->next >= script->count)
	{
		/* (the last step is heard, before all of it is forgotten) */
		if (!reload->whole)
			result |= 1UL << _vr_reload_whole_bit;
		else if (!hand->reloading && (reload->reloaded || reload->waited > VR_RELOAD_WAIT))
		{
			boolean closed = reload->closed;

			vr_reload_reset(reload);
			reload->closed = closed;
			return result;
		}
		reload->whole = TRUE;
	}
	return result;
}

real vr_reload_part_frame(
	struct vr_reload const *reload,
	struct vr_reload_script const *script,
	short part)
{
	real frame = 0.0f;
	boolean own = FALSE;
	short index;

	if (reload->next >= script->count)
		return (real)(script->frames - 1);
	for (index = 0; index < script->count && !own; index++)
	{
		own = script->steps[index].part == part;
		if (own)
			frame = (real)script->steps[index].from;
	}
	/* (one with no step of its own goes with the others') */
	for (index = 0; index <= reload->next; index++)
	{
		struct vr_reload_step const *step = &script->steps[index];

		if (own && step->part != part)
			continue;
		if (index < reload->next)
		{
			if (!reload->skipped[index])
				frame = (real)step->to;
		}
		else if (reload->progress > 0.0f)
			frame = step->from + (step->to - step->from) * (reload->progress < 1.0f ? reload->progress : 1.0f);
	}
	return frame;
}

#endif
