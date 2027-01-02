/*
VR_HOOK.C

The grappling hook (vr.hook). An empty hand closed on nothing aims it, a mark
where the claw would bite; the trigger fires it (vr_hook_hand.c). What it
bites, it holds at that spot, wherever that goes:

- the level, a vehicle, a door, a lift: the player is drawn there, or hangs
  and swings (vr_rope.c), and gets over the ledge it bit under; the ground
  ahead, with the stick pushed on, slings them along and past it (vr_sling.c);
- a foe: the lighter of the two is drawn to the other, two of a weight meet half
  way (vr_flung.c), and it is let go of within reach of a fist;
- a weapon on the ground: that comes, into the hand; equipment comes to the
  player.

The body stays the game's: the rope only changes the velocity that the
biped's own movement gives it, before the game moves it through the level
(bipeds.c), so walls stop it, and lifts, triggers and the places that kill
have it as ever. Falls after a hook do no harm, till the player has stood a
second. Its speed lasts: a jump as the rope draws, as it is let go of or as the
feet touch the ground goes on as fast, and a landing without one slides to
rest.

In a game of this machine's alone (vr_render_alone), and on a VR server that
has it, whose host checks what it bites and does what it does to others
(network_vr_hook.c).
*/

#ifndef HALO_GLES

#include "cseries.h"
#include "vr_flung.h"
#include "vr_hook.h"
#include "network_vr_hook.h"
#include "vr_rope.h"
#include "vr_rope_bend.h"
#include "vr_sling.h"
#include "vr_input.h"
#include "cutscene/cinematics.h"
#include "devices/devices.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "items/items.h"
#include "objects/objects.h"
#include "physics/collision_bsp_definitions.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "sound/sound_manager.h"
#include "tag_files/tag_groups.h"
#include "units/biped_definitions.h"
#include "units/bipeds.h"
#include "units/units.h"
#include "vehicle_riding_bipeds.h"

#include <math.h>

/* ---------- constants */

/* metres: how far it reaches, how far the claw flies in a second, and how
much further than it reaches a rope may slip. In a small world's many metres
(vr.world_scale) no further than so many world units: a VR server's host takes
no more, nor do its words have room for them (network_vr_hook.h) */
#define VR_HOOK_REACH 50.0f
#define VR_HOOK_CLAW 137.0f
#define VR_HOOK_LONGEST 60.0f
#define VR_HOOK_REACH_WORLD 16.9f
#define VR_HOOK_LONGEST_WORLD 20.0f
/* the claw goes back so (seconds), and is ready again at once */
#define VR_HOOK_BACK 0.18f
/* the player's end of the rope is over the lower end of their body's pill
(world units): the chest's */
#define VR_HOOK_CHEST 0.35f
/* (and the head, standing) */
#define VR_HOOK_HEAD 0.62f
/* a foe is let go of this near (metres), the player then no faster (metres a
second) */
#define VR_HOOK_FOE 1.8f
#define VR_HOOK_FOE_SPEED 2.0f
/* one that comes and is no nearer for so many ticks, something is in its way
(and a client's host is a while away) */
#define VR_HOOK_FOE_STUCK 20
/* a hand's motion that is none: a turn by the stick, tracking lost (metres a
frame) */
#define VR_HOOK_JUMP 0.12f
/* how much of the rope a pull of the arm draws in, its own length times */
#define VR_HOOK_ARM 3.0f
/* the arm steers from so far up or aside, and wholly from so far (metres: an
arm that is not meant to steer rises by up to the one and goes aside by up to
the other, in most of an evening's flights) */
#define VR_HOOK_RAISED 0.20f
#define VR_HOOK_RAISED_ALL 0.40f
#define VR_HOOK_ASIDE 0.35f
#define VR_HOOK_ASIDE_ALL 0.55f
/* a rope steeper than this has no side (a sine) */
#define VR_HOOK_STEEP 0.94f
/* what it holds may go this far in a tick (world units): further, it went
elsewhere */
#define VR_HOOK_ANCHOR_JUMP 1.0f
/* and so may the player: further than three ticks of the fastest rope, a
teleporter took them */
#define VR_HOOK_BODY_JUMP 1.0f
/* a claw that went less than this in a tick (world units) is still */
#define VR_HOOK_CARRIED 0.0005f
/* a rope lies on a vehicle that is no faster than this, and slips off one faster
than that (world units a tick: half a metre and a metre and a half a second) */
#define VR_HOOK_LIES 0.0055f
#define VR_HOOK_SLIPS 0.0165f
/* so many leaves, and the like, a rope goes through between two of its bends;
and on from each by this much (world units) */
#define VR_HOOK_LEAVES 16
#define VR_HOOK_LEAF 0.002f
/* a fall is harmless till the player has stood so many ticks */
#define VR_HOOK_SOFT_TICKS 30
/* a ledge: how far over and under what the claw bit it is looked for, and
how far in (metres); how flat (its normal's up) */
#define VR_HOOK_LEDGE_OVER 4.0f
#define VR_HOOK_LEDGE_UNDER 1.6f
#define VR_HOOK_FLAT 0.65f
/* drawn in and this near (metres), it goes over the ledge as it comes; no
nearer for so many ticks, something is in the way: over that */
#define VR_HOOK_LEDGE_NEAR 3.2f
#define VR_HOOK_STUCK_TICKS 4
#define VR_HOOK_VAULT_TICKS 45
/* items: aimed at within this much of the line (its tangent), they come this
fast (metres a second), and a weapon is the hand's from so near (metres) */
#define VR_HOOK_ITEM_BESIDE 0.045f
/* no further than this (metres): the ground a player aims at from afar has
weapons lying about it */
#define VR_HOOK_ITEM_REACH 25.0f
#define VR_HOOK_ITEM_SPEED 16.0f
#define VR_HOOK_ITEM_NEAR 4.5f

/* a jump pressed so many ticks before the feet touch the ground is made as they
do; and one so many after a rope was let go of is still a leap off it. By a
player of three hours: 36 of their 159 jumps by the hook with the rope in the
hand, 53 within half a second of opening it, and none of those did a thing */
#define VR_HOOK_WISH_TICKS 9
#define VR_HOOK_LEAP_TICKS 14
/* the first jump after a hook pushes on by this much (metres a second), and each
one after it, with no hook between, keeps so much of the speed */
#define VR_HOOK_LEAP_PUSH 2.0f
#define VR_HOOK_HOP_KEEPS 0.9f
/* the rope has only begun to draw one who is slower than this (metres a second;
a run is 8.2): the jump is a hop, and keeps it */
#define VR_HOOK_DRAWN 13.0f
/* a landing slides for so many ticks at most */
#define VR_HOOK_GLIDE_TICKS 30
/* a rope in the way of a body already so fast draws it in faster yet, by this
(metres a second) */
#define VR_HOOK_FASTER 4.0f
/* the stick is pushed on (or back) from this much of a run (metres a second);
and so much room there must be past the claw to be slung there (metres) */
#define VR_HOOK_PUSHED 2.5f
#define VR_HOOK_SLING_ROOM 8.0f
/* the game lets a player jump again after more ticks on the ground than this
(bipeds.c) */
#define VR_HOOK_JUMP_RECOVERY 5

/* the shortest that is left of a rope past a corner (world units) */
#define VR_HOOK_LEAST 0.02f
/* the rope's end at the claw is so far off what that bit (metres) */
#define VR_HOOK_OFF 0.03f

#define VR_HOOK_TICK (1.0f / 30.0f)
/* a network game's time goes back no more than this but to a checkpoint */
#define VR_HOOK_CLOCK_BACK 30

enum
{
	/* (vr_hook_cable's own) */
	_vr_hook_none = _vr_hook_cable_none,
	_vr_hook_flies = _vr_hook_cable_flies,
	_vr_hook_holds = _vr_hook_cable_holds,
	_vr_hook_returns = _vr_hook_cable_returns,
};

enum
{
	/* (as a VR server's machines tell them) */
	_vr_hook_nothing = _network_vr_hook_nothing,
	_vr_hook_level = _network_vr_hook_level,
	_vr_hook_object = _network_vr_hook_object,
	_vr_hook_foe = _network_vr_hook_foe,
	_vr_hook_item = _network_vr_hook_item,
};

/* ---------- structures */

/* (as bipeds.c has it) */
struct game_globals_falling_damage
{
	long falling_unused[2];
	real falling_distance_lower_bound;
	real falling_distance_upper_bound;
	struct tag_reference falling_damage;
	long terminal_velocity_unused[2];
	real maximum_distance;
	struct tag_reference maximum_distance_damage;
	struct tag_reference vehicle_hit_environment_damage_effect;
	struct tag_reference vehicle_killed_unit_damage_effect;
	struct tag_reference vehicle_collision_damage;
	struct tag_reference flaming_death_damage;
	long unused7c[4];
	real runtime_maximum_falling_velocity;
	real runtime_minimum_damage_velocity;
	real runtime_maximum_damage_velocity;
};

/* where a claw would bite, or did */
struct vr_hook_bite
{
	short kind;
	long object_index;
	short node_index;
	/* in the node, for an object's */
	real_point3d local;
	real_vector3d local_normal;
	real_point3d point;
	real_vector3d normal;
};

