/*
VR_MAGAZINE.C

The reload by hand, as it is seen (vr.reload_gesture; the gesture itself is
vr_input.c's). The free hand takes a magazine and brings it to the
weapon; the game then reloads as at a press of the button, over the same
time. Here:

- The magazine is drawn in the hand on its way: the weapon's own model, with
  nothing of it but that node of its first-person animations (the "magazine";
  the rocket launcher's "tubes"; the shotgun's shell, its "bullet"). It is
  not in the weapon meanwhile (a shell's place is never seen).
- How the hand holds it, its fingers too, is the game's: somewhere in the
  weapon's reload animation the hand carries the magazine, away from the
  weapon and still in the hand. The frame where it moves least in the hand is
  looked for once, as a weapon comes into the hand. The needler's and the
  flamethrower's animations have no such frame, and plasma weapons no
  reload: no hand has a magazine of those, and the needler is reloaded as its
  own animation does it, by a toss of the hand that holds it (vr_whip.c).
- Brought to the weapon, it goes from the hand into its place over
  VR_MAGAZINE_SETTLE seconds; and until the game has reloaded, the weapon
  stays as it rests in the player's hand, and the free hand the player's: the
  animation's hands would do again what the player has just done. The
  weapon's other parts move as animated (a bolt drawn back).
- With vr.reload_steps, the hand does the animation's own steps on the weapon
  (vr_reload.c): the game reloads from the first of them on, and each part is
  drawn as far along the animation as the hand has it. The shotgun's shells
  and its pump are vr_shells.c's; on another machine's server, which loads
  all of them once it began, it does so in its animation, and the pump alone
  is the hand's.

Nothing of the game's changes: the matrices are the drawn weapon's.
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_arms.h"
#include "vr_magazine.h"
#include "vr_math.h"
#include "vr_reload.h"
#include "vr_shells.h"
#include "math/real_math.h"
#include "models/model_animation_definitions.h"
#include "tag_files/tag_groups.h"

#include <math.h>
#include <string.h>

void platform_log(char const *format, ...);

/* ---------- constants */

/* the magazine is in the animation's hand where it is this far from its
place in the weapon, and no farther from the wrist (metres) */
#define VR_MAGAZINE_AWAY 0.06f
#define VR_MAGAZINE_REACH 0.45f
/* ... and moves in the hand less than this from the frame before (metres;
a turn as what is this far from its middle moves) */
#define VR_MAGAZINE_SLIP 0.004f
#define VR_MAGAZINE_ARM 0.05f
/* from the hand to its place in the weapon (seconds) */
#define VR_MAGAZINE_SETTLE 0.12f
/* the game begins to reload within this long of the gesture, or does not
(seconds: some ticks, the button's press among them) */
#define VR_MAGAZINE_WAIT 0.5f
/* the game's weapon is at rest again this long after a reload it ended
(seconds: its blend's 6 ticks, and one) */
#define VR_MAGAZINE_RESTS 0.24f
/* a weapon reloaded by a toss: its animation has it up by so much, and comes
down from there by so much in a frame at its fastest (radians) */
#define VR_MAGAZINE_TOSS_UP 0.35f
#define VR_MAGAZINE_TOSS_DOWN 0.04f
/* a shot's animation works the pump from this share of its way on; the
weapon is at rest in the hand this many frames after */
#define VR_MAGAZINE_PUMPS 0.1f
#define VR_MAGAZINE_SHOT_ENDS 3
/* the weapons remembered as not pumped yet */
#define VR_MAGAZINE_UNPUMPED 4
/* a part this far from its place is with the magazine, out of sight (metres) */
#define VR_MAGAZINE_GONE 0.15f

/* ---------- globals */

static struct
{
	/* the graph the hold was looked for in, and the node held (NONE: no such
	frame): the node it hangs from, and the axis of its own across the weapon */
	struct animation_graph *graph;
	struct model *hands;
	short count;
	boolean one_round;
	short node, gun, wrist;
	short across;
	short parents[MAXIMUM_NODES_PER_ANIMATION];
	boolean of_magazine[MAXIMUM_NODES_PER_ANIMATION];
	/* the hand's nodes and the magazine from the wrist */
	real_matrix4x3 hold[MAXIMUM_NODES_PER_ANIMATION];

	/* the steps of its reloads, empty and not (vr_reload.c), if its
	animations have them; the one in use, and how far it is */
	struct vr_reload_script scripts[2];
	struct animation *script_animations[2];
	boolean script_valid[2];
	/* only the empty weapon's reload ends with a lever for the hand (the
	sniper rifle's bolt): it is always that one */
	boolean whole_always;
	/* the step of the empty weapon's reload whose part is back before it
	begins (NONE); it began with rounds left, and that part goes back as the
	magazine comes out */
	short locked;
	boolean loaded;
	short script;
	struct vr_reload reload;
	/* the shotgun's shells and its pump, if its animations have them; what
	is heard of them; it rests in the hand as the game loads them */
	struct vr_shells_script shells_script;
	struct animation *shells_animations[2];
	boolean shells_valid, shells_active, pump_active, resting;
	/* the hand has brought a shell, and the game loads it and the others in
	its animation: that hand holds no fore-end meanwhile */
	boolean shell_brought;
	real resting_left;
	struct vr_shells shells;
	short shells_heard;
	long shells_weapon;
	boolean pump_heard;
	/* the shot's animation works the pump, from this frame on (NONE: it does
	not, and the game's is all there is); the frame it was in; the weapons put
	away with a shot's case in them */
	short fire_pumps, fire_frame;
	boolean pump_by_hand;
	long unpumped[VR_MAGAZINE_UNPUMPED];
	short unpumped_next;
	boolean of_hand[MAXIMUM_NODES_PER_ANIMATION];
	/* the free palm from the gun in the last frame */
	real_point3d palm;
	boolean palm_valid;
	/* the free hand has a part, or is by one its grip would take */
	boolean near;

	/* a weapon with no magazine to hold whose animation tosses it: what is
	heard of that as it comes down, and before; the hand has done it, the
	weapon rests in it as the game reloads */
	struct vr_reload_script toss;
	boolean toss_valid, tossed, toss_heard;

	/* the weapon as it last was idle, from its camera */
	long rest_weapon;
	real_matrix4x3 rest[MAXIMUM_NODES_PER_ANIMATION];

	/* the hand has the magazine; where it was last, from the weapon; how
	much of its way into the weapon is left (1 to 0) */
	boolean held;
	real_matrix4x3 held_from_gun;
	real settle;
	/* the weapon reloaded by hand (NONE), for how long, and whether the game
	reloads it yet */
	unsigned long reloads;
	boolean reloads_valid;
	long by_hand;
	boolean begun;
	real waited;
	/* since the last frame, a stall no more than a tenth */
	real seconds;

