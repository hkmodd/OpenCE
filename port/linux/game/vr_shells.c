/*
VR_SHELLS.C

The shotgun loaded by hand, shell after shell, and its pump.

Every other weapon's reload is a magazine's (vr_reload.c); the game loads the
shotgun a round at a time, each its own short animation: the hand brings a
shell from below to the port at the top of the receiver and pushes it in.
Here the player's hand does that:

- A shell is taken at the pouch, where magazines are (vr_input.c), and is in
  the fingers as the animation's hand holds it (vr_magazine.c). At the port
  it goes in: one round, no more, goes from the reserve into the magazine.
- With the grip still closed, the hand has the next shell once it is
  VR_SHELLS_FRESH from the port, as the hand of the other weapons' reload has
  a new magazine: the game's own hand goes no farther than that.
- The rounds are the game's to count (weapons.c asks vr_shells_loaded): it
  loads one for each shell set, by its own rules, and stops there. The
  reload's button loads all of them, as always.
- In a weapon of the player's own game the round is in as the shell is, if
  the shell was in the hand for long enough: VR_RELOAD_SOONEST of the game's
  time for a round, as the reload by magazine (vr_view.c).

The pump goes back and home with the second hand on it. The game needs none
of it: it fires a round just loaded with no wait, whatever its animation
shows, and works the pump itself after each shot. With vr.pump "hand" that is
the player's: the weapon does not fire again before the hand has had the pump
back, which throws the case out, and home, after each shot and after the
first shells of an empty weapon, where the game's animation pumps too
(`unpumped`; vr_input.c keeps the trigger from the game, so any server takes
it). There is one thing then that the hands can mean, so what begins a pull
is the hand's way alone, however slow, and with the trigger held too. A whip
of the hand that holds the weapon works it (vr_whip.c), and so does the
reload's button. Otherwise it fires nothing and holds nothing back: it moves
and is heard and felt. A pull is then
one that the second hand makes, not the one that aims: two hands come nearer
each other in play as fast as a pump goes back. In 52 minutes of a player's
own hands (775 s with both on a weapon, no shotgun among them) that alone
left 12 of the 29 that the distance between them would have made.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_arms.h"
#include "vr_shells.h"
#include "math/real_math.h"
#include "models/model_animation_definitions.h"

#include <math.h>
#include <string.h>

/* ---------- constants */

/* the shell comes from farther than this from its place, and is in from
this near on (metres); the palm is no farther from it there */
#define VR_SHELLS_AWAY 0.15f
#define VR_SHELLS_IN 0.04f
#define VR_SHELLS_BY 0.25f
/* a pump goes back this far, no less and no more (metres); it is on its way
between these shares of that; the palm goes with it but for this */
#define VR_SHELLS_PUMP_LEAST 0.05f
#define VR_SHELLS_PUMP_MOST 0.25f
#define VR_SHELLS_PUMP_LOW 0.1f
#define VR_SHELLS_PUMP_HIGH 0.9f
#define VR_SHELLS_PUMP_SLIP 0.03f

/* a shell goes in with the palm this near the animation's, or the shell
itself this near its own; the hand has the next one this far off (metres) */
#define VR_SHELLS_SETS 0.10f
#define VR_SHELLS_SETS_SHELL 0.07f
#define VR_SHELLS_FRESH 0.25f

/* the pump: the hands come together this fast as a pull begins (metres a
second, smoothed over VR_SHELLS_SMOOTH), the grip this firm; it is back this
far along and home again this near, within so long; the second hand moves
this many times as far as the other; a pump let go of is home in this
(seconds) */
#define VR_SHELLS_PULL_SPEED 0.3f
#define VR_SHELLS_SMOOTH 0.03f
#define VR_SHELLS_PULL_GRIP 0.5f
#define VR_SHELLS_PUMP_CATCHES 0.8f
#define VR_SHELLS_PUMP_HOME 0.25f
#define VR_SHELLS_PULL_SECONDS 0.5f
#define VR_SHELLS_PULL_OWN 1.5f
#define VR_SHELLS_PUMP_RETURNS 0.12f