struct vr_hook_line
{
	short state;
	struct vr_hook_bite bite;
	/* the hook's shots seen, the claw's way so far and all of it (metres),
	and since when it goes back (seconds) */
	unsigned long shots;
	real out, away, back;
	struct vr_rope rope;
	/* its way round the corners it met (none, before the body's first tick) */
	boolean laid;
	/* (and where what it holds was the tick before) */
	real_point3d held;
	struct vr_rope_path path;
	/* a thing that moved from under the rope: it lies on that no more */
	long moved;
	/* the ground it bit slings the body past it; not any more: the stick was
	pulled back, or something is in the way */
	struct vr_sling sling;
	boolean unslung;
	/* the arm's pull: the hand from the head the frame before (world
	units), its play, and what the next tick draws in (world units) */
	real_vector3d from_head;
	boolean from_head_valid;
	real heading;
	float play, pulled;
	/* the arm's steering, since the rope began to draw: how far the hand went
	up and to the right of the rope as that was (metres) */
	boolean steers;
	real_vector3d right;
	real raised, aside;
	short stuck;
	real nearest;
	/* how much of the way the foe that it holds comes (vr_flung.c) */
	real comes;
	/* the mark */
	boolean aims, in_reach;
	real_point3d mark;
	real_vector3d mark_normal;
	/* its rope drawn in since the last click of the launcher (metres), and
	the rumble left (seconds) */
	real clicked, shaken;
};

/* ---------- globals */

static struct
{
	long unit_index;
	/* the game's last tick seen: an earlier one is a checkpoint's */
	long time;
	/* the chest as of the body's last tick */
	real_point3d chest;
	real metre;
	short structure_bsp_index;
	struct vr_hook_line line[VR_HAND_COUNT];
	/* the line whose rope is being laid */
	int lays;
	struct vr_hook_hands hands;
	/* it flies by the hook till it lands; falls do no harm for so long */
	boolean flying;
	short soft;
	/* the jump: that its button was down, and for how many ticks more it is
	wished for */
	boolean jump_was;
	short wished;
	/* for how many ticks more a rope just let go of may be leapt off; and the
	jumps since the last hook */
	short leap;
	short hops;
	/* the ticks on the ground since it landed at speed */
	short ground;
	/* over a ledge */
	short vault;
	real_point3d ledge;
	/* that the rope lies on, and goes on from */
	boolean vault_on;
} vr_hook = { NONE };

/* the game's own sounds, those that every campaign map has */
enum
{
	_vr_hook_sound_fires,
	_vr_hook_sound_bites,
	_vr_hook_sound_clicks,
	_vr_hook_sound_opens,
	NUMBER_OF_VR_HOOK_SOUNDS
};
static struct
{
	char const *name;
	real loud;
} const vr_hook_sounds[NUMBER_OF_VR_HOOK_SOUNDS] =
{
	{ "sound\\sfx\\weapons\\frag grenade\\throwgren", 1.0f },
	{ "sound\\sfx\\impulse\\impacts\\metalhit", 0.8f },
	{ "sound\\sfx\\weapons\\pistol\\dryfire", 0.35f },
	{ "sound\\sfx\\weapons\\pistol\\eject", 0.7f },
};

/* ---------- private code */

static void vr_hook_sound(
	short sound,
	real_point3d const *place)
{
	long index = tag_loaded('snd!', vr_hook_sounds[sound].name);
	struct sound_location location;

	if (index == NONE)
		return;
	csmemset(&location, 0, sizeof(location));
	location.position = *place;
	location.forward.k = 1.0f;
	scenario_location_from_point(&location.game_location, &location.position);
	unattached_impulse_sound_new(index, &location, vr_hook_sounds[sound].loud);
}

/* the longest a rope gets (world units) */
static real vr_hook_longest(
	void)
{
	return MIN(VR_HOOK_LONGEST * vr_hook.metre, VR_HOOK_LONGEST_WORLD);
}

/* where what it bit is now; FALSE: gone */
static boolean vr_hook_bite_place(
	struct vr_hook_bite *bite)
{
	struct object_datum *object;
	real_matrix4x3 const *node;

	if (bite->kind == _vr_hook_level)
		return TRUE;
	object = object_try_and_get(bite->object_index);
	if (!object || TEST_FLAG(object->object.flags, _object_invisible_bit) ||
		(bite->kind == _vr_hook_item && object->object.parent_object_index != NONE))
	{
		return FALSE;
	}
	node = object_get_node_matrix(bite->object_index, bite->node_index);
	matrix4x3_transform_point(node, &bite->local, &bite->point);
	matrix4x3_transform_normal(node, &bite->local_normal, &bite->normal);
	return TRUE;
}

static void vr_hook_bite_object(
	struct vr_hook_bite *bite,
	long object_index,
	short node_index,
	real_point3d const *point,
	real_vector3d const *normal)
{
	struct object_datum const *object = object_get(object_index);
	real_matrix4x3 const *node;

	bite->object_index = object_index;
	bite->node_index = node_index == NONE ? 0 : node_index;
	bite->kind = _vr_hook_object;
	if (TEST_FLAG(FLAG(_object_type_weapon) | FLAG(_object_type_equipment), object->object.type))
		bite->kind = _vr_hook_item;
	else if (object->object.type == _object_type_biped)
		bite->kind = _vr_hook_foe;
	bite->point = *point;
	bite->normal = *normal;
	node = object_get_node_matrix(object_index, bite->node_index);
	matrix4x3_inverse_transform_point(node, point, &bite->local);
	matrix4x3_inverse_transform_normal(node, normal, &bite->local_normal);
}

/* an item that may come: loose, and one the player can use */
static boolean vr_hook_item_loose(
	long object_index)
{
	struct object_datum const *object = object_get(object_index);

	return object->object.parent_object_index == NONE && !TEST_FLAG(object->object.flags, _object_invisible_bit) &&
		(object->object.type != _object_type_weapon || unit_can_use_weapon(vr_hook.unit_index, object_index));
}

/* what a claw fired along `aim` would bite within its reach: the item nearest
the line, which is hard to hit at that distance, else what the line meets */
static boolean vr_hook_seek(
	struct vr_hook_hands const *hands,
	int hand,
	struct vr_hook_bite *bite,
	real *metres)
{
	real_point3d const *from = &hands->hand[hand].place;
	real_vector3d const *aim = &hands->hand[hand].aim;
	real_vector3d ray, to_hand;
	struct collision_result collision;
	struct object_iterator iterator;
	unsigned long flags = (_collision_test_for_projectiles_flags | _collision_test_objects_all_types_flags) &
		~FLAG(_collision_test_media_bit) & ~FLAG(_collision_test_objects_projectiles_bit);
	real reach = MIN(VR_HOOK_REACH * hands->metre, VR_HOOK_REACH_WORLD), met = reach, best = VR_HOOK_ITEM_BESIDE;
	boolean found = FALSE;

	csmemset(bite, 0, sizeof(*bite));
	bite->object_index = NONE;
	*metres = reach / hands->metre;
	/* (not from the other side of a wall that the hand is in) */
	vector_from_points3d(&hands->head, from, &to_hand);
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		&hands->head, &to_hand, hands->unit_index, &collision))
	{
		return FALSE;
	}
	scale_vector3d(aim, reach, &ray);
	if (collision_test_vector(flags, from, &ray, hands->unit_index, &collision))
	{
		met = collision.t * reach;
		if (collision.type == _collision_result_structure)
		{
			/* (a surface with no material is the sky, or none to see) */
			found = collision.material_index != NONE;
			bite->kind = _vr_hook_level;
			bite->point = collision.point;
			bite->normal = collision.plane.n;
		}
		else if (collision.type == _collision_result_object)
		{
			long object_index = collision.object_index;
			struct object_datum const *object = object_get(object_index);

			/* (what a foe holds, or wears: the foe) */
			if (TEST_FLAG(FLAG(_object_type_weapon) | FLAG(_object_type_equipment), object->object.type) &&
				object->object.parent_object_index != NONE)
			{
				object_index = object->object.parent_object_index;
				collision.node_index = 0;
			}
			vr_hook_bite_object(bite, object_index, collision.node_index, &collision.point, &collision.plane.n);
			found = bite->kind != _vr_hook_item || vr_hook_item_loose(object_index);
		}
	}
	object_iterator_new(&iterator, _object_mask_weapon | _object_mask_equipment, 0);
	while (object_iterator_next(&iterator))
	{
		real_point3d const *middle = &object_get(iterator.index)->object.bounding_sphere_center;
		real_vector3d to, beside;
		real along, apart;

		vector_from_points3d(from, middle, &to);
		along = dot_product3d(&to, aim);
		if (along <= 0.0f || along > MIN(VR_HOOK_ITEM_REACH * hands->metre, met + 0.3f) || !vr_hook_item_loose(iterator.index))
			continue;
		beside.i = to.i - along * aim->i;
		beside.j = to.j - along * aim->j;
		beside.k = to.k - along * aim->k;
		apart = magnitude3d(&beside) / along;
		if (apart < best)
		{
			real_vector3d back;

			scale_vector3d(aim, -1.0f, &back);
			best = apart;
			vr_hook_bite_object(bite, iterator.index, 0, middle, &back);
			met = MIN(met, along);
			found = TRUE;
		}
	}
	*metres = met / hands->metre;
	return found;
}