	boolean drawn_valid, was_drawn;
	real_matrix4x3 drawn[MAXIMUM_NODES_PER_ANIMATION];

	/* the magazine let fall, as it was */
	boolean fallen_from_hand;
	real_matrix4x3 fallen[MAXIMUM_NODES_PER_ANIMATION];
} vr_magazine = { NULL, NULL, 0, FALSE, NONE, NONE, NONE };

/* ---------- private code */

static real vr_magazine_apart(
	float const a[3],
	float const b[3])
{
	float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];

	return (real)sqrt(x * x + y * y + z * z);
}

/* the first node named with `name` that is of neither hand, or NONE */
static short vr_magazine_node(
	struct animation_graph *graph,
	char const *name,
	short count)
{
	short index;

	for (index = 1; index < count; index++)
	{
		char const *of = vr_arms_graph_node_name(graph, index);

		if (strstr(of, name) && !strstr(of, " l ") && !strstr(of, " r "))
			return index;
	}
	return NONE;
}

/* the hold from the frame of `animation` where the magazine moves least in
the hand, if less than `best`; what it moves there */
static real vr_magazine_learn_from(
	struct animation *animation,
	short count,
	boolean const *of_hand,
	real best)
{
	real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION], rest, last, from_gun, from_wrist;
	short frame, index;

	for (frame = 0; frame < animation->frame_count; frame++)
	{
		real slip;

		vr_arms_animated(animation, frame, vr_magazine.parents, count, matrices);
		vr_arms_detach(&matrices[vr_magazine.gun], &matrices[vr_magazine.node], &from_gun);
		vr_arms_detach(&matrices[vr_magazine.wrist], &matrices[vr_magazine.node], &from_wrist);
		if (frame == 0)
		{
			real_matrix4x3 const *magazine = &matrices[vr_magazine.node];

			/* (the weapon held ahead of the camera: across it is the camera's
			left) */
			rest = from_gun;
			vr_magazine.across = fabs(magazine->forward.j) > fabs(magazine->left.j) ?
				(fabs(magazine->forward.j) > fabs(magazine->up.j) ? 0 : 2) :
				(fabs(magazine->left.j) > fabs(magazine->up.j) ? 1 : 2);
		}
		else
		{
			slip = vr_magazine_apart(from_wrist.position.n, last.position.n) / VR_UNITS_PER_METRE +
				VR_MAGAZINE_ARM * (vr_magazine_apart(from_wrist.forward.n, last.forward.n) +
				vr_magazine_apart(from_wrist.up.n, last.up.n));
			if (slip < best &&
				vr_magazine_apart(from_gun.position.n, rest.position.n) > VR_MAGAZINE_AWAY * VR_UNITS_PER_METRE &&
				vr_magazine_apart(matrices[vr_magazine.node].position.n, matrices[vr_magazine.wrist].position.n) <
				VR_MAGAZINE_REACH * VR_UNITS_PER_METRE)
			{
				best = slip;
				for (index = 0; index < count; index++)
				{
					if (of_hand[index] || index == vr_magazine.node)
						vr_arms_detach(&matrices[vr_magazine.wrist], &matrices[index], &vr_magazine.hold[index]);
				}
			}
		}
		last = from_wrist;
	}
	return best;
}

/* a frame of the reload whose steps are looked for */
struct vr_magazine_animated
{
	struct animation *animation;
	struct animation_graph *graph;
	struct model *hands;
	short count;
};

static boolean vr_magazine_animated_frame(
	void *data,
	short frame,
	real_matrix4x3 *matrices,
	real_point3d *palm)
{
	struct vr_magazine_animated const *animated = data;
	real_point3d weapon;

	vr_arms_animated(animated->animation, frame, vr_magazine.parents, animated->count, matrices);
	return vr_arms_model_palms(matrices, animated->count, animated->graph, animated->hands, &weapon, palm);
}

/* the steps found, a line for each reload */
static void vr_magazine_script_told(
	struct vr_reload_script const *script,
	struct animation_graph *graph,
	boolean empty)
{
	static char const *const kinds[] = { "pulled", "home", "out", "in", "struck", "by itself" };
	char line[512];
	int length = 0;
	short index;

	for (index = 0; index < script->count && length >= 0 && length < (int)sizeof(line) - 1; index++)
	{
		struct vr_reload_step const *step = &script->steps[index];

		length += snprintf(line + length, sizeof(line) - length, "%s%s %s at %.2f-%.2f s", index ? ", " : "",
			vr_arms_graph_node_name(graph, step->part), kinds[step->kind],
			(real)step->from * vr_reload_frame_seconds(script), (real)step->to * vr_reload_frame_seconds(script));
	}
	platform_log("vr: the reload of the weapon%s: %s", empty ? ", empty" : "", length > 0 ? line : "no steps");
}

/* the steps of the weapon's reloads, empty and not */
static void vr_magazine_scripts_learn(
	struct vr_magazine_frame const *frame,
	short count)
{
	struct vr_magazine_animated animated;
	short index;

	animated.graph = frame->graph;
	animated.hands = frame->hands;
	animated.count = count;
	for (index = 0; index < 2; index++)
	{
		animated.animation = frame->animations[index];
		vr_magazine.script_animations[index] = animated.animation;
		vr_magazine.script_valid[index] = !frame->one_round && animated.animation &&
			animated.animation->type == _animation_base && animated.animation->node_count == count &&
			vr_reload_learn(&vr_magazine.scripts[index], animated.animation->frame_count, count,
				vr_magazine.parents, vr_magazine.gun, vr_magazine.node, VR_UNITS_PER_METRE,
				vr_magazine_animated_frame, &animated);
		vr_magazine.scripts[index].frame_seconds = frame->frame_seconds[index];
		if (vr_magazine.script_valid[index])
			vr_magazine_script_told(&vr_magazine.scripts[index], frame->graph, index == 0);
	}
	vr_magazine.locked = vr_magazine.script_valid[0] ? vr_reload_locked(&vr_magazine.scripts[0]) : NONE;
	vr_magazine.whole_always = vr_magazine.script_valid[0] && vr_magazine.script_valid[1] &&
		vr_reload_levered(&vr_magazine.scripts[0]) && !vr_reload_levered(&vr_magazine.scripts[1]);
}

/* the frame of the shot's animation in which the weapon's pump leaves its
place, if it goes back and home in it (NONE: it does not) */
static short vr_magazine_fire_learn(
	struct animation *fire,
	short count)
{
	struct vr_shells_script const *script = &vr_magazine.shells_script;
	real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION], from_gun;
	real_point3d rest;
	real most = 0.0f;
	short frame, leaves = NONE;

	if (!script->pump.count || !fire || fire->type != _animation_base || fire->node_count != count)
		return NONE;
	for (frame = 0; frame < fire->frame_count; frame++)
	{
		real away;

		vr_arms_animated(fire, frame, vr_magazine.parents, count, matrices);
		vr_arms_detach(&matrices[vr_magazine.gun], &matrices[script->part], &from_gun);
		if (frame == 0)
			rest = from_gun.position;
		away = vr_magazine_apart(from_gun.position.n, rest.n) / script->travel;
		if (leaves == NONE && away > VR_MAGAZINE_PUMPS)
			leaves = frame;
		most = MAX(most, away);
	}
	return most > 0.5f ? leaves : NONE;
}