/* ... of a weapon that waits for it: the second hand goes this far before
the pump goes with it (metres), and where it is counts as its rest again
this fast (metres a second); it is back and home sooner, for a pull that is
short; and worked by itself, it is back and home in this (seconds) */
#define VR_SHELLS_SLACK 0.012f
#define VR_SHELLS_SETTLES 0.04f
#define VR_SHELLS_DUE_CATCHES 0.6f
#define VR_SHELLS_DUE_HOME 0.35f
#define VR_SHELLS_WORKS_BACK 0.12f
#define VR_SHELLS_WORKS_HOME 0.26f
/* the game that loads shells for so long with none set does it by itself
(seconds: more than the tick in which the last is counted) */
#define VR_SHELLS_LOADS 0.15f

/* ---------- private code */

static real vr_shells_apart(
	real_point3d const *a,
	real_point3d const *b)
{
	float x = a->n[0] - b->n[0], y = a->n[1] - b->n[1], z = a->n[2] - b->n[2];

	return (real)sqrt(x * x + y * y + z * z);
}

/* a node's place and the palm's in a frame, from the gun */
static boolean vr_shells_place(
	vr_reload_frame_proc get_frame,
	void *data,
	short frame,
	short gun,
	short node,
	real_point3d *place,
	real_point3d *palm)
{
	real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION], at, local;
	real_point3d middle;

	if (!get_frame(data, frame, matrices, &middle))
		return FALSE;
	vr_arms_detach(&matrices[gun], &matrices[node], &local);
	*place = local.position;
	at = matrices[gun];
	at.position = middle;
	vr_arms_detach(&matrices[gun], &at, &local);
	*palm = local.position;
	return TRUE;
}

static boolean vr_shells_step(
	struct vr_reload_script *script,
	short kind,
	short part,
	short from,
	short to,
	vr_reload_frame_proc get_frame,
	void *data)
{
	struct vr_reload_step *step = &script->steps[script->count++];

	step->kind = kind;
	step->part = part;
	step->from = from;
	step->to = to;
	return vr_shells_place(get_frame, data, from, script->gun, part, &step->place, &step->palm) &&
		vr_shells_place(get_frame, data, to, script->gun, part, &step->place_to, &step->palm_to);
}

/* the part of the gun that goes back and home with the palm: the one that
goes farthest */
static void vr_shells_learn_pump(
	struct vr_shells_script *script,
	short frames,
	short count,
	short const *parents,
	short shell,
	real metre,
	vr_reload_frame_proc get_frame,
	void *data)
{
	struct vr_reload_script *pump = &script->pump;
	real best = VR_SHELLS_PUMP_LEAST * metre;
	short part, frame, farthest = 0, back = NONE, from, caught, leaves, to;
	real_point3d rest, palm, place, at;
	int k;

	script->part = NONE;
	for (part = 1; part < count; part++)
	{
		real most = 0.0f;

		if (parents[part] != pump->gun || part == shell || part == pump->gun ||
			!vr_shells_place(get_frame, data, 0, pump->gun, part, &rest, &palm))
		{
			continue;
		}
		for (frame = 1; frame < frames; frame++)
		{
			if (!vr_shells_place(get_frame, data, frame, pump->gun, part, &place, &palm))
			{
				script->part = NONE;
				return;
			}
			if (vr_shells_apart(&place, &rest) > most)
			{
				most = vr_shells_apart(&place, &rest);
				farthest = frame;
				at = place;
			}
		}
		if (most > best && most < VR_SHELLS_PUMP_MOST * metre)
		{
			best = most;
			back = farthest;
			script->part = part;
			for (k = 0; k < 3; k++)
				script->way.n[k] = (at.n[k] - rest.n[k]) / most;
		}
	}
	if (script->part == NONE)
		return;
	/* its two strokes about that frame */
	vr_shells_place(get_frame, data, 0, pump->gun, script->part, &rest, &palm);
#define AWAY(index) (vr_shells_place(get_frame, data, index, pump->gun, script->part, &place, &at), \
		vr_shells_apart(&place, &rest) / best)
	for (from = back; from > 0 && AWAY(from) > VR_SHELLS_PUMP_LOW; from--)
		;
	for (caught = from; caught < back && AWAY(caught) < VR_SHELLS_PUMP_HIGH; caught++)
		;
	for (leaves = back; leaves < frames - 1 && AWAY((short)(leaves + 1)) > VR_SHELLS_PUMP_HIGH; leaves++)
		;
	for (to = leaves; to < frames - 1 && AWAY(to) > VR_SHELLS_PUMP_LOW; to++)
		;
	if (AWAY(to) > VR_SHELLS_PUMP_LOW)
		return;