/* whether a line's rope lies on a thing: on scenery, a door or a lift that
stands, and a vehicle no faster than `fastest`, by itself or with what carries
it; on none that moved from under it, though it said that it stands (a turret, a
platform). Not on the vehicle that its own
claw holds, whose hull it would be caught on as the player is drawn to it, nor
on the player's */
static boolean vr_hook_lies_on(
	struct vr_hook_line const *line,
	long object_index,
	real fastest)
{
	struct object_datum const *object = object_try_and_get(object_index);
	struct object_datum const *unit = object_try_and_get(vr_hook.unit_index);
	real_vector3d velocity;

	if (!object || object_index == line->moved || TEST_FLAG(object->object.flags, _object_invisible_bit))
		return FALSE;
	object_get_velocities(object_index, &velocity, NULL);
	switch (object->object.type)
	{
	case _object_type_scenery:
		return magnitude3d(&velocity) < fastest;
	case _object_type_machine:
		return device_get(object_index)->device.position_velocity == 0.0f;
	case _object_type_vehicle:
		return (line->bite.kind < _vr_hook_object || line->bite.object_index != object_index) &&
			(!unit || unit->object.parent_object_index != object_index) &&
			magnitude3d(&velocity) < fastest;
	}
	return FALSE;
}

/* a rope goes through it: a tree's leaves, and those under snow (whose rocks are
stone). A bridge of light is solid */
static boolean vr_hook_parts(
	short material_type)
{
	return material_type == _material_leaves || material_type == _material_snow || material_type == _material_water;
}

/* what a rope lies on: what stops a shot in the level, and the wood, stone and
metal of what stands in it */
static int vr_hook_between(
	float const from[3],
	float const to[3],
	struct vr_rope_met *met)
{
	unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_ignore_invisible_surfaces_bit) | FLAG(_collision_test_objects_bit) |
		FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit) |
		FLAG(_collision_test_objects_vehicles_bit);
	real_point3d place = *(real_point3d const *)from;
	long ignored = vr_hook.unit_index;
	struct collision_result collision;
	real_vector3d way;
	short leaf;

	for (leaf = 0; leaf < VR_HOOK_LEAVES; leaf++)
	{
		real length;

		/* (through so many leaves, the level at least) */
		if (leaf == VR_HOOK_LEAVES - 1)
			flags &= ~FLAG(_collision_test_objects_bit);
		vector_from_points3d(&place, (real_point3d const *)to, &way);
		if (!collision_test_vector(flags, &place, &way, ignored, &collision))
			return FALSE;
		if (collision.type != _collision_result_object)
		{
			if (collision.material_index == NONE)
				return FALSE;
			met->thing = VR_ROPE_LEVEL;
			break;
		}
		if (!vr_hook_lies_on(&vr_hook.line[vr_hook.lays], collision.object_index, VR_HOOK_LIES))
		{
			/* (past it, and past all of its kind if that is not enough. The player is
			none of what is looked for) */
			if (ignored == vr_hook.unit_index)
				ignored = collision.object_index;
			else
				flags &= ~FLAG(object_get(collision.object_index)->object.type + _collision_test_objects_first_type_bit);
			continue;
		}
		if (!vr_hook_parts(collision.material_type))
		{
			met->thing = collision.object_index;
			break;
		}
		length = magnitude3d(&way);
		if (!(length * (1.0f - collision.t) > VR_HOOK_LEAF))
			return FALSE;
		point_from_line3d(&collision.point, &way, VR_HOOK_LEAF / length, &place);
	}
	if (leaf >= VR_HOOK_LEAVES)
		return FALSE;
	met->part = 0;
	*(real_vector3d *)met->moved = *global_zero_vector3d;
	if (collision.type == _collision_result_object)
	{
		met->part = MAX(collision.node_index, 0);
		object_get_velocities(collision.object_index, (real_vector3d *)met->moved, NULL);
	}
	*(real_point3d *)met->point = collision.point;
	*(real_vector3d *)met->normal = collision.plane.n;
	return TRUE;
}

/* the bends of a line's rope on things that move go with them; off those that
are gone, or too fast, it slips */
static void vr_hook_ride(
	struct vr_hook_line *line)
{
	real_point3d was;
	int index, k;

	for (index = line->path.count - 1; index >= 0; index--)
	{
		struct vr_rope_bend *bend = &line->path.bends[index];
		float *const directions[3] = { bend->out, bend->edge, bend->wall };
		real_matrix4x3 const *node;

		if (bend->thing == VR_ROPE_LEVEL)
			continue;
		if (!vr_hook_lies_on(line, bend->thing, VR_HOOK_SLIPS))
		{
			vr_rope_path_drop(&line->path, index);
			continue;
		}
		node = object_get_node_matrix(bend->thing, (short)bend->part);
		if (bend->rides)
		{
			was = *(real_point3d *)bend->place;
			matrix4x3_transform_point(node, (real_point3d const *)bend->ridden[0], (real_point3d *)bend->place);
			/* (a turret that turns, a thing put elsewhere: off it, or the rope's length
			would jump with it) */
			if (distance3d(&was, (real_point3d const *)bend->place) > VR_HOOK_SLIPS)
			{
				line->moved = bend->thing;
				vr_rope_path_drop(&line->path, index);
				continue;
			}
			for (k = 0; k < 3; k++)
				matrix4x3_transform_normal(node, (real_vector3d const *)bend->ridden[k + 1], (real_vector3d *)directions[k]);
			continue;
		}
		matrix4x3_inverse_transform_point(node, (real_point3d const *)bend->place, (real_point3d *)bend->ridden[0]);
		for (k = 0; k < 3; k++)
			matrix4x3_inverse_transform_normal(node, (real_vector3d const *)directions[k], (real_vector3d *)bend->ridden[k + 1]);
		bend->rides = TRUE;
	}
}

/* the claw's end of the rope: just off what it bit */
static void vr_hook_claw_end(
	struct vr_hook_bite const *bite,
	real_point3d *end)
{
	point_from_line3d(&bite->point, &bite->normal, VR_HOOK_OFF * vr_hook.metre, end);
}

/* the rope laid round the corners it met since the last tick, and hung from the
last of them; its whole length stays what it was */
static void vr_hook_lay(
	int hand,
	real_point3d const *chest)
{
	struct vr_hook_line *line = &vr_hook.line[hand];
	real_point3d claw;
	float const *pivot;
	float wrapped = line->path.wrapped;
	int axis, bent = line->path.count;
	boolean carried;

	vr_hook_claw_end(&line->bite, &claw);
	carried = distance3d(&claw, (real_point3d const *)line->path.claw) > VR_HOOK_CARRIED;
	vr_hook.lays = hand;
	vr_hook_ride(line);
	vr_rope_path_tick(&line->path, claw.n, chest->n, vr_hook_between);
	vr_hook_ride(line);
	if (line->path.count != bent)
	{
		platform_log("vr hook: the rope bends round %d corners at %.2f %.2f %.2f", line->path.count, chest->x, chest->y,
			chest->z);
		/* (felt, as it catches) */
		if (line->path.count > bent)
			vr_haptic(hand, 0.5f, 0.03f);
	}
	pivot = line->path.count ? vr_rope_path_pivot(&line->path) : line->bite.point.n;
	for (axis = 0; axis < 3; axis++)
	{
		line->rope.moved[axis] = line->path.count || bent ? 0.0f : pivot[axis] - line->rope.anchor[axis];
		line->rope.anchor[axis] = pivot[axis];
	}
	if (line->rope.length > 0.0f && line->path.wrapped != wrapped)
	{
		/* (a claw carried off round a corner draws no nearer to that than the
		launcher does: the rope slips) */
		real least = line->path.count > bent || !carried ? VR_HOOK_LEAST : MIN(line->rope.length, VR_ROPE_HOLD);

		line->rope.length = MAX(line->rope.length + wrapped - line->path.wrapped, least);
	}
	line->rope.bent = vr_rope_path_round(&line->path, line->rope.round);
}

/* the hook lets go: the claw comes back; `own`, by itself, the hand still
closed */
static void vr_hook_let_go(
	int hand,
	boolean own)
{
	struct vr_hook_line *line = &vr_hook.line[hand];

	if (line->state != _vr_hook_flies && line->state != _vr_hook_holds)
		return;
	if (line->state == _vr_hook_holds)
	{
		vr_hook_sound(_vr_hook_sound_opens, &vr_hook.hands.hand[hand].place);
		vr_haptic(hand, 0.35f, 0.03f);
		if (line->bite.kind != _vr_hook_item)
			vr_hook.leap = VR_HOOK_LEAP_TICKS;
	}
	line->state = _vr_hook_returns;
	line->back = 0.0f;
	if (own)
		vr_input_hook_end(hand);
}

/* nothing holds any more: a seat, a death, a film, another part of the level */
static void vr_hook_drop(
	void)
{
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		vr_hook_let_go(hand, TRUE);
		vr_hook.line[hand].state = _vr_hook_none;
		vr_hook.line[hand].aims = FALSE;
	}
	vr_hook.vault = 0;
	vr_hook.wished = vr_hook.leap = 0;
}

/* back at a checkpoint: the player is not where the hook had them */
static void vr_hook_reverted(
	void)
{
	long time = game_time_get();

	/* (a network game's client may set its clock back a little) */
	if (time < vr_hook.time - (vr_render_alone() ? 0 : VR_HOOK_CLOCK_BACK))
		vr_hook_checkpoint();
	vr_hook.time = time;
}