/* the shells of a weapon loaded one at a time, and its pump */
static void vr_magazine_shells_learn(
	struct vr_magazine_frame const *frame,
	short count)
{
	struct vr_magazine_animated animated, pump;
	struct animation *pumps = frame->pump && frame->pump->type == _animation_base &&
		frame->pump->node_count == count ? frame->pump : NULL;

	animated.graph = frame->graph;
	animated.hands = frame->hands;
	animated.count = count;
	animated.animation = frame->animations[0];
	pump = animated;
	pump.animation = pumps;
	vr_magazine.shells_animations[0] = animated.animation;
	vr_magazine.shells_animations[1] = pumps;
	vr_magazine.shells_valid = animated.animation && animated.animation->type == _animation_base &&
		animated.animation->node_count == count &&
		vr_shells_learn(&vr_magazine.shells_script, animated.animation->frame_count,
			(short)(pumps ? pumps->frame_count : 0), count, vr_magazine.parents, vr_magazine.gun, vr_magazine.node,
			VR_UNITS_PER_METRE, vr_magazine_animated_frame, &animated, &pump);
	vr_magazine.shells_script.shell.frame_seconds = frame->frame_seconds[0];
	vr_magazine.shells_script.pump.frame_seconds = frame->pump_seconds;
	vr_magazine.fire_pumps = vr_magazine.shells_valid ? vr_magazine_fire_learn(frame->fire, count) : NONE;
	if (vr_magazine.shells_valid)
	{
		platform_log("vr: a shell goes in at %.0f, %.0f, %.0f cm of the gun, the palm at %.0f, %.0f, %.0f; its pump goes back %.1f cm",
			(double)vr_magazine.shells_script.shell.steps[_vr_shell_set].place_to.x / VR_UNITS_PER_METRE * 100.0,
			(double)vr_magazine.shells_script.shell.steps[_vr_shell_set].place_to.y / VR_UNITS_PER_METRE * 100.0,
			(double)vr_magazine.shells_script.shell.steps[_vr_shell_set].place_to.z / VR_UNITS_PER_METRE * 100.0,
			(double)vr_magazine.shells_script.shell.steps[_vr_shell_set].palm_to.x / VR_UNITS_PER_METRE * 100.0,
			(double)vr_magazine.shells_script.shell.steps[_vr_shell_set].palm_to.y / VR_UNITS_PER_METRE * 100.0,
			(double)vr_magazine.shells_script.shell.steps[_vr_shell_set].palm_to.z / VR_UNITS_PER_METRE * 100.0,
			vr_magazine.shells_script.pump.count ?
				(double)vr_magazine.shells_script.travel / VR_UNITS_PER_METRE * 100.0 : 0.0);
	}
}

/* a reload in which the hand that holds the weapon tosses it and stops it
short (the needler's): from the frame where it comes down fastest it is what
a whip does */
static void vr_magazine_toss_learn(
	struct vr_magazine_frame const *frame,
	short count)
{
	struct animation *animation = frame->animations[0] ? frame->animations[0] : frame->animations[1];
	real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION];
	struct vr_reload_script *toss = &vr_magazine.toss;
	real rest = 0.0f, last = 0.0f, most = 0.0f, fastest = VR_MAGAZINE_TOSS_DOWN;
	short wrist, gun, index, top = 0, down = NONE;

	/* (what hangs from the wrist of the weapon's hand and is no finger) */
	wrist = vr_arms_weapon_hand(frame->graph, frame->hands, count, vr_magazine.parents);
	for (gun = 1; gun < count; gun++)
	{
		char const *of = vr_arms_graph_node_name(frame->graph, gun);

		if (vr_magazine.parents[gun] == wrist && !strstr(of, " l ") && !strstr(of, " r "))
			break;
	}
	if (wrist == NONE || gun == count || !animation || animation->type != _animation_base ||
		animation->node_count != count)
	{
		return;
	}
	for (index = 0; index < animation->frame_count; index++)
	{
		real up;

		vr_arms_animated(animation, index, vr_magazine.parents, count, matrices);
		up = (real)asin(PIN(matrices[gun].forward.k, -1.0f, 1.0f));
		if (index == 0)
			rest = last = up;
		if (up - rest > most)
		{
			most = up - rest;
			top = index;
			down = NONE;
			fastest = VR_MAGAZINE_TOSS_DOWN;
		}
		else if (last - up > fastest)
		{
			fastest = last - up;
			down = index;
		}
		last = up;
	}
	if (most < VR_MAGAZINE_TOSS_UP || down == NONE)
		return;
	memset(toss, 0, sizeof(*toss));
	toss->gun = gun;
	toss->magazine = gun;
	toss->frames = animation->frame_count;
	toss->frame_seconds = frame->frame_seconds[frame->animations[0] ? 0 : 1];
	toss->count = 2;
	toss->steps[0].kind = toss->steps[1].kind = _vr_reload_own;
	toss->steps[0].part = toss->steps[1].part = gun;
	toss->steps[0].to = top;
	toss->steps[1].from = down;
	toss->steps[1].to = (short)(toss->frames - 1);
	vr_magazine.script_animations[0] = animation;
	vr_magazine.gun = gun;
	memset(vr_magazine.of_magazine, 0, sizeof(vr_magazine.of_magazine));
	vr_magazine.toss_valid = TRUE;
	platform_log("vr: the weapon's reload is a toss: up %.0f degrees by frame %d of %d, down at %d",
		(double)most * 57.29578, top, toss->frames, down);
}