#undef AWAY
	if (!vr_shells_step(pump, _vr_reload_pull, script->part, from, from, get_frame, data) ||
		!vr_shells_step(pump, _vr_reload_pull, script->part, from, caught, get_frame, data) ||
		!vr_shells_step(pump, _vr_reload_home, script->part, leaves, to, get_frame, data))
	{
		pump->count = 0;
		return;
	}
	/* (one that no hand works is the weapon's own) */
	{
		struct vr_reload_step const *step = &pump->steps[_vr_pump_back];

		for (k = 0; k < 3; k++)
			at.n[k] = step->palm.n[k] + step->place_to.n[k] - step->place.n[k];
		if (vr_shells_apart(&at, &step->palm_to) > VR_SHELLS_PUMP_SLIP * metre)
			pump->count = 0;
	}
	script->travel = best;
}

/* the pump goes home by itself */
static void vr_shells_pump_returns(
	struct vr_shells *shells,
	real seconds)
{
	shells->pumping = FALSE;
	if (shells->pump > 0.0f)
		shells->pump = MAX(shells->pump - seconds / VR_SHELLS_PUMP_RETURNS, 0.0f);
}

static unsigned long vr_shells_pump_home(
	struct vr_shells *shells,
	boolean loaded)
{
	unsigned long result = 1UL << _vr_shells_pump_home_bit;

	if (shells->due)
		result |= 1UL << _vr_shells_chambered_bit;
	shells->back = shells->due = FALSE;
	/* (with no shell in it there is none to chamber: again, after the first) */
	shells->unpumped = shells->unpumped && !loaded;
	return result;
}

/* the pump of a weapon that waits for it: back as far as the second hand has
gone toward the other since */
static unsigned long vr_shells_pump_due(
	struct vr_shells *shells,
	struct vr_shells_hand const *hand,
	real travel,
	boolean loaded)
{
	unsigned long result = 0;
	real rest = VR_SHELLS_SETTLES * hand->seconds;

	if (shells->apart_last < 0.0f)
		shells->apart_from = hand->apart;
	shells->apart_last = hand->apart;
	/* (farther out, or not on its way: from there) */
	if (!shells->pumping)
		shells->apart_from = MAX(hand->apart, shells->apart_from - rest);
	if (hand->apart < shells->apart_from - VR_SHELLS_SLACK - travel)
		shells->apart_from = hand->apart + VR_SHELLS_SLACK + travel;
	shells->pump = PIN((shells->apart_from - VR_SHELLS_SLACK - hand->apart) / travel, 0.0f, 1.0f);
	if (!shells->pumping && shells->pump > VR_SHELLS_PUMP_LOW)
	{
		shells->pumping = TRUE;
		result |= 1UL << _vr_shells_pump_starts_bit;
	}
	if (!shells->back && shells->pump >= VR_SHELLS_DUE_CATCHES)
	{
		shells->back = TRUE;
		shells->spent = FALSE;
		result |= 1UL << _vr_shells_pump_back_bit;
	}
	else if (shells->back && shells->pump <= VR_SHELLS_DUE_HOME)
	{
		result |= vr_shells_pump_home(shells, loaded);
		shells->pumping = FALSE;
		/* (what is left of its way it goes by itself) */
		shells->apart_from = hand->apart + VR_SHELLS_SLACK;
	}
	else if (!shells->back && shells->pump <= 0.0f)
		shells->pumping = FALSE;
	return result;
}

/* the pump worked with no hand on it */
static unsigned long vr_shells_pump_works(
	struct vr_shells *shells,
	real seconds,
	boolean loaded)
{
	unsigned long result = 0;

	shells->working += seconds;
	shells->pumping = FALSE;
	shells->apart_last = -1.0f;
	if (shells->working < VR_SHELLS_WORKS_BACK)
	{
		shells->pump = MAX(shells->pump, shells->working / VR_SHELLS_WORKS_BACK);
		return 0;
	}
	if (!shells->back)
	{
		shells->back = TRUE;
		shells->spent = FALSE;
		result |= 1UL << _vr_shells_pump_back_bit;
	}
	shells->pump = PIN((VR_SHELLS_WORKS_HOME - shells->working) / (VR_SHELLS_WORKS_HOME - VR_SHELLS_WORKS_BACK), 0.0f, 1.0f);
	if (shells->working >= VR_SHELLS_WORKS_HOME)
	{
		shells->working = 0.0f;
		result |= vr_shells_pump_home(shells, loaded);
	}
	return result;
}