static struct biped_datum *vr_hook_biped(
	void)
{
	struct biped_datum *biped = vr_hook.unit_index == NONE ? NULL : (struct biped_datum *)
		object_try_and_get_and_verify_type(vr_hook.unit_index, _object_mask_biped);

	return biped && biped->object.parent_object_index == NONE &&
		!TEST_FLAG(biped->object.damage_flags, _object_dead_bit) ? biped : NULL;
}

/* the claw bites */
static void vr_hook_bites(
	int hand)
{
	struct vr_hook_line *line = &vr_hook.line[hand];
	int axis;

	line->state = _vr_hook_holds;
	csmemset(&line->rope, 0, sizeof(line->rope));
	for (axis = 0; axis < 3; axis++)
		line->rope.anchor[axis] = line->bite.point.n[axis];
	/* (its length, from the body's next tick on) */
	line->rope.length = 0.0f;
	line->laid = FALSE;
	line->from_head_valid = FALSE;
	line->play = line->pulled = 0.0f;
	line->steers = FALSE;
	line->moved = NONE;
	line->stuck = 0;
	line->nearest = REAL_MAX;
	line->clicked = 0.0f;
	line->sling.on = line->unslung = FALSE;
	line->comes = line->bite.kind == _vr_hook_foe ? vr_flung_share(line->bite.object_index) : 0.0f;
	if (line->bite.kind != _vr_hook_item)
		vr_hook.hops = 0;
	vr_hook_sound(_vr_hook_sound_bites, &line->bite.point);
	vr_haptic(hand, 1.0f, 0.05f);
	platform_log("vr hook: the %s hand's holds %s %08lx at %.1f m, which comes %.0f%% of the way", hand == VR_HAND_LEFT ? "left" : "right",
		line->bite.kind == _vr_hook_level ? "the level" : line->bite.kind == _vr_hook_foe ? "a foe" :
		line->bite.kind == _vr_hook_item ? "an item" : "an object", line->bite.object_index, line->away,
		line->bite.kind == _vr_hook_item ? 100.0f : 100.0f * line->comes);
}

/* the arm's steering of the body that a rope draws in: from where the hand was
as that began, so that an arm held still flies straight to the claw. (Against
the rope as it is now, a flight that curves would turn it further by itself.)
`step`, the hand's way in the frame, less what a turn of the view by the stick
took it */
static void vr_hook_steer(
	struct vr_hook_hands const *hands,
	struct vr_hook_line *line,
	real_vector3d const *step,
	real_vector3d const *along)
{
	real up, side;
	int axis;

	csmemset(line->rope.steer, 0, sizeof(line->rope.steer));
	if (!hands->steers || !line->rope.reel || line->sling.on || line->bite.kind == _vr_hook_foe)
	{
		line->steers = FALSE;
		return;
	}
	if (!line->steers)
	{
		/* (`along` is from the claw to the hand) */
		if (fabsf(along->k) > VR_HOOK_STEEP)
			return;
		set_real_vector3d(&line->right, -along->j, along->i, 0.0f);
		normalize3d(&line->right);
		line->raised = line->aside = 0.0f;
		line->steers = TRUE;
		return;
	}
	line->raised += step->k / hands->metre;
	line->aside += dot_product3d(step, &line->right) / hands->metre;
	up = PIN((line->raised - VR_HOOK_RAISED) / (VR_HOOK_RAISED_ALL - VR_HOOK_RAISED), 0.0f, 1.0f);
	side = PIN((fabsf(line->aside) - VR_HOOK_ASIDE) / (VR_HOOK_ASIDE_ALL - VR_HOOK_ASIDE), 0.0f, 1.0f);
	if (line->aside < 0.0f)
		side = -side;
	for (axis = 0; axis < 3; axis++)
		line->rope.steer[axis] = line->right.n[axis] * side / MAX(1.0f, sqrtf(up * up + side * side));
	line->rope.steer[2] = up / MAX(1.0f, sqrtf(up * up + side * side));
}

/* the arm's pull on the rope: the hand's way from the head, so that neither
the body's flight nor a step is one */
static void vr_hook_arm(
	struct vr_hook_hands const *hands,
	int hand)
{
	struct vr_hook_line *line = &vr_hook.line[hand];
	real_vector3d from_head, step, own, along;
	real sine, cosine;
	real metres;

	if (!hands->hand[hand].valid || hands->hand[hand].kept)
	{
		line->from_head_valid = FALSE;
		line->steers = FALSE;
		csmemset(line->rope.steer, 0, sizeof(line->rope.steer));
		return;
	}
	vector_from_points3d(&hands->head, &hands->hand[hand].place, &from_head);
	step.i = from_head.i - line->from_head.i;
	step.j = from_head.j - line->from_head.j;
	step.k = from_head.k - line->from_head.k;
	sine = (real)sin(hands->heading - line->heading);
	cosine = (real)cos(hands->heading - line->heading);
	own.i = from_head.i - (cosine * line->from_head.i - sine * line->from_head.j);
	own.j = from_head.j - (sine * line->from_head.i + cosine * line->from_head.j);
	own.k = step.k;
	if (line->from_head_valid && magnitude3d(&step) < VR_HOOK_JUMP * hands->metre)
	{
		vector_from_points3d(line->path.count ? (real_point3d const *)vr_rope_path_pivot(&line->path) : &line->bite.point,
			&hands->hand[hand].place, &along);
		normalize3d(&along);
		metres = vr_rope_play(&line->play, dot_product3d(&step, &along) / hands->metre);
		line->pulled += metres * VR_HOOK_ARM * hands->metre;
		vr_hook_steer(hands, line, &own, &along);
	}
	line->from_head = from_head;
	line->heading = hands->heading;
	line->from_head_valid = TRUE;
}

/* somewhere to stand by what the claw bit: over a wall's edge, or the floor
it bit itself */
static boolean vr_hook_ledge(
	struct biped_physics const *physics,
	struct vr_hook_bite const *bite,
	real_point3d *ledge)
{
	static real const ins[] = { 0.35f, 0.6f, 1.0f, 1.5f, 2.2f };
	unsigned long flags = _collision_test_for_bipeds_living_flags;
	struct collision_result collision;
	real_point3d chest = physics->position, over;
	real_vector3d in, ray;
	real metre = vr_hook.metre, top = bite->point.z + VR_HOOK_LEDGE_OVER * metre, across;
	boolean floor = bite->normal.k > VR_HOOK_FLAT;
	short index;

	chest.z += VR_HOOK_CHEST;
	in.i = -bite->normal.i;
	in.j = -bite->normal.j;
	in.k = 0.0f;
	across = normalize3d(&in);
	/* (a ceiling has none) */
	if (!floor && !(across > 0.35f))
		return FALSE;
	/* (as far up as there is room over the player) */
	set_real_vector3d(&ray, 0.0f, 0.0f, top - chest.z);
	if (ray.k > 0.0f && collision_test_vector(flags, &chest, &ray, physics->biped_index, &collision))
		top = collision.point.z - 0.05f;
	for (index = 0; index < (floor ? 1 : NUMBEROF(ins)); index++)
	{
		real_vector3d up;

		over = chest;
		over.z = MAX(top, chest.z);
		ray.i = bite->point.x + (floor ? 0.0f : in.i * ins[index] * metre) - over.x;
		ray.j = bite->point.y + (floor ? 0.0f : in.j * ins[index] * metre) - over.y;
		ray.k = 0.0f;
		if (collision_test_vector(flags, &over, &ray, physics->biped_index, &collision))
			continue;
		over.x += ray.i;
		over.y += ray.j;
		set_real_vector3d(&ray, 0.0f, 0.0f, bite->point.z - VR_HOOK_LEDGE_UNDER * metre - over.z);
		if (!collision_test_vector(flags, &over, &ray, physics->biped_index, &collision) ||
			collision.plane.n.k < VR_HOOK_FLAT ||
			(collision.type == _collision_result_structure && collision.material_index == NONE))
		{
			continue;
		}
		*ledge = collision.point;
		/* (nothing to climb: it stands there) */
		if (ledge->z < physics->position.z - physics->width - 0.1f)
			continue;
		over = *ledge;
		over.z += physics->width + 0.04f;
		scale_vector3d(global_up3d, physics->height, &up);
		if (!collision_test_pill(flags, &over, &up, physics->width, physics->biped_index, &collision))
			return TRUE;
	}
	return FALSE;
}

/* where the stick wishes the body to go, and how fast (world units a tick) */
static void vr_hook_wish(
	struct biped_physics const *physics,
	float wished[2])
{
	real scale = 1.0f - physics->movement_penalty;

	wished[0] = (physics->movement_desired.i * physics->forward.i -
		physics->movement_desired.j * physics->forward.j) * scale;
	wished[1] = (physics->movement_desired.i * physics->forward.j +
		physics->movement_desired.j * physics->forward.i) * scale;
}

/* its speed along the ground is more than its legs give it */
static boolean vr_hook_carried(
	real_vector3d const *velocity)
{
	return velocity->i * velocity->i + velocity->j * velocity->j > VR_SLING_CARRIED * VR_SLING_CARRIED;
}

/* the jump's button, once a tick */
static void vr_hook_jump_read(
	struct biped_datum const *biped)
{
	boolean down = biped && TEST_FLAG(biped->unit.control_flags, _unit_control_jump_bit);