/* the weapon's magazine among its graph's nodes, and how the hand holds it */
static void vr_magazine_learn(
	struct vr_magazine_frame const *frame,
	short count)
{
	struct animation_graph *graph = frame->graph;
	real best = VR_MAGAZINE_SLIP;
	short index;

	vr_magazine.graph = graph;
	vr_magazine.hands = frame->hands;
	vr_magazine.count = count;
	vr_magazine.one_round = frame->one_round;
	vr_magazine.node = NONE;
	vr_magazine.script_valid[0] = vr_magazine.script_valid[1] = vr_magazine.shells_valid = FALSE;
	vr_magazine.toss_valid = vr_magazine.tossed = FALSE;
	vr_reload_reset(&vr_magazine.reload);
	vr_magazine.wrist = vr_arms_off_hand(graph, frame->hands, count, vr_magazine.of_hand, vr_magazine.parents);
	if (vr_magazine.wrist == NONE)
		return;
	if (frame->one_round)
	{
		vr_magazine.node = vr_magazine_node(graph, "bullet", count);
	}
	else
	{
		vr_magazine.node = vr_magazine_find(graph, count);
	}
	if (vr_magazine.node == NONE)
		return;
	vr_magazine.gun = vr_magazine.parents[vr_magazine.node];
	if (vr_magazine.gun == NONE)
	{
		vr_magazine.node = NONE;
		return;
	}
	for (index = 0; index < count; index++)
	{
		vr_magazine.of_magazine[index] = index == vr_magazine.node ||
			(vr_magazine.parents[index] != NONE && vr_magazine.of_magazine[vr_magazine.parents[index]]);
	}
	for (index = 0; index < 2; index++)
	{
		struct animation *animation = frame->animations[index];

		if (animation && animation->type == _animation_base && animation->node_count == count)
			best = vr_magazine_learn_from(animation, count, vr_magazine.of_hand, best);
	}
	if (!(best < VR_MAGAZINE_SLIP))
		vr_magazine.node = NONE;
	else if (frame->one_round)
		vr_magazine_shells_learn(frame, count);
	else
		vr_magazine_scripts_learn(frame, count);
}

/* the magazine's nodes at `place`, those under it as in `matrices` */
static void vr_magazine_put(
	real_matrix4x3 const *matrices,
	real_matrix4x3 const *place,
	real_matrix4x3 *out)
{
	real_matrix4x3 const was = matrices[vr_magazine.node];
	short index;

	for (index = vr_magazine.node; index < vr_magazine.count; index++)
	{
		if (vr_magazine.of_magazine[index])
		{
			real_matrix4x3 local;

			vr_arms_detach(&was, &matrices[index], &local);
			vr_arms_attach(place, &local, &out[index]);
		}
	}
}

/* the weapon as it rests in the hand: its parts but the magazine as they are
animated, from the weapon */
static void vr_magazine_rest(
	real_matrix4x3 *matrices,
	real_matrix4x3 const *camera)
{
	real_matrix4x3 animated[MAXIMUM_NODES_PER_ANIMATION];
	boolean part[MAXIMUM_NODES_PER_ANIMATION];
	short index;

	memcpy(animated, matrices, sizeof(animated[0]) * vr_magazine.count);
	for (index = 0; index < vr_magazine.count; index++)
	{
		short parent = vr_magazine.parents[index];

		part[index] = parent != NONE && !vr_magazine.of_magazine[index] && (parent == vr_magazine.gun || part[parent]);
		if (part[index])
		{
			real_matrix4x3 local;

			vr_arms_detach(&animated[parent], &animated[index], &local);
			vr_arms_attach(&matrices[parent], &local, &matrices[index]);
		}
		else
		{
			vr_arms_attach(camera, &vr_magazine.rest[index], &matrices[index]);
		}
	}
}

/* `matrix` on its way from `from` to `to`, by `t` (0 to 1) */
static void vr_magazine_between(
	real_matrix4x3 const *from,
	real_matrix4x3 const *to,
	float t,
	real_matrix4x3 *matrix)
{
	float forward[3], up[3];
	int k;

	*matrix = *to;
	for (k = 0; k < 3; k++)
	{
		matrix->position.n[k] = from->position.n[k] + (to->position.n[k] - from->position.n[k]) * t;
		forward[k] = from->forward.n[k] + (to->forward.n[k] - from->forward.n[k]) * t;
		up[k] = from->up.n[k] + (to->up.n[k] - from->up.n[k]) * t;
	}
	vr_arms_set_axes(matrix, forward, up, vr_arms_winding(to));
}

/* the weapon's parts as far along its reload's animation as the hand has
them, the weapon as it rests in the hand */
static void vr_magazine_parts(
	real_matrix4x3 *matrices,
	real_matrix4x3 const *camera)
{
	struct vr_reload_script const *script = &vr_magazine.scripts[vr_magazine.script];
	struct animation *animation = vr_magazine.script_animations[vr_magazine.script];
	real_matrix4x3 at[2][MAXIMUM_NODES_PER_ANIMATION], home[MAXIMUM_NODES_PER_ANIMATION];
	boolean part[MAXIMUM_NODES_PER_ANIMATION], gone[MAXIMUM_NODES_PER_ANIMATION];
	short posed[2] = { NONE, NONE };
	short index, side, out;

	for (out = 0; out < script->count && script->steps[out].kind != _vr_reload_out; out++)
		;
	vr_arms_animated(animation, (short)(script->frames - 1), vr_magazine.parents, vr_magazine.count, home);
	for (index = 0; index < vr_magazine.count; index++)
	{
		short parent = vr_magazine.parents[index], first;
		real_matrix4x3 local[2], rest, between;
		real frame;

		vr_arms_attach(camera, &vr_magazine.rest[index], &matrices[index]);
		part[index] = parent != NONE && (parent == vr_magazine.gun || part[parent]);
		gone[index] = part[index] && parent != vr_magazine.gun && gone[parent];
		if (!part[index])
			continue;
		frame = vr_reload_part_frame(&vr_magazine.reload, script, index);
		if (vr_magazine.loaded && vr_magazine.script == 0 && vr_magazine.locked != NONE &&
			index == script->steps[vr_magazine.locked].part && vr_magazine.reload.next <= out)
		{
			frame = (real)(script->frames - 1);
		}
		first = (short)frame;
		for (side = 0; side < 2; side++)
		{
			short wanted = first + side < script->frames ? (short)(first + side) : (short)(script->frames - 1);

			if (posed[side] != wanted)
				vr_arms_animated(animation, wanted, vr_magazine.parents, vr_magazine.count, at[side]);
			posed[side] = wanted;
			vr_arms_detach(&at[side][parent], &at[side][index], &local[side]);
		}
		vr_magazine_between(&local[0], &local[1], (float)(frame - first), &between);
		vr_arms_attach(&matrices[parent], &between, &matrices[index]);
		/* (a round goes with the magazine, out of the weapon) */
		vr_arms_detach(&home[parent], &home[index], &rest);
		gone[index] = !vr_magazine.of_magazine[index] && !vr_reload_lever(script, index) && (gone[index] ||
			vr_magazine_apart(between.position.n, rest.position.n) > VR_MAGAZINE_GONE * VR_UNITS_PER_METRE);
		if (gone[index])
			matrices[index].scale = 0.0f;
	}
}