/* the second hand on the pump: how far back it has it */
static unsigned long vr_shells_pump(
	struct vr_shells *shells,
	struct vr_shells_script const *script,
	struct vr_shells_hand const *hand)
{
	unsigned long result = 0;
	real travel = script->travel / hand->metre, blend;
	boolean loaded = !hand->empty || shells->set > 0;

	if (!script->pump.count || !hand->manual)
		shells->unpumped = shells->spent = FALSE;
	else if (hand->shot)
	{
		shells->unpumped = shells->spent = TRUE;
		shells->back = shells->pumping = FALSE;
		shells->pump = shells->working = 0.0f;
		shells->apart_last = -1.0f;
	}
	/* (the game reloads it by itself, and pumps) */
	shells->loads = hand->loading && shells->set <= 0 ? shells->loads + hand->seconds : 0.0f;
	if (shells->loads > VR_SHELLS_LOADS)
		shells->unpumped = shells->spent = FALSE;
	if (shells->unpumped && hand->worked && !(shells->working > 0.0f) && hand->seconds > 0.0f)
		return vr_shells_pump_works(shells, hand->seconds, loaded) | 1UL << _vr_shells_pump_starts_bit;
	if (shells->working > 0.0f)
		return vr_shells_pump_works(shells, hand->seconds, loaded);
	if (!hand->on_pump || !script->pump.count || !(travel > 0.0f) || !(hand->seconds > 0.0f))
	{
		/* (let go of, from all the way back too) */
		shells->apart_last = -1.0f;
		shells->speed = 0.0f;
		vr_shells_pump_returns(shells, hand->seconds);
		if (shells->back && !(shells->pump > 0.0f))
			result |= vr_shells_pump_home(shells, loaded);
		return result;
	}
	if (shells->unpumped)
		return vr_shells_pump_due(shells, hand, travel, loaded);
	if (shells->apart_last >= 0.0f)
	{
		blend = MIN(hand->seconds / VR_SHELLS_SMOOTH, 1.0f);
		shells->speed += ((shells->apart_last - hand->apart) / hand->seconds - shells->speed) * blend;
	}
	shells->apart_last = hand->apart;
	if (!shells->pumping && !shells->back)
	{
		vr_shells_pump_returns(shells, hand->seconds);
		if (!(shells->speed > VR_SHELLS_PULL_SPEED) || hand->squeeze < VR_SHELLS_PULL_GRIP || hand->trigger ||
			shells->pump > 0.0f)
		{
			return result;
		}
		shells->pumping = TRUE;
		shells->pump_seconds = 0.0f;
		shells->apart_from = hand->apart;
		shells->main_from = hand->main;
		shells->off_from = hand->off;
		return result | 1UL << _vr_shells_pump_starts_bit;
	}
	shells->pumping = TRUE;
	shells->pump = PIN((shells->apart_from - hand->apart) / travel, 0.0f, 1.0f);
	shells->pump_seconds += hand->seconds;
	if (shells->back)
	{
		/* (as far back as the hand goes: home is from there) */
		if (hand->apart < shells->apart_from - travel)
			shells->apart_from = hand->apart + travel;
		if (shells->pump <= VR_SHELLS_PUMP_HOME)
		{
			result |= vr_shells_pump_home(shells, loaded);
			shells->pumping = FALSE;
		}
	}
	else if (shells->pump >= VR_SHELLS_PUMP_CATCHES &&
		vr_shells_apart(&hand->off, &shells->off_from) >
			VR_SHELLS_PULL_OWN * vr_shells_apart(&hand->main, &shells->main_from))
	{
		shells->back = TRUE;
		result |= 1UL << _vr_shells_pump_back_bit;
	}
	else if (shells->pump >= VR_SHELLS_PUMP_CATCHES || shells->pump_seconds > VR_SHELLS_PULL_SECONDS ||
		hand->apart > shells->apart_from)
	{
		shells->pumping = FALSE;
	}
	return result;
}

/* ---------- public code */