	/* (on its way over a ledge a wish waits for the top) */
	if (vr_hook.wished > 0 && vr_hook.vault <= 0)
		vr_hook.wished--;
	if (vr_hook.leap > 0)
		vr_hook.leap--;
	if (down && !vr_hook.jump_was)
		vr_hook.wished = VR_HOOK_WISH_TICKS;
	vr_hook.jump_was = down;
}

/* the ground the claw bit is to be passed, not to be stood on: the stick is
pushed on that way, and there is room beyond. Pulled back, it stops there */
static void vr_hook_slings(
	struct biped_physics const *physics,
	struct vr_hook_line *line,
	real_point3d const *chest)
{
	struct vr_sling *sling = &line->sling, begun;
	struct collision_result collision;
	real_point3d over;
	real_vector3d ray;
	float wished[2];
	real pushed;

	if (!line->rope.reel || line->unslung || line->path.count || !(line->bite.normal.k > VR_HOOK_FLAT) ||
		(line->bite.kind != _vr_hook_level && line->bite.kind != _vr_hook_object))
	{
		sling->on = FALSE;
		return;
	}
	vr_hook_wish(physics, wished);
	if (sling->on)
	{
		*(real_vector3d *)sling->normal = line->bite.normal;
		if (wished[0] * sling->along[0] + wished[1] * sling->along[1] < -VR_HOOK_PUSHED * VR_ROPE_SPEED)
		{
			sling->on = FALSE;
			line->unslung = TRUE;
		}
		return;
	}
	/* (the top of a thing that moves is what one wants to ride) */
	if (magnitude3d((real_vector3d const *)line->rope.moved) > VR_HOOK_CARRIED ||
		!vr_sling_begin(&begun, line->bite.point.n, line->bite.normal.n, chest->n))
	{
		return;
	}
	pushed = wished[0] * begun.along[0] + wished[1] * begun.along[1];
	if (pushed < VR_HOOK_PUSHED * VR_ROPE_SPEED)
		return;
	point_from_line3d(&line->bite.point, &line->bite.normal, VR_SLING_CLEAR, &over);
	vr_sling_exit(&begun, ray.n);
	scale_vector3d(&ray, VR_HOOK_SLING_ROOM * vr_hook.metre, &ray);
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		&over, &ray, physics->biped_index, &collision))
	{
		line->unslung = TRUE;
		return;
	}
	*sling = begun;
}

/* the player jumps in the air, off a rope that they hold or have just let go
of: that lets go, their speed stays, and the jump's is on top. TRUE: so */
static boolean vr_hook_leaps(
	struct biped_physics *physics)
{
	struct biped_datum const *biped = vr_hook_biped();
	boolean holds = FALSE, reels = FALSE, vaults = vr_hook.vault > 0;
	real speed;
	int hand;

	if (vr_hook.wished <= 0 || !vr_hook.flying || !biped || !TEST_FLAG(physics->in_flags, _biped_physics_in_airborne_bit))
		return FALSE;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hook_line const *line = &vr_hook.line[hand];

		if (line->state == _vr_hook_holds && line->bite.kind != _vr_hook_item)
		{
			holds = TRUE;
			reels = reels || line->rope.reel;
		}
	}
	/* (from under a ledge it would be a jump at its wall) */
	if (vaults && physics->position.z - physics->width < vr_hook.ledge.z)
		return FALSE;
	if (!vaults && !holds && vr_hook.leap <= 0)
		return FALSE;
	if (vaults)
		physics->new_velocity = physics->velocity;
	speed = magnitude3d(&physics->new_velocity);
	vr_sling_leap(physics->new_velocity.n, biped_definition_get(biped->definition_index)->biped.jump_velocity);
	vr_hook.wished = 0;
	/* (hardly drawn yet, it hops, and the rope draws on) */
	if (reels && !vaults && speed < VR_HOOK_DRAWN * VR_ROPE_SPEED)
		return FALSE;
	vr_sling_push(physics->new_velocity.n, VR_HOOK_LEAP_PUSH * VR_ROPE_SPEED);
	vr_hook_release();
	vr_hook.hops++;
	platform_log("vr hook: a leap off the rope, at %.1f m/s and %.1f up", speed / VR_ROPE_SPEED,
		physics->new_velocity.k / VR_ROPE_SPEED);
	return TRUE;
}

/* the feet are on the ground: a jump wished for as they came down, or as they
slide, is the game's own, made in this same tick (biped_update_jumping), and
goes on as fast as they came */
static void vr_hook_hops(
	struct biped_physics *physics)
{
	struct biped_datum *biped = vr_hook_biped();

	if (vr_hook.wished <= 0 || !vr_hook.flying || vr_hook.vault > 0 || !biped)
		return;
	if (!vr_hook.hops)
	{
		vr_sling_push(physics->new_velocity.n, VR_HOOK_LEAP_PUSH * VR_ROPE_SPEED);
	}
	else
	{
		physics->new_velocity.i *= VR_HOOK_HOP_KEEPS;
		physics->new_velocity.j *= VR_HOOK_HOP_KEEPS;
	}
	SET_FLAG(biped->unit.control_flags, _unit_control_jump_bit, TRUE);
	biped->biped.jump_recovery_timer = MAX(biped->biped.jump_recovery_timer, VR_HOOK_JUMP_RECOVERY);
	vr_hook.wished = 0;
	vr_hook.hops++;
	vr_hook.soft = VR_HOOK_SOFT_TICKS;
	platform_log("vr hook: jumps on at %.1f m/s", (real)sqrt(physics->new_velocity.i * physics->new_velocity.i +
		physics->new_velocity.j * physics->new_velocity.j) / VR_ROPE_SPEED);
}

/* an item drawn to the player: a weapon, near, into the hand */
static void vr_hook_item(
	int hand,
	real_point3d const *chest)
{
	struct vr_hook_line *line = &vr_hook.line[hand];
	struct item_datum *object = item_get(line->bite.object_index);
	real_vector3d to, push;
	real away;

	vector_from_points3d(&line->bite.point, chest, &to);
	away = normalize3d(&to) / vr_hook.metre;
	if (away < 1.0f || away > vr_hook_longest() / vr_hook.metre || (object->object.type == _object_type_weapon && away < VR_HOOK_ITEM_NEAR &&
		vr_hook_brings(line->bite.object_index, hand)))
	{
		vr_hook_let_go(hand, TRUE);
		return;
	}
	/* (a client's host does, by its word) */
	if (game_connection() == _game_connection_network_client)
		return;
	/* (a little up, off the ground) */
	scale_vector3d(&to, VR_HOOK_ITEM_SPEED * VR_ROPE_SPEED, &to);
	to.k += 1.0f * VR_ROPE_SPEED;
	push.i = to.i - object->object.translational_velocity.i;
	push.j = to.j - object->object.translational_velocity.j;
	push.k = to.k - object->object.translational_velocity.k;
	/* (what the map laid there to stay is moved by nothing till a hand takes it:
	the claw has) */
	object->item.flags &= ~FLAG(_item_does_not_accelerate_bit);
	item_accelerate(line->bite.object_index, &push, FALSE);
}

static void vr_hook_clicks(
	int hand,
	real drawn);

/* a foe lighter than the player, drawn to them; they stay */
static void vr_hook_foe_comes(
	int hand,
	real_point3d const *chest)
{
	struct vr_hook_line *line = &vr_hook.line[hand];
	real away = distance3d(chest, &object_get(line->bite.object_index)->object.bounding_sphere_center);
	boolean there;

	/* (a client's host draws it, by its word) */
	if (game_connection() == _game_connection_network_client)
		there = away < VR_HOOK_FOE * vr_hook.metre;
	else
		there = vr_flung_draws(line->bite.object_index, chest, line->comes);
	line->rope.load = 0.5f;
	vr_hook_clicks(hand, line->nearest < REAL_MAX ? line->nearest - away : 0.0f);
	line->stuck = away < line->nearest - 0.01f ? 0 : line->stuck + 1;
	line->nearest = MIN(line->nearest, away);
	if (there || line->stuck > VR_HOOK_FOE_STUCK || away > vr_hook_longest())
		vr_hook_let_go(hand, TRUE);
}

/* never through the level: a body's movement sees so many of its edges at
once and leaves the rest out in silence (MAXIMUM_COLLISION_FEATURES_PER_TEST),
which this speed meets more often than a walk does. A tick whose way crosses a
wall ends where it began */
static void vr_hook_walls(
	struct biped_physics *physics)
{
	real_point3d from = physics->position;
	real_vector3d way;
	struct collision_result collision;

	from.z += VR_HOOK_CHEST;
	vector_from_points3d(&physics->position, &physics->new_position, &way);
	if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		&from, &way, physics->biped_index, &collision) || collision.material_index == NONE)
	{
		return;
	}
	platform_log("vr hook: through a wall at %.2f %.2f %.2f, held back", collision.point.x, collision.point.y,
		collision.point.z);
	physics->new_position = physics->position;
	physics->new_velocity = *global_zero_vector3d;
}

/* ---------- code */

int vr_hook_allowed(
	void)
{
	return vr_active() && (vr_render_alone() || network_vr_hook_rules()) && player_input_enabled() &&
		!cinematic_in_progress();
}

boolean vr_hook_flying(
	void)
{
	return vr_hook.flying;
}

long vr_hook_holds(
	int hand)
{
	struct vr_hook_line const *line = &vr_hook.line[hand];

	return line->state == _vr_hook_holds && (line->bite.kind == _vr_hook_object || line->bite.kind == _vr_hook_foe) ?
		line->bite.object_index : NONE;
}