/* an empty weapon whose reload begins with a part already back (the pistol's
slide, the sniper rifle's bolt) has it back from the last shot on, where the
game shows it only as it is reloaded */
static void vr_magazine_locked(
	real_matrix4x3 *matrices)
{
	struct vr_reload_step const *step;
	real_matrix4x3 at[MAXIMUM_NODES_PER_ANIMATION], local;
	short parent, frame;

	if (!vr_magazine.script_valid[0] || vr_magazine.locked == NONE)
		return;
	step = &vr_magazine.scripts[0].steps[vr_magazine.locked];
	frame = step->kind == _vr_reload_own ? step->to : step->from;
	parent = vr_magazine.parents[step->part];
	vr_arms_animated(vr_magazine.script_animations[0], frame, vr_magazine.parents, vr_magazine.count, at);
	vr_arms_detach(&at[parent], &at[step->part], &local);
	vr_arms_attach(&matrices[parent], &local, &matrices[step->part]);
}

/* the hand on the weapon's parts this frame: what comes of it
(vr_reload.h's bits) */
static unsigned long vr_magazine_steps(
	real_matrix4x3 *matrices,
	struct vr_magazine_frame const *frame)
{
	struct vr_reload_hand hand;
	real_matrix4x3 gun, palm, from_gun;
	unsigned long bits;
	boolean in_hand = vr_magazine.reload.in_hand;
	short index;
	int k;

	if (!vr_magazine.reload.begun)
	{
		vr_magazine.script = frame->empty || vr_magazine.whole_always ? 0 : 1;
		vr_magazine.loaded = !frame->empty;
		if (!vr_magazine.script_valid[vr_magazine.script])
			vr_magazine.script = (short)!vr_magazine.script;
	}
	memset(&hand, 0, sizeof(hand));
	vr_arms_attach(&frame->camera, &vr_magazine.rest[vr_magazine.gun], &gun);
	palm = gun;
	palm.position = frame->palm;
	vr_arms_detach(&gun, &palm, &from_gun);
	hand.palm = from_gun.position;
	hand.valid = frame->palm_valid;
	for (k = 0; k < 3 && hand.valid && vr_magazine.palm_valid; k++)
		hand.velocity.n[k] = (hand.palm.n[k] - vr_magazine.palm.n[k]) / vr_magazine.seconds;
	vr_magazine.palm = hand.palm;
	vr_magazine.palm_valid = hand.valid;
	hand.free = frame->hand_free;
	hand.closed = frame->hand_closed;
	hand.magazine = frame->held;
	hand.wanted = frame->wanted;
	hand.reloading = frame->game_reloads;
	hand.trigger = frame->trigger;
	hand.seconds = vr_magazine.seconds;
	hand.metre = VR_UNITS_PER_METRE;
	bits = vr_reload_update(&vr_magazine.reload, &vr_magazine.scripts[vr_magazine.script], &hand);
	if (bits & (1UL << _vr_reload_dropped_bit))
	{
		/* (from the hand, where it was drawn last; or out of the weapon) */
		vr_magazine.fallen_from_hand = in_hand;
		for (index = 0; index < vr_magazine.count; index++)
		{
			if (!vr_magazine.of_magazine[index])
				continue;
			if (in_hand)
				vr_magazine.fallen[index] = vr_magazine.drawn[index];
			else
				vr_arms_attach(&frame->camera, &vr_magazine.rest[index], &vr_magazine.fallen[index]);
		}
	}
	vr_magazine.near = vr_magazine.reload.held || vr_magazine.reload.in_hand ||
		vr_reload_reach(&vr_magazine.reload, &vr_magazine.scripts[vr_magazine.script], &hand) != NONE;
	if (vr_magazine.reload.begun)
	{
		vr_magazine.held = vr_magazine.reload.in_hand;
		vr_magazine.by_hand = frame->weapon_index;
		vr_magazine_parts(matrices, &frame->camera);
	}
	else
	{
		vr_magazine.held = frame->held;
		vr_magazine.by_hand = NONE;
		if (frame->empty && !frame->game_reloads)
			vr_magazine_locked(matrices);
	}
	return bits;
}

/* a weapon that a whip reloads: it is heard at once, from where its animation
comes down, and it rests in the hand, which has done all of it */
static void vr_magazine_tossed(
	real_matrix4x3 *matrices,
	struct vr_magazine_frame const *frame)
{
	vr_magazine.toss_heard = FALSE;
	if (!vr_magazine.toss_valid || vr_magazine.rest_weapon != frame->weapon_index)
	{
		vr_magazine.tossed = FALSE;
		return;
	}
	if (frame->whipped)
	{
		vr_magazine.tossed = vr_magazine.toss_heard = TRUE;
		vr_magazine.begun = FALSE;
		vr_magazine.waited = 0.0f;
	}
	if (!vr_magazine.tossed)
		return;
	vr_magazine.waited += vr_magazine.seconds;
	if (frame->reloading)
		vr_magazine.begun = TRUE;
	else if (vr_magazine.begun || vr_magazine.waited > VR_MAGAZINE_WAIT)
		vr_magazine.tossed = FALSE;
	/* (the needles grow back as the game has them) */
	if (vr_magazine.tossed && vr_magazine.begun)
	{
		vr_magazine.by_hand = frame->weapon_index;
		vr_magazine_rest(matrices, &frame->camera);
	}
}

/* the pump as far back as the second hand has it, and that hand with it */
static void vr_magazine_pumped(
	real_matrix4x3 *matrices)
{
	struct vr_shells_script const *script = &vr_magazine.shells_script;
	real_matrix4x3 const *gun = &matrices[vr_magazine.gun];
	real_matrix4x3 rest, pumped;
	real_vector3d moved;
	boolean part[MAXIMUM_NODES_PER_ANIMATION];
	short index;
	int k;

	if (!script->pump.count || !(vr_magazine.shells.pump > 0.0f || (vr_magazine.pump_by_hand && vr_magazine.fire_frame != NONE)))
		return;
	vr_arms_detach(&vr_magazine.rest[vr_magazine.gun], &vr_magazine.rest[script->part], &rest);
	for (k = 0; k < 3; k++)
		rest.position.n[k] += script->way.n[k] * script->travel * vr_magazine.shells.pump;
	vr_arms_attach(gun, &rest, &pumped);
	for (k = 0; k < 3; k++)
		moved.n[k] = pumped.position.n[k] - matrices[script->part].position.n[k];
	for (index = 0; index < vr_magazine.count; index++)
	{
		part[index] = index == script->part || (index > 0 && vr_magazine.parents[index] != NONE &&
			part[vr_magazine.parents[index]]);
		for (k = 0; k < 3 && (part[index] || vr_magazine.of_hand[index]); k++)
			matrices[index].position.n[k] += moved.n[k];
	}
}

/* the weapon's shot, whose animation works the pump: it kicks as animated,
and rests in the hand from where the animation's own hand would pull. Whether
a shot begins this frame */
static boolean vr_magazine_shot(
	real_matrix4x3 *matrices,
	struct vr_magazine_frame const *frame)
{
	short was = vr_magazine.fire_frame, index;