boolean vr_shells_learn(
	struct vr_shells_script *script,
	short frames,
	short pump_frames,
	short count,
	short const *parents,
	short gun,
	short shell,
	real metre,
	vr_reload_frame_proc get_frame,
	void *data,
	void *pump_data)
{
	real_point3d in, place, palm;
	real away = VR_SHELLS_AWAY * metre;
	short frame, from = NONE, to;

	memset(script, 0, sizeof(*script));
	script->part = NONE;
	script->shell.gun = script->pump.gun = gun;
	script->shell.magazine = script->pump.magazine = shell;
	script->shell.frames = frames;
	script->pump.frames = pump_frames;
	script->shell.clacks = script->pump.clacks = TRUE;
	if (frames < 2 || count > MAXIMUM_NODES_PER_ANIMATION || gun < 0 || gun >= count || shell <= 0 ||
		shell >= count || shell == gun || !(metre > 0.0f) ||
		!vr_shells_place(get_frame, data, (short)(frames - 1), gun, shell, &in, &palm))
	{
		return FALSE;
	}
	for (frame = 0; frame < frames; frame++)
	{
		if (!vr_shells_place(get_frame, data, frame, gun, shell, &place, &palm))
			return FALSE;
		if (vr_shells_apart(&place, &in) > away)
		{
			away = vr_shells_apart(&place, &in);
			from = frame;
		}
	}
	if (from == NONE)
		return FALSE;
	for (to = from; to < frames - 1; to++)
	{
		vr_shells_place(get_frame, data, to, gun, shell, &place, &palm);
		if (vr_shells_apart(&place, &in) < VR_SHELLS_IN * metre)
			break;
	}
	if (!vr_shells_step(&script->shell, _vr_reload_out, shell, from, from, get_frame, data) ||
		!vr_shells_step(&script->shell, _vr_reload_in, shell, from, to, get_frame, data) ||
		vr_shells_apart(&script->shell.steps[_vr_shell_set].palm_to,
			&script->shell.steps[_vr_shell_set].place_to) > VR_SHELLS_BY * metre)
	{
		return FALSE;
	}
	if (pump_frames > 1)
		vr_shells_learn_pump(script, pump_frames, count, parents, shell, metre, get_frame, pump_data);
	return TRUE;
}

void vr_shells_reset(
	struct vr_shells *shells)
{
	memset(shells, 0, sizeof(*shells));
	shells->apart_last = -1.0f;
}

unsigned long vr_shells_update(
	struct vr_shells *shells,
	struct vr_shells_script const *script,
	struct vr_shells_hand const *hand)
{
	struct vr_reload_step const *step = &script->shell.steps[_vr_shell_set];
	unsigned long result = vr_shells_pump(shells, script, hand);
	boolean had = shells->in_hand, taken = hand->taken;

	/* (what the hand set and the game cannot load after all) */
	if (!hand->loading && shells->set > hand->room)
		shells->set = hand->room;
	if (hand->trigger && !shells->unpumped)
		shells->due = FALSE;
	if (!hand->closed || !hand->free)
		shells->again = FALSE;
	/* (vr_input.c's shell is that one's until its grip opens) */
	if (shells->again)
		taken = FALSE;
	shells->in_hand = taken || (had && shells->again);
	shells->carried = shells->in_hand && had ? shells->carried + hand->seconds : 0.0f;
	if (had && !shells->in_hand)
		result |= 1UL << _vr_shells_let_go_bit;
	if (!hand->valid)
		return result;
	if (!shells->in_hand)
	{
		if (shells->again && hand->room > shells->set &&
			vr_shells_apart(&hand->palm, &step->palm_to) > VR_SHELLS_FRESH * hand->metre)
		{
			shells->in_hand = TRUE;
			result |= 1UL << _vr_shells_fresh_bit;
		}
		return result;
	}
	/* (not while the game loads it by itself: its button's reload) */
	if (hand->room > shells->set && (!hand->loading || shells->set > 0) &&
		(vr_shells_apart(&hand->palm, &step->palm_to) < VR_SHELLS_SETS * hand->metre ||
			(hand->shell_valid &&
				vr_shells_apart(&hand->shell, &step->place_to) < VR_SHELLS_SETS_SHELL * hand->metre)))
	{
		if (hand->empty && shells->set == 0)
		{
			shells->due = TRUE;
			shells->unpumped = hand->manual && script->pump.count > 0;
		}
		shells->set++;
		shells->set_carried = shells->carried;
		shells->in_hand = FALSE;
		shells->again = TRUE;
		result |= 1UL << _vr_shells_set_bit;
	}
	return result;
}

boolean vr_shells_loaded(
	struct vr_shells *shells)
{
	if (shells->set <= 0)
		return FALSE;
	return --shells->set == 0;
}

boolean vr_shells_ends(
	struct vr_shells const *shells,
	real elapsed,
	real whole,
	real tick_seconds,
	real soonest)
{
	return shells->set > 0 && elapsed + shells->set_carried / tick_seconds >= soonest * whole;
}

#endif