boolean vr_hook_holds_level(
	int hand)
{
	return vr_hook.line[hand].state == _vr_hook_holds && vr_hook.line[hand].bite.kind == _vr_hook_level;
}

void vr_hook_release(
	void)
{
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (vr_hook.line[hand].bite.kind != _vr_hook_item)
			vr_hook_let_go(hand, TRUE);
	}
	vr_hook.vault = 0;
	vr_hook.wished = vr_hook.leap = 0;
}

void vr_hook_soften(
	long unit_index)
{
	if (unit_index == NONE || unit_index != vr_hook.unit_index)
		return;
	vr_hook.flying = TRUE;
	vr_hook.soft = VR_HOOK_SOFT_TICKS;
}

void vr_hook_checkpoint(
	void)
{
	vr_hook_drop();
	vr_hook.flying = FALSE;
	vr_hook.soft = 0;
}

void vr_hook_reset(
	void)
{
	int hand;

	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		if (vr_hook.line[hand].state == _vr_hook_flies || vr_hook.line[hand].state == _vr_hook_holds)
			vr_input_hook_end(hand);
	}
	csmemset(&vr_hook, 0, sizeof(vr_hook));
	vr_hook.unit_index = NONE;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
		vr_hook.line[hand].shots = vr_input_hook(hand)->shots;
}

void vr_hook_refused(
	int hand,
	int shots)
{
	struct vr_hook_line *line = &vr_hook.line[hand];

	if (line->state == _vr_hook_holds && (byte)line->shots == (byte)shots)
	{
		platform_log("vr hook: the host does not take the %s hand's bite", hand == VR_HAND_LEFT ? "left" : "right");
		vr_hook_let_go(hand, TRUE);
	}
}

/* the bends that the network has no room for are left out: those that the cable
goes round the least */
static void vr_hook_fewer_bends(
	real_point3d const *from,
	struct vr_hook_cable *cable)
{
	while (cable->point_count - 1 > NETWORK_VR_HOOK_BENDS)
	{
		real least = REAL_MAX;
		short index, out = 0;

		for (index = 0; index < cable->point_count - 1; index++)
		{
			real_point3d const *before = index ? &cable->points[index - 1] : from;
			real round = distance3d(before, &cable->points[index]) + distance3d(&cable->points[index], &cable->points[index + 1]) -
				distance3d(before, &cable->points[index + 1]);

			if (round < least)
			{
				least = round;
				out = index;
			}
		}
		for (index = out; index < cable->point_count - 1; index++)
			cable->points[index] = cable->points[index + 1];
		cable->point_count--;
	}
}

/* what the host is told of a hand's hook (its kinds are the network's) */
static void vr_hook_told(
	int hand,
	struct network_vr_hook *hook)
{
	struct vr_hook_line const *line = &vr_hook.line[hand];
	struct vr_hook_shown shown;
	struct vr_hook_cable cable;
	short bend;

	csmemset(hook, 0, sizeof(*hook));
	hook->object_index = NONE;
	hook->shots = (byte)line->shots;
	if (line->state == _vr_hook_none || !vr_hook_cable((short)hand, &cable))
		return;
	vr_hook_shown_get(hand, &shown);
	hook->state = line->state;
	hook->kind = line->bite.kind;
	hook->reels = line->state == _vr_hook_holds && line->rope.reel;
	hook->way = shown.way;
	hook->slack = shown.length > 0.0f ? MIN(shown.slack / shown.length, 1.0f) : 0.0f;
	hook->claw = line->bite.point;
	hook->normal = line->bite.normal;
	if (line->bite.kind >= _vr_hook_object)
	{
		hook->object_index = line->bite.object_index;
		hook->node_index = line->bite.node_index;
		hook->claw = line->bite.local;
	}
	vr_hook_fewer_bends(&vr_hook.hands.hand[hand].place, &cable);
	/* (the cable's last place is the claw's) */
	for (bend = 0; bend < cable.point_count - 1; bend++)
		hook->bends[hook->bend_count++] = cable.points[bend];
}

static void vr_hook_tell(
	void)
{
	struct unit_datum const *unit = unit_try_and_get(vr_hook.unit_index);
	struct network_vr_hook told[VR_HAND_COUNT];
	int hand;

	if (!unit || unit->unit.player_index == NONE || !network_vr_hook_rules())
		return;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
		vr_hook_told(hand, &told[hand]);
	network_vr_hook_send(unit->unit.player_index, told);
}

static void vr_hook_hands_frame(
	struct vr_hook_hands const *hands)
{
	int hand;

	vr_hook_reverted();
	if (vr_hook.unit_index != hands->unit_index || vr_hook.structure_bsp_index != global_structure_bsp_index)
	{
		vr_hook_drop();
		if (vr_hook.unit_index != hands->unit_index)
		{
			vr_hook.flying = FALSE;
			vr_hook.soft = 0;
		}
		vr_hook.unit_index = hands->unit_index;
		vr_hook.structure_bsp_index = global_structure_bsp_index;
	}
	vr_hook.hands = *hands;
	vr_hook.metre = hands->metre;
	if (!vr_hook_biped() || !vr_hook_allowed())
	{
		vr_hook_drop();
		/* (a seat, or a death, ends the flight too: what comes after a ride is no
		fall of the hook's. A film leaves one that is in the air as it is) */
		if (!vr_hook_biped())
		{
			vr_hook.flying = FALSE;
			vr_hook.soft = 0;
		}
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
			vr_hook.line[hand].shots = vr_input_hook(hand)->shots;
		return;
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hook_line *line = &vr_hook.line[hand];
		struct vr_hook_hand const *input = vr_input_hook(hand);
		boolean aimed = line->aims && line->in_reach, fires;
		struct vr_hook_bite bite;
		real away;

		if (!input->out)
		{
			vr_hook_let_go(hand, FALSE);
			line->shots = input->shots;
		}
		line->aims = input->ready && input->mark > 0.0f && hands->hand[hand].valid && line->state == _vr_hook_none;
		/* (fired again on its way back: as soon as it is there) */
		fires = line->shots != input->shots && line->state == _vr_hook_none;
		if (line->aims || fires)
		{
			line->in_reach = vr_hook_seek(hands, hand, &bite, &away);
			point_from_line3d(&hands->hand[hand].place, &hands->hand[hand].aim, away * hands->metre, &line->mark);
			line->mark_normal = bite.normal;
			if (line->in_reach)
				line->mark = bite.point;
			if (line->aims && line->in_reach && !aimed)
				vr_haptic(hand, 0.15f, 0.01f);
		}
		if (fires)
		{
			line->shots = input->shots;
			if (!hands->hand[hand].valid)
			{
				vr_input_hook_end(hand);
			}
			else
			{
				line->state = _vr_hook_flies;
				line->bite = bite;
				if (!line->in_reach)
				{
					line->bite.kind = _vr_hook_nothing;
					line->bite.point = line->mark;
				}
				line->away = away;
				line->out = 0.0f;
				vr_hook_sound(_vr_hook_sound_fires, &hands->hand[hand].place);
				vr_haptic(hand, 0.8f, 0.04f);
			}
			line->aims = FALSE;
		}
		switch (line->state)
		{
		case _vr_hook_flies:
			line->out += VR_HOOK_CLAW * hands->seconds;
			if (line->bite.kind != _vr_hook_nothing && !vr_hook_bite_place(&line->bite))
				line->bite.kind = _vr_hook_nothing;
			if (line->out < line->away)
				break;
			line->out = line->away;
			if (line->bite.kind == _vr_hook_nothing)
			{
				platform_log("vr hook: the %s hand's bites nothing in %.0f m", hand == VR_HAND_LEFT ? "left" : "right",
					line->away);
				vr_hook_let_go(hand, TRUE);
			}
			else
				vr_hook_bites(hand);
			break;
		case _vr_hook_holds:
			if (!vr_hook_bite_place(&line->bite))
			{
				vr_hook_let_go(hand, TRUE);
				break;
			}
			vr_hook_arm(hands, hand);
			/* (what it holds is felt, a rope that carries more so) */
			line->shaken -= hands->seconds;
			if (line->shaken <= 0.0f && line->rope.load > 0.08f)
			{
				vr_haptic(hand, 0.06f + 0.30f * MIN(line->rope.load, 1.0f), 0.05f);
				line->shaken = 0.04f;
			}
			break;
		case _vr_hook_returns:
			line->back += hands->seconds;
			if (line->back >= VR_HOOK_BACK)
				line->state = _vr_hook_none;
			break;
		}
	}
}

void vr_hook_frame(
	struct vr_hook_hands const *hands)
{
	vr_hook_hands_frame(hands);
	vr_hook_tell();
}

real vr_hook_metre(
	void)
{
	return vr_hook.metre;
}

void vr_hook_shown_get(
	int hand,
	struct vr_hook_shown *shown)
{
	struct vr_hook_line *line = &vr_hook.line[hand];
	real_point3d chest = vr_hook.hands.head;
	struct vr_hook_cable cable;
	short index;