	vr_magazine.pump_by_hand = frame->pump_by_hand && vr_magazine.fire_pumps != NONE;
	vr_magazine.fire_frame = frame->fire_frame;
	if (!vr_magazine.pump_by_hand || frame->fire_frame == NONE)
		return FALSE;
	if (frame->fire_frame >= vr_magazine.fire_pumps)
	{
		float t = MIN((float)(frame->fire_frame - vr_magazine.fire_pumps + 1) / VR_MAGAZINE_SHOT_ENDS, 1.0f);

		for (index = 0; index < vr_magazine.count; index++)
		{
			real_matrix4x3 rest, now = matrices[index];

			vr_arms_attach(&frame->camera, &vr_magazine.rest[index], &rest);
			vr_magazine_between(&now, &rest, t, &matrices[index]);
		}
	}
	return was == NONE || frame->fire_frame < was;
}

/* a weapon put away before its pump was worked is as it was when it comes
back: `unpumped` as it is now, or (`recall`) as it was */
static boolean vr_magazine_unpumped(
	long weapon_index,
	boolean unpumped,
	boolean recall)
{
	short index;

	for (index = 0; index < VR_MAGAZINE_UNPUMPED && vr_magazine.unpumped[index] != weapon_index; index++)
		;
	if (recall)
		return index < VR_MAGAZINE_UNPUMPED;
	if (unpumped && index == VR_MAGAZINE_UNPUMPED)
	{
		vr_magazine.unpumped[vr_magazine.unpumped_next] = weapon_index;
		vr_magazine.unpumped_next = (short)((vr_magazine.unpumped_next + 1) % VR_MAGAZINE_UNPUMPED);
	}
	else if (!unpumped && index < VR_MAGAZINE_UNPUMPED)
		vr_magazine.unpumped[index] = NONE;
	return unpumped;
}

/* the shells, where the hand sets them, and the pump this frame: what comes of
it (vr_shells.h's bits) */
static unsigned long vr_magazine_shells(
	real_matrix4x3 *matrices,
	struct vr_magazine_frame const *frame)
{
	struct vr_shells_hand hand;
	real_matrix4x3 gun, palm, from_gun;
	unsigned long bits;
	short index;

	memset(&hand, 0, sizeof(hand));
	vr_arms_attach(&frame->camera, &vr_magazine.rest[vr_magazine.gun], &gun);
	palm = gun;
	palm.position = frame->palm;
	vr_arms_detach(&gun, &palm, &from_gun);
	hand.palm = from_gun.position;
	hand.valid = frame->palm_valid;
	/* (drawn in the hand in the last frame, from the weapon) */
	hand.shell = vr_magazine.held_from_gun.position;
	hand.shell_valid = vr_magazine.held && vr_magazine.was_drawn;
	hand.free = frame->shells && frame->hand_free;
	hand.closed = frame->shells && frame->hand_closed;
	hand.taken = frame->shells && frame->held;
	hand.room = frame->room;
	hand.empty = frame->empty;
	hand.loading = frame->game_reloads;
	hand.trigger = frame->trigger_held;
	hand.shot = vr_magazine_shot(matrices, frame);
	hand.manual = vr_magazine.pump_by_hand;
	hand.worked = frame->pump_worked || frame->whipped;
	hand.on_pump = frame->on_pump;
	hand.squeeze = frame->squeeze;
	hand.main = frame->places[0];
	hand.off = frame->places[1];
	hand.apart = vr_magazine_apart(hand.main.n, hand.off.n);
	hand.seconds = vr_magazine.seconds;
	hand.metre = VR_UNITS_PER_METRE;
	bits = vr_shells_update(&vr_magazine.shells, &vr_magazine.shells_script, &hand);
	vr_magazine_unpumped(frame->weapon_index, vr_magazine.shells.unpumped, FALSE);
	if (bits & (1UL << _vr_shells_set_bit))
	{
		vr_magazine.resting = TRUE;
		vr_magazine.pump_heard = FALSE;
		vr_magazine.shells_heard = _vr_shell_set;
	}
	else
	{
		short const pumped = (short)(bits & (1UL << _vr_shells_pump_home_bit) ? _vr_pump_home :
			bits & (1UL << _vr_shells_pump_back_bit) ? _vr_pump_back :
			bits & (1UL << _vr_shells_pump_starts_bit) ? _vr_pump_starts : NONE);

		vr_magazine.pump_heard = pumped != NONE;
		vr_magazine.shells_heard = pumped;
		/* (a shot's own pump is heard already, if the game's works) */
		if (pumped != NONE && !frame->idle && !vr_magazine.resting && !vr_magazine.pump_by_hand)
			vr_magazine.shells_heard = NONE;
	}
	if (!frame->shells)
	{
		vr_magazine_pumped(matrices);
		return bits;
	}
	/* as it rests in the hand while the game loads what that set, shows its
	own end of it, and goes over from that to the weapon at rest; not once the
	game loads it by itself, or it is to fire */
	if (vr_magazine.shells.set > 0 || (frame->reloading && !frame->game_reloads))
		vr_magazine.resting_left = VR_MAGAZINE_RESTS;
	else
		vr_magazine.resting_left -= vr_magazine.seconds;
	if (vr_magazine.shells.set <= 0 && (frame->game_reloads ||
		(!frame->reloading && (frame->idle || frame->trigger_held || !(vr_magazine.resting_left > 0.0f)))))
	{
		vr_magazine.resting = FALSE;
	}
	/* (what is set waits for a shot, which moves the weapon as always) */
	if (vr_magazine.shells.set > 0)
	{
		if (frame->trigger_held && !frame->reloading)
			vr_magazine.resting = FALSE;
		else if (frame->idle || frame->reloading)
			vr_magazine.resting = TRUE;
	}
	if (vr_magazine.resting)
	{
		for (index = 0; index < vr_magazine.count; index++)
			vr_arms_attach(&frame->camera, &vr_magazine.rest[index], &matrices[index]);
	}
	vr_magazine_pumped(matrices);
	vr_magazine.held = vr_magazine.shells.in_hand;
	vr_magazine.by_hand = vr_magazine.resting ? frame->weapon_index : NONE;
	vr_magazine.near = vr_magazine.shells.in_hand || vr_magazine.shells.again;
	return bits;
}

/* ---------- public code */

short vr_magazine_find(
	struct animation_graph *graph,
	short count)
{
	static char const *const names[] = { "magazine", "tubes", "ammo" };
	short index, node = NONE;

	for (index = 0; index < (short)(sizeof(names) / sizeof(names[0])) && node == NONE; index++)
		node = vr_magazine_node(graph, names[index], count);
	return node;
}

real_matrix4x3 const *vr_magazine_fallen(
	boolean *from_hand)
{
	*from_hand = vr_magazine.fallen_from_hand;
	return vr_magazine.fallen;
}

void vr_magazine_reset(
	void)
{
	short index;

	memset(&vr_magazine, 0, sizeof(vr_magazine));
	vr_magazine.node = vr_magazine.gun = vr_magazine.wrist = NONE;
	vr_magazine.rest_weapon = vr_magazine.by_hand = NONE;
	vr_magazine.fire_pumps = vr_magazine.fire_frame = NONE;
	for (index = 0; index < VR_MAGAZINE_UNPUMPED; index++)
		vr_magazine.unpumped[index] = NONE;
	vr_shells_reset(&vr_magazine.shells);
}

void vr_magazine_none(
	void)
{
	vr_magazine.held = vr_magazine.drawn_valid = FALSE;
	vr_magazine.by_hand = NONE;
	vr_magazine.settle = 0.0f;
	vr_magazine.reloads_valid = FALSE;
	vr_magazine.palm_valid = vr_magazine.near = FALSE;
	vr_magazine.shells_active = vr_magazine.pump_active = vr_magazine.resting = FALSE;
	vr_magazine.tossed = vr_magazine.pump_by_hand = FALSE;
	vr_magazine.shells_weapon = NONE;
	vr_shells_reset(&vr_magazine.shells);
	vr_reload_reset(&vr_magazine.reload);
}

unsigned long vr_magazine_weapon(
	real_matrix4x3 *matrices,
	short count,
	struct vr_magazine_frame const *frame)
{
	boolean brought = vr_magazine.reloads_valid && frame->reloads != vr_magazine.reloads;
	unsigned long shells = 0;
	short index;

	vr_magazine.was_drawn = vr_magazine.drawn_valid;
	vr_magazine.drawn_valid = vr_magazine.near = FALSE;
	vr_magazine.reloads = frame->reloads;
	vr_magazine.reloads_valid = TRUE;
	vr_magazine.seconds = frame->seconds > 0.0f && frame->seconds < 0.1f ? frame->seconds : 0.1f;
	if (vr_magazine.graph != frame->graph || vr_magazine.hands != frame->hands || vr_magazine.count != count ||
		vr_magazine.one_round != frame->one_round)
	{
		vr_magazine_learn(frame, count);
		if (vr_magazine.node == NONE && vr_magazine.wrist != NONE)
			vr_magazine_toss_learn(frame, count);
		vr_magazine.held = FALSE;
		vr_magazine.settle = 0.0f;
	}
	if (frame->idle)
	{
		vr_magazine.rest_weapon = frame->weapon_index;
		for (index = 0; index < count; index++)
			vr_arms_detach(&frame->camera, &matrices[index], &vr_magazine.rest[index]);
	}
	if (vr_magazine.node == NONE)
	{
		vr_magazine.held = FALSE;
		vr_magazine.by_hand = NONE;
		/* (nothing of a shotgun's, in the hand before it: its pump would hold
		this one's trigger) */
		vr_magazine.shells_active = vr_magazine.pump_active = vr_magazine.resting = FALSE;
		vr_magazine.pump_by_hand = FALSE;
		vr_magazine.shells_weapon = NONE;
		vr_shells_reset(&vr_magazine.shells);
		vr_magazine_tossed(matrices, frame);
		return 0;
	}
	if (vr_magazine.by_hand != NONE && vr_magazine.by_hand != frame->weapon_index)
		vr_reload_reset(&vr_magazine.reload);
	if (!(frame->steps && vr_magazine.shells_valid) || vr_magazine.shells_weapon != frame->weapon_index ||
		(vr_magazine.shells_active && !frame->shells))
	{
		vr_magazine.shells_active = vr_magazine.pump_active = vr_magazine.resting = FALSE;
		vr_magazine.shells_weapon = frame->weapon_index;
		vr_shells_reset(&vr_magazine.shells);
		/* (as it was put away; and a shot that is on is none of this frame's) */
		vr_magazine.shells.unpumped = vr_magazine_unpumped(frame->weapon_index, FALSE, TRUE);
		vr_magazine.fire_frame = frame->fire_frame;
		vr_magazine.pump_by_hand = FALSE;
	}
	if (frame->steps && (vr_magazine.script_valid[0] || vr_magazine.script_valid[1]) &&
		vr_magazine.rest_weapon == frame->weapon_index)
	{
		boolean held = vr_magazine.held;
		unsigned long bits = vr_magazine_steps(matrices, frame);

		/* (in: from the hand into its place) */
		if (held && !vr_magazine.held && (bits & (1UL << _vr_reload_done_bit)))
			vr_magazine.settle = 1.0f;
		else if (vr_magazine.held)
			vr_magazine.settle = 0.0f;
		return bits;
	}
	vr_reload_reset(&vr_magazine.reload);
	if (frame->steps && vr_magazine.shells_valid && vr_magazine.rest_weapon == frame->weapon_index)
	{
		vr_magazine.shells_active = frame->shells;
		vr_magazine.pump_active = TRUE;
		shells = vr_magazine_shells(matrices, frame);
		if (shells & (1UL << _vr_shells_set_bit))
			vr_magazine.settle = 1.0f;
		else if (vr_magazine.held)
			vr_magazine.settle = 0.0f;
		shells <<= VR_MAGAZINE_SHELLS;
		if (frame->shells)
			return shells;
	}
	if (brought && !frame->one_round && vr_magazine.rest_weapon == frame->weapon_index)
	{
		vr_magazine.by_hand = frame->weapon_index;
		vr_magazine.begun = FALSE;
		vr_magazine.waited = 0.0f;
		vr_magazine.settle = vr_magazine.held ? 1.0f : 0.0f;
	}
	vr_magazine.held = frame->held;
	/* (the animation turns the weapon in the hand: two hands on it would aim
	it across) */
	if (frame->one_round)
	{
		if (brought)
		{
			vr_magazine.shell_brought = TRUE;
			vr_magazine.waited = 0.0f;
		}
		vr_magazine.waited += vr_magazine.seconds;
		if (!frame->hand_closed || (!frame->reloading && vr_magazine.waited > VR_MAGAZINE_WAIT))
			vr_magazine.shell_brought = FALSE;
		vr_magazine.near = vr_magazine.held || vr_magazine.shell_brought;
	}
	if (vr_magazine.by_hand != NONE)
	{
		vr_magazine.waited += vr_magazine.seconds;
		if (vr_magazine.by_hand != frame->weapon_index ||
			(!frame->reloading && (vr_magazine.begun || vr_magazine.waited > VR_MAGAZINE_WAIT)))
		{
			vr_magazine.by_hand = NONE;
		}
		else if (frame->reloading)
		{
			vr_magazine.begun = TRUE;
			vr_magazine_rest(matrices, &frame->camera);
		}
	}
	return shells;
}