	csmemset(shown, 0, sizeof(*shown));
	shown->hand = vr_hook.hands.hand[hand].place;
	shown->shots = line->shots;
	shown->aims = line->aims;
	shown->mark_shown = vr_input_hook(hand)->mark;
	shown->in_reach = line->in_reach;
	shown->mark = line->mark;
	shown->mark_normal = line->mark_normal;
	if (line->state == _vr_hook_none)
		return;
	/* (where what it holds is in this picture) */
	if (line->state == _vr_hook_holds)
		vr_hook_bite_place(&line->bite);
	shown->out = TRUE;
	shown->holds = line->state == _vr_hook_holds;
	shown->point = line->bite.point;
	shown->normal = line->bite.normal;
	shown->way = line->state == _vr_hook_flies ? line->out / MAX(line->away, 0.1f) :
		line->state == _vr_hook_returns ? 1.0f - line->back / VR_HOOK_BACK : 1.0f;
	shown->length = 0.0f;
	if (vr_hook_cable_from(hand, &shown->hand, &cable))
	{
		for (index = 0; index < cable.point_count; index++)
			shown->length += distance3d(index ? &cable.points[index - 1] : &shown->hand, &cable.points[index]);
	}
	if (shown->holds && line->bite.kind != _vr_hook_item && line->rope.length > 0.0f)
	{
		chest.z += VR_HOOK_CHEST - VR_HOOK_HEAD;
		if (!line->rope.taut && !line->rope.reel)
		{
			shown->slack = MAX(line->rope.length - distance3d(&chest, line->path.count ?
				(real_point3d const *)vr_rope_path_pivot(&line->path) : &shown->point), 0.0f);
		}
		shown->load = PIN(line->rope.load, 0.0f, 1.0f);
	}
	else if (line->state == _vr_hook_returns)
	{
		shown->slack = shown->length * 0.02f;
	}
}

boolean vr_hook_cable(
	short hand,
	struct vr_hook_cable *cable)
{
	return hand >= 0 && hand < VR_HAND_COUNT && vr_hook_cable_from(hand, &vr_hook.hands.hand[hand].place, cable);
}

boolean vr_hook_cable_from(
	int hand,
	real_point3d const *from,
	struct vr_hook_cable *cable)
{
	struct vr_hook_line *line = &vr_hook.line[hand];
	real_point3d last = *from;
	real left = 0.0f;
	short index;

	csmemset(cable, 0, sizeof(*cable));
	if (line->state == _vr_hook_none)
		return FALSE;
	cable->state = line->state;
	if (line->state == _vr_hook_holds)
		vr_hook_bite_place(&line->bite);
	for (index = line->state == _vr_hook_flies || !line->laid ? 0 : (short)line->path.count; index > 0; index--)
	{
		struct vr_rope_bend const *bend = &line->path.bends[index - 1];
		real_point3d *point = &cable->points[cable->point_count++];

		*point = *(real_point3d const *)bend->place;
		/* (where the thing it lies on is in this picture) */
		if (bend->rides && object_try_and_get(bend->thing))
		{
			matrix4x3_transform_point(object_get_node_matrix(bend->thing, (short)bend->part), (real_point3d const *)bend->ridden[0],
				point);
		}
	}
	cable->points[cable->point_count++] = line->bite.point;
	if (line->state == _vr_hook_holds)
		return TRUE;
	/* (on its way there or back: so much of that) */
	for (index = 0; index < cable->point_count; index++)
	{
		left += distance3d(&last, &cable->points[index]);
		last = cable->points[index];
	}
	left *= line->state == _vr_hook_flies ? PIN(line->out / MAX(line->away, 0.1f), 0.0f, 1.0f) :
		1.0f - PIN(line->back / VR_HOOK_BACK, 0.0f, 1.0f);
	last = *from;
	for (index = 0; index < cable->point_count; index++)
	{
		real part = distance3d(&last, &cable->points[index]);

		if (part >= left)
		{
			points_interpolate(&last, &cable->points[index], part > 0.0f ? left / part : 1.0f, &cable->points[index]);
			cable->point_count = index + 1;
			break;
		}
		left -= part;
		last = cable->points[index];
	}
	return TRUE;
}

void vr_hook_biped_prepare(
	struct biped_physics *physics)
{
	boolean pulls, holds = FALSE;
	real_point3d chest;
	int hand;

	network_vr_hook_biped_prepare(physics);
	if (vr_hook.unit_index == NONE || physics->biped_index != vr_hook.unit_index)
		return;
	vr_hook_reverted();
	chest = physics->position;
	chest.z += VR_HOOK_CHEST;
	if (distance3d(&chest, &vr_hook.chest) > VR_HOOK_BODY_JUMP)
		vr_hook_drop();
	vr_hook.chest = chest;
	vr_hook_jump_read(vr_hook_biped());
	pulls = vr_hook.vault > 0;
	if (TEST_FLAG(physics->in_flags, _biped_physics_in_dead_bit))
	{
		vr_hook_drop();
		vr_hook.flying = FALSE;
		vr_hook.soft = 0;
		return;
	}
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hook_line *line = &vr_hook.line[hand];
		real_point3d was = line->bite.point, claw;
		real away;

		if (line->state != _vr_hook_holds)
			continue;
		if (line->laid)
			was = line->held;
		if (!vr_hook_bite_place(&line->bite))
		{
			vr_hook_let_go(hand, TRUE);
			continue;
		}
		if (line->bite.kind == _vr_hook_item)
		{
			vr_hook_item(hand, &chest);
			continue;
		}
		if (line->comes >= 1.0f)
		{
			vr_hook_foe_comes(hand, &chest);
			continue;
		}
		/* (from the hand that fired it, past what may stand before the chest) */
		if (!line->laid)
		{
			vr_hook_claw_end(&line->bite, &claw);
			vr_rope_path_begin(&line->path, claw.n, vr_hook.hands.hand[hand].place.n);
			line->laid = TRUE;
		}
		line->held = line->bite.point;
		vr_hook_lay(hand, &chest);
		away = distance3d(&chest, (real_point3d const *)line->rope.anchor);
		if (distance3d(&was, &line->bite.point) > VR_HOOK_ANCHOR_JUMP ||
			away + line->path.wrapped > vr_hook_longest())
		{
			vr_hook_let_go(hand, TRUE);
			continue;
		}
		/* (one that comes flying along it is drawn in no slower than that) */
		if (!(line->rope.length > 0.0f) && away > 0.0f)
		{
			real_vector3d to;

			vector_from_points3d(&chest, (real_point3d const *)line->rope.anchor, &to);
			line->rope.most = PIN(dot_product3d(&physics->velocity, &to) / away + VR_HOOK_FASTER * VR_ROPE_SPEED, VR_ROPE_REEL,
				VR_ROPE_FASTEST);
		}
		/* (on its way over a ledge the body goes where that is: the rope gives) */
		if (!(line->rope.length > 0.0f) || (vr_hook.vault > 0 && line->rope.length < away))
			line->rope.length = away;
		holds = TRUE;
		/* (the arm alone, near a corner that the rope lies on, hauls the player
		round it or over it too) */
		line->rope.reel = vr_input_hook(hand)->reel || line->bite.kind == _vr_hook_foe ||
			(line->rope.bent && line->pulled > 0.0f && away < VR_HOOK_LEDGE_NEAR * vr_hook.metre);
		/* (the two of a weight: half of it each) */
		if (line->comes > 0.0f)
		{
			line->rope.shared = (1.0f - line->comes) * VR_ROPE_REEL;
			/* (nor does its way to the player carry them off before it) */
			csmemset(line->rope.moved, 0, sizeof(line->rope.moved));
			if (game_connection() != _game_connection_network_client)
				(void)vr_flung_draws(line->bite.object_index, &chest, line->comes);
		}
		line->rope.take = MIN(line->pulled, 0.5f * vr_hook.metre);
		line->pulled = 0.0f;
		vr_hook_slings(physics, line, &chest);
		pulls = pulls || line->rope.reel || line->rope.take > 0.0f;
	}
	if (holds || vr_hook.vault > 0)
	{
		vr_hook.flying = TRUE;
		vr_hook.soft = VR_HOOK_SOFT_TICKS;
	}
	/* (drawn in, it leaves the ground) */
	if (pulls)
	{
		SET_FLAG(physics->in_flags, _biped_physics_in_airborne_bit, TRUE);
		SET_FLAG(physics->in_flags, _biped_physics_in_slipping_bit, FALSE);
		physics->existing_support_surface_index = NONE;
	}
	if (vr_hook.flying && TEST_FLAG(physics->in_flags, _biped_physics_in_airborne_bit))
	{
		float wished[2], next[2];

		vr_hook_wish(physics, wished);
		vr_rope_air(physics->velocity.n, wished, physics->airborne_acceleration_maximum, holds || vr_hook.vault > 0 ? 0.0f :
			VR_ROPE_STEER, next);
		/* (what the game then makes of its wish, that and no other: it adds the
		air's velocity to that, and goes there by no more than so much) */
		physics->air_frame_velocity.i = next[0] - wished[0];
		physics->air_frame_velocity.j = next[1] - wished[1];
		physics->airborne_acceleration_maximum = REAL_MAX;
	}
	else if (vr_hook.flying)
	{
		float wished[2];

		/* (landed at speed, it slides, unless the stick is pulled back) */
		vr_hook_wish(physics, wished);
		if (vr_hook_carried(&physics->velocity) &&
			wished[0] * physics->velocity.i + wished[1] * physics->velocity.j >= 0.0f)
		{
			physics->acceleration_maximum = vr_sling_grip(vr_hook.ground, physics->acceleration_maximum);
		}
	}
}