void vr_magazine_reload(
	struct vr_magazine_reload *out)
{
	struct vr_reload const *reload = &vr_magazine.reload;
	struct vr_reload_script const *script = &vr_magazine.scripts[vr_magazine.script];
	short index;

	memset(out, 0, sizeof(*out));
	out->unheld = vr_magazine.graph && vr_magazine.node == NONE;
	out->pump_by_hand = vr_magazine.pump_active && vr_magazine.pump_by_hand;
	out->unpumped = out->pump_by_hand && vr_magazine.shells.unpumped;
	out->spent = out->pump_by_hand && vr_magazine.shells.spent;
	if (vr_magazine.shells_active)
	{
		out->steps = TRUE;
		out->near = vr_magazine.near;
		out->part = vr_magazine.held;
		out->begun = vr_magazine.shells.again || vr_magazine.shells.set > 0;
		out->fed = vr_magazine.shells.again;
		out->step = vr_magazine.shells.set;
		return;
	}
	out->steps = vr_magazine.node != NONE && (vr_magazine.script_valid[0] || vr_magazine.script_valid[1]);
	out->near = vr_magazine.near;
	out->begun = reload->begun;
	out->part = reload->held || reload->in_hand;
	out->fed = FALSE;
	for (index = 0; index < reload->next && reload->begun; index++)
		out->fed |= script->steps[index].kind == _vr_reload_in;
	out->dry = reload->begun && !reload->whole && (reload->pressed || reload->reloaded);
	out->done = reload->begun && reload->whole && !reload->finishing;
	out->step = reload->next;
	out->done |= vr_magazine.tossed;
}

struct vr_reload_script const *vr_magazine_script(
	struct animation const **animation,
	short *sounded)
{
	if (vr_magazine.pump_active)
	{
		*animation = vr_magazine.shells_animations[vr_magazine.pump_heard ? 1 : 0];
		*sounded = vr_magazine.shells_heard;
		return vr_magazine.pump_heard ? &vr_magazine.shells_script.pump : &vr_magazine.shells_script.shell;
	}
	if (vr_magazine.tossed)
	{
		*animation = vr_magazine.script_animations[0];
		*sounded = vr_magazine.toss_heard ? 1 : NONE;
		return &vr_magazine.toss;
	}
	*animation = vr_magazine.script_animations[vr_magazine.script];
	*sounded = vr_magazine.reload.sounded;
	return vr_magazine.reload.begun ? &vr_magazine.scripts[vr_magazine.script] : NULL;
}

boolean vr_magazine_heard(
	void)
{
	return vr_magazine.shells_active ? vr_magazine.resting || vr_magazine.shells.set > 0 :
		vr_magazine.reload.begun || vr_magazine.tossed;
}

short vr_magazine_ahead(
	void)
{
	return vr_magazine.tossed ? vr_magazine.toss.steps[1].from : 0;
}

boolean vr_magazine_shell_loaded(
	long weapon_index)
{
	return vr_magazine.shells_active && weapon_index == vr_magazine.shells_weapon &&
		vr_shells_loaded(&vr_magazine.shells);
}

boolean vr_magazine_shell_waits(
	long weapon_index)
{
	return vr_magazine.shells_active && weapon_index == vr_magazine.shells_weapon && vr_magazine.shells.set > 0;
}

boolean vr_magazine_shell_ends(
	real elapsed,
	real whole,
	real tick_seconds,
	real soonest)
{
	return vr_magazine.shells_active && vr_shells_ends(&vr_magazine.shells, elapsed, whole, tick_seconds, soonest);
}

boolean vr_magazine_in_hand(
	void)
{
	return vr_magazine.held;
}

boolean vr_magazine_by_hand(
	void)
{
	return vr_magazine.by_hand != NONE;
}

real_matrix4x3 const *vr_magazine_hold(
	void)
{
	return vr_magazine.node != NONE ? vr_magazine.hold : NULL;
}

void vr_magazine_place(
	real_matrix4x3 *matrices,
	short count)
{
	real_matrix4x3 const *gun;
	real_matrix4x3 place;
	short index;
	int k;

	if (vr_magazine.node == NONE || count != vr_magazine.count)
		return;
	gun = &matrices[vr_magazine.gun];
	if (vr_magazine.held)
	{
		vr_arms_attach(&matrices[vr_magazine.wrist], &vr_magazine.hold[vr_magazine.node], &place);
		/* (in a mirrored hand it is not mirrored: turned over across the
		weapon, whose two sides are alike) */
		if (vr_arms_winding(&place) < 0.0f)
		{
			real_vector3d *across = vr_magazine.across == 0 ? &place.forward :
				vr_magazine.across == 1 ? &place.left : &place.up;

			for (k = 0; k < 3; k++)
				across->n[k] = -across->n[k];
		}
		vr_arms_detach(gun, &place, &vr_magazine.held_from_gun);
		for (index = 0; index < count; index++)
		{
			vr_magazine.drawn[index] = place;
			vr_magazine.drawn[index].scale = 0.0f;
		}
		vr_magazine_put(matrices, &place, vr_magazine.drawn);
		vr_magazine.drawn_valid = TRUE;
		/* (gathered to a point, as an arm not drawn is) */
		for (index = 0; index < count && !vr_magazine.one_round; index++)
		{
			if (vr_magazine.of_magazine[index])
				matrices[index].scale = 0.0f;
		}
	}
	/* (let fall, and none in the hand yet) */
	else if (vr_magazine.reload.begun && vr_magazine.reload.out)
	{
		for (index = 0; index < count; index++)
		{
			if (vr_magazine.of_magazine[index])
				matrices[index].scale = 0.0f;
		}
	}
	else if (vr_magazine.settle > 0.0f)
	{
		real_matrix4x3 const *rest = &matrices[vr_magazine.node];
		real_matrix4x3 from;
		float t = (float)vr_magazine.settle, forward[3], up[3];

		vr_arms_attach(gun, &vr_magazine.held_from_gun, &from);
		t = t * t * (3.0f - 2.0f * t);
		place = *rest;
		for (k = 0; k < 3; k++)
		{
			place.position.n[k] += (from.position.n[k] - rest->position.n[k]) * t;
			forward[k] = rest->forward.n[k] + (from.forward.n[k] - rest->forward.n[k]) * t;
			up[k] = rest->up.n[k] + (from.up.n[k] - rest->up.n[k]) * t;
		}
		vr_arms_set_axes(&place, forward, up, vr_arms_winding(rest));
		vr_magazine_put(matrices, &place, matrices);
		vr_magazine.settle -= vr_magazine.seconds / VR_MAGAZINE_SETTLE;
	}
}

real_matrix4x3 const *vr_magazine_drawn(
	void)
{
	return vr_magazine.drawn_valid ? vr_magazine.drawn : NULL;
}

#endif