/* the launcher's pawl, no faster than an ear counts, as `drawn` (world units)
of the rope comes in */
static void vr_hook_clicks(
	int hand,
	real drawn)
{
	struct vr_hook_line *line = &vr_hook.line[hand];

	line->clicked += MAX(drawn, 0.0f) / vr_hook.metre;
	if (line->clicked > 1.0f)
	{
		line->clicked = 0.0f;
		vr_hook_sound(_vr_hook_sound_clicks, &vr_hook.hands.hand[hand].place);
	}
}

/* a tick of a rope that slings the body: as what it bit sees it, which may
move */
static void vr_hook_slung(
	int hand,
	float const place[3],
	real_vector3d *velocity)
{
	struct vr_hook_line *line = &vr_hook.line[hand];
	real away = distance3d((real_point3d const *)place, &line->bite.point);
	int axis;

	for (axis = 0; axis < 3; axis++)
		velocity->n[axis] -= line->rope.moved[axis];
	line->rope.load = vr_sling_draw(&line->sling, line->bite.point.n, place, line->rope.most, velocity->n);
	for (axis = 0; axis < 3; axis++)
		velocity->n[axis] += line->rope.moved[axis];
	vr_hook_clicks(hand, line->rope.length - away);
	line->rope.length = MAX(away, VR_ROPE_HOLD);
	line->rope.taut = FALSE;
	line->rope.take = 0.0f;
	line->rope.gave = 0.0f;
}

void vr_hook_biped_pull(
	struct biped_physics *physics)
{
	struct vr_rope ropes[VR_HAND_COUNT];
	int hands[VR_HAND_COUNT], hand, count = 0;
	float place[3];

	if (vr_hook.unit_index == NONE || physics->biped_index != vr_hook.unit_index || vr_hook_leaps(physics))
		return;
	if (vr_hook.vault > 0)
	{
		vr_hook.vault--;
		/* (the claw lets go as the body passes it) */
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			struct vr_hook_line *line = &vr_hook.line[hand];

			/* (what the launcher gave before it is no wall rubbed on after) */
			line->rope.gave = 0.0f;
			/* (not one that goes on from there, round the ledge) */
			if (!vr_hook.vault || (!vr_hook.vault_on && line->bite.point.z < physics->position.z + VR_HOOK_CHEST))
				vr_hook_let_go(hand, TRUE);
		}
		physics->new_velocity = physics->velocity;
		if (!vr_rope_vault(physics->position.n, physics->width, vr_hook.ledge.n, physics->new_velocity.n))
			vr_hook.vault = 0;
		return;
	}
	place[0] = physics->position.x;
	place[1] = physics->position.y;
	place[2] = physics->position.z + VR_HOOK_CHEST;
	for (hand = 0; hand < VR_HAND_COUNT; hand++)
	{
		struct vr_hook_line *line = &vr_hook.line[hand];

		if (line->state != _vr_hook_holds || line->bite.kind == _vr_hook_item || !(line->rope.length > 0.0f))
			continue;
		if (line->sling.on)
		{
			vr_hook_slung(hand, place, &physics->new_velocity);
		}
		else
		{
			hands[count] = hand;
			ropes[count++] = vr_hook.line[hand].rope;
		}
	}
	if (!count)
		return;
	vr_rope_tick(ropes, count, place, physics->new_velocity.n,
		!TEST_FLAG(physics->in_flags, _biped_physics_in_airborne_bit));
	for (hand = 0; hand < count; hand++)
	{
		struct vr_hook_line *line = &vr_hook.line[hands[hand]];

		vr_hook_clicks(hands[hand], line->rope.length - ropes[hand].length);
		line->rope = ropes[hand];
	}
}

/* the game kills who falls faster than about 31 m/s, before any ground: a
player still flying from the hook falls no faster than a rope lets them, over
any ground (looked for so far down, metres: a swing climbs higher than any
fall the levels were made for). A pit that has none to stand on is the game's */
#define VR_HOOK_FALL_GROUND 600.0f
static void vr_hook_falls(
	struct biped_physics *physics)
{
	struct collision_result collision;
	real_vector3d down;

	if (!vr_hook.flying || physics->new_velocity.k > -VR_ROPE_FASTEST)
		return;
	set_real_vector3d(&down, 0.0f, 0.0f, -VR_HOOK_FALL_GROUND * vr_hook.metre);
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		&physics->new_position, &down, physics->biped_index, &collision) && collision.material_index != NONE)
	{
		physics->new_velocity.k = -VR_ROPE_FASTEST;
	}
}

real vr_hook_unhurt(
	struct biped_datum const *biped)
{
	struct game_globals_falling_damage const *falling = TAG_BLOCK_GET_ELEMENT(
		&scenario_get_game_globals()->falling_damage, 0, struct game_globals_falling_damage);

	return MIN(biped_definition_get(biped->definition_index)->biped.minimum_hard_landing_velocity * VR_HOOK_TICK,
		falling->runtime_minimum_damage_velocity) * 0.95f;
}

void vr_hook_biped_land(
	struct biped_physics *physics)
{
	struct biped_datum *biped;
	real_point3d chest;
	int hand;

	network_vr_hook_biped_land(physics);
	if (vr_hook.unit_index == NONE || physics->biped_index != vr_hook.unit_index || (!vr_hook.flying && !vr_hook.soft))
		return;
	/* (no harm, nor the second on one's knees) */
	if (physics->landing_velocity > 0.0f && vr_hook.soft > 0 && (biped = vr_hook_biped()) != NULL)
	{
		real most = vr_hook_unhurt(biped);

		if (physics->landing_velocity > most)
		{
			platform_log("vr hook: landed at %.1f m/s, unhurt", physics->landing_velocity / VR_ROPE_SPEED);
			physics->landing_velocity = most;
		}
	}
	vr_hook_walls(physics);
	vr_hook_falls(physics);
	if (!TEST_FLAG(physics->out_flags, _biped_physics_out_airborne_bit))
	{
		vr_hook.ground++;
		vr_hook_hops(physics);
		if (vr_hook.vault <= 0 && !TEST_FLAG(physics->in_flags, _biped_physics_in_airborne_bit) &&
			(vr_hook.ground > VR_HOOK_GLIDE_TICKS || !vr_hook_carried(&physics->new_velocity)))
		{
			vr_hook.flying = FALSE;
		}
		if (vr_hook.soft > 0)
			vr_hook.soft--;
	}
	else
	{
		vr_hook.ground = 0;
	}
	chest = physics->new_position;
	chest.z += VR_HOOK_CHEST;
	for (hand = 0; hand < VR_HAND_COUNT && vr_hook.vault <= 0; hand++)
	{
		struct vr_hook_line *line = &vr_hook.line[hand];
		real away;

		if (line->state != _vr_hook_holds || line->bite.kind == _vr_hook_item || line->comes >= 1.0f)
			continue;
		away = distance3d(&chest, (real_point3d const *)line->rope.anchor);
		if (line->bite.kind == _vr_hook_foe && !line->path.count)
		{
			real speed;

			/* (the rope draws no nearer than VR_ROPE_HOLD, whatever the
			world's scale) */
			if (away > MAX(VR_HOOK_FOE * vr_hook.metre, 1.15f * VR_ROPE_HOLD))
				continue;
			speed = magnitude3d(&physics->new_velocity);
			if (speed > VR_HOOK_FOE_SPEED * VR_ROPE_SPEED)
				scale_vector3d(&physics->new_velocity, VR_HOOK_FOE_SPEED * VR_ROPE_SPEED / speed, &physics->new_velocity);
			vr_hook_let_go(hand, TRUE);
			continue;
		}
		if (line->sling.on && vr_sling_passed(&line->sling, chest.n))
		{
			platform_log("vr hook: slung past the claw at %.1f m/s", magnitude3d(&physics->new_velocity) / VR_ROPE_SPEED);
			vr_hook_let_go(hand, TRUE);
			continue;
		}
		if (!line->rope.reel)
		{
			line->stuck = 0;
			line->nearest = away + line->path.wrapped;
			continue;
		}
		/* (there, or something in the way: over the edge, if there is one) */
		if (away + line->path.wrapped < line->nearest - 0.01f)
		{
			line->nearest = away + line->path.wrapped;
			line->stuck = 0;
		}
		else
		{
			line->stuck++;
		}
		if (line->sling.on)
		{
			/* (something in the way: to the claw, then, as to any other) */
			if (line->stuck >= VR_HOOK_STUCK_TICKS)
				line->unslung = TRUE;
			continue;
		}
		if (line->stuck >= VR_HOOK_STUCK_TICKS || away < VR_HOOK_LEDGE_NEAR * vr_hook.metre)
		{
			struct vr_hook_bite corner = line->bite;

			line->stuck = 0;
			if (line->path.count)
			{
				struct vr_rope_bend const *bend = &line->path.bends[line->path.count - 1];

				/* (round any other corner the rope takes it) */
				if (!bend->ledge)
					continue;
				corner.point = *(real_point3d const *)bend->place;
				corner.normal = *(real_vector3d const *)bend->wall;
			}
			if (vr_hook_ledge(physics, &corner, &vr_hook.ledge))
			{
				vr_hook.vault_on = line->path.count > 0;
				platform_log("vr hook: over the ledge, %.1f m up",
					(vr_hook.ledge.z - (physics->new_position.z - physics->width)) / vr_hook.metre);
				vr_hook.vault = VR_HOOK_VAULT_TICKS;
			}
		}
	}
}

#endif
