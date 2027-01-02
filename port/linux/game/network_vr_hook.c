/*
NETWORK_VR_HOOK.C

The grappling hook in a network game (network_vr_hook.h). The player's own
machine flies the player, as it does all their movement, and the host takes
their word for where they are within bounds (network_distributed.c); the rope
is faster and higher than a jump, so the host widens those for a player whose
hook it takes, and for no other.

It takes a bite of a player on foot of the machine that says so, of a hand that
their pose says is empty, no further than the hook reaches, on something that
is there, in sight, and not oftener than a hook can be fired. A bite it does
not take it gives back: that machine's claw lets go, and the player falls as
the host has them. What a hook does to others is the host's: a weapon or an
equipment that it holds comes to the player there, and is taken as any is.

A hook is told whole once a tick, unreliably, as the poses are: a lost one is
overtaken by the next, and one not heard of is gone.
*/

#include "cseries.h"
#include "network_vr_hook.h"
#include "network_vr.h"
#include "network_distributed.h"
#include "halo_vr.h"
#include "vr_flung.h"
#include "vr_rope.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "items/items.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "objects/objects.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "units/biped_definitions.h"
#include "units/bipeds.h"
#include "units/units.h"

#include <math.h>
#include <string.h>

void platform_log(char const *format, ...);
int config_boolean(char const *name);
char const *config_string(char const *name);

/* ---------- constants */

/* a claw's place, the world's or in a thing's node, is no further than this
from its origin */
#define NETWORK_VR_HOOK_WORLD_BOUND 5000.0f
#define NETWORK_VR_HOOK_NODE_BOUND 50.0f
/* a bend's place from the claw's: parts of a world unit (20 each way) */
#define NETWORK_VR_HOOK_BEND_SCALE 1600.0f
/* how far ahead of the host's clock a word may be stamped (network_vr.c's) */
#define NETWORK_VR_HOOK_AHEAD 60
/* the claw goes no way in sight's last part (world units), and what it bit is
within this of it, over and under */
#define NETWORK_VR_HOOK_SHORT 0.2f
/* a claw that moved this far (world units) on the level bit again */
#define NETWORK_VR_HOOK_MOVED 0.05f
/* the player's end of the rope, over the lower end of their body's pill */
#define NETWORK_VR_HOOK_CHEST 0.35f
/* an item comes so fast (vr_hook.c's: 16 m/s, a little up), to so near */
#define NETWORK_VR_HOOK_ITEM_SPEED (16.0f * VR_ROPE_SPEED)
#define NETWORK_VR_HOOK_ITEM_UP (1.0f * VR_ROPE_SPEED)
#define NETWORK_VR_HOOK_ITEM_NEAR (1.0f * VR_ROPE_METRE)
/* a player still flying falls no faster than their rope lets them, over any
ground (looked for so far down, world units: 600 m). A pit that has none to
stand on is the game's */
#define NETWORK_VR_HOOK_GROUND (600.0f * VR_ROPE_METRE)
/* the ticks a hook that is in is still told so */
#define NETWORK_VR_HOOK_LAST_WORDS 5

enum
{
	_distributed_vr_hook_right_hand_bit,
	_distributed_vr_hook_reels_bit,
	NUMBER_OF_DISTRIBUTED_VR_HOOK_BITS
};

/* ---------- structures */

/* a hand's hook on the wire, one or two a message: the claw in the world
(on the level or nothing) or in a thing's node, the bends from the claw */
struct distributed_vr_hook
{
	byte player_index;
	byte flags;
	byte state;
	byte kind;
	byte way;
	byte slack;
	byte shots;
	byte bend_count;
	short node_index;
	struct distributed_vector normal;
	long object_index;
	real_point3d claw;
	struct distributed_vector bends[NETWORK_VR_HOOK_BENDS];
	word reserved;
};

typedef char network_vr_hook_entry_size_assert[sizeof(struct distributed_vr_hook) == 64 ? 1 : -1];

struct distributed_vr_hook_message
{
	struct distributed_message_header header;
	struct distributed_vr_hook entries[2];
};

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

/* ---------- globals */

/* each player's hands' hooks: the latest word, its sender's tick (NONE: none
yet) and this machine's as it came; and on the host whether its bite is taken,
that bite as it was then, the words of one that was not, and when the hand's
last was */
struct network_vr_hook_line
{
	long time, taken_time;
	struct network_vr_hook hook, bite;
	boolean bitten;
	short tries;
	long bitten_time;
};

static struct
{
	struct network_vr_hook_line lines[2];
	/* (the host) the unit it flies, for so many ticks on the ground yet */
	long unit_index;
	short soft;
	/* and one that comes off a vehicle in the air (vr_board.c), which gives it
	no leave to fly */
	long falls_index;
	short falls;
} network_vr_hooks[MAXIMUM_TRACKED_PLAYERS];
/* any was heard of this game */
static boolean network_vr_hook_any = FALSE;
static long network_vr_hook_sent_time = NONE;
static short network_vr_hook_words[2];

/* ---------- private code */

static struct biped_datum *network_vr_hook_biped(
	long unit_index)
{
	struct biped_datum *biped = unit_index == NONE ? NULL : (struct biped_datum *)
		object_try_and_get_and_verify_type(unit_index, _object_mask_biped);

	return biped && biped->object.parent_object_index == NONE &&
		!TEST_FLAG(biped->object.damage_flags, _object_dead_bit) ? biped : NULL;
}

/* the thing a claw is in, NULL if it is gone, or no such one has its node */
static struct object_datum *network_vr_hook_object(
	struct network_vr_hook const *hook)
{
	struct object_datum *object = distributed_object_index_valid(hook->object_index) ?
		object_try_and_get(hook->object_index) : NULL;

	return object && hook->node_index >= 0 &&
		hook->node_index < (long)(object->object.node_matrices.size / (long)sizeof(real_matrix4x3)) ? object : NULL;
}

static boolean network_vr_hook_valid(
	struct network_vr_hook const *hook)
{
	boolean thing = hook->kind >= _network_vr_hook_object;
	real bound = thing ? NETWORK_VR_HOOK_NODE_BOUND : NETWORK_VR_HOOK_WORLD_BOUND;

	/* (so written that a number that is none is not within) */
	return hook->state >= _network_vr_hook_none && hook->state < NUMBER_OF_NETWORK_VR_HOOK_STATES &&
		hook->kind >= _network_vr_hook_nothing && hook->kind < NUMBER_OF_NETWORK_VR_HOOK_KINDS &&
		hook->bend_count >= 0 && hook->bend_count <= NETWORK_VR_HOOK_BENDS &&
		(thing || hook->object_index == NONE) &&
		(hook->state != _network_vr_hook_holds || hook->kind != _network_vr_hook_nothing) &&
		distributed_point_valid(&hook->claw, bound);
}

static void network_vr_hook_pack(
	short player_index,
	short hand,
	struct network_vr_hook const *hook,
	struct distributed_vr_hook *entry)
{
	real_point3d claw;
	short index;

	csmemset(entry, 0, sizeof(*entry));
	entry->player_index = (byte)player_index;
	entry->flags = (byte)((hand ? FLAG(_distributed_vr_hook_right_hand_bit) : 0) |
		(hook->reels ? FLAG(_distributed_vr_hook_reels_bit) : 0));
	entry->state = (byte)hook->state;
	entry->shots = hook->shots;
	entry->object_index = NONE;
	if (hook->state == _network_vr_hook_none || !network_vr_hook_place(hook, &claw))
		return;
	entry->kind = (byte)hook->kind;
	entry->way = (byte)(long)floor(PIN(hook->way, 0.0f, 1.0f) * 255.0f + 0.5f);
	entry->slack = (byte)(long)floor(PIN(hook->slack, 0.0f, 1.0f) * 255.0f + 0.5f);
	entry->object_index = hook->object_index;
	entry->node_index = hook->node_index;
	entry->claw = hook->claw;
	distributed_vector_pack(&hook->normal, DISTRIBUTED_UNIT_SCALE, &entry->normal);
	entry->bend_count = (byte)hook->bend_count;
	for (index = 0; index < hook->bend_count; index++)
	{
		real_vector3d from;

		vector_from_points3d(&claw, &hook->bends[index], &from);
		distributed_vector_pack(&from, NETWORK_VR_HOOK_BEND_SCALE, &entry->bends[index]);
	}
}

/* FALSE: not one to take. (What it bit gone from this machine, or not here
yet: a claw that flies to nothing, which is drawn nowhere) */
static boolean network_vr_hook_unpack(
	struct distributed_vr_hook const *entry,
	struct network_vr_hook *hook)
{
	real_point3d claw;
	short index;

	csmemset(hook, 0, sizeof(*hook));
	if (entry->flags >= FLAG(NUMBER_OF_DISTRIBUTED_VR_HOOK_BITS))
		return FALSE;
	hook->state = entry->state;
	hook->kind = entry->kind;
	hook->reels = TEST_FLAG(entry->flags, _distributed_vr_hook_reels_bit) != 0;
	hook->way = (real)entry->way / 255.0f;
	hook->slack = (real)entry->slack / 255.0f;
	hook->shots = entry->shots;
	hook->object_index = entry->object_index;
	hook->node_index = entry->node_index;
	hook->claw = entry->claw;
	hook->bend_count = entry->bend_count;
	if (!network_vr_hook_valid(hook))
		return FALSE;
	distributed_unit_vector_unpack(&entry->normal, &hook->normal);
	if (!network_vr_hook_place(hook, &claw))
	{
		hook->bend_count = 0;
		return TRUE;
	}
	for (index = 0; index < hook->bend_count; index++)
	{
		real_vector3d from;

		distributed_vector_unpack(&entry->bends[index], NETWORK_VR_HOOK_BEND_SCALE, &from);
		point_from_line3d(&claw, &from, 1.0f, &hook->bends[index]);
	}
	return TRUE;
}

/* the same bite: its thing, and its place in that thing's node */
static boolean network_vr_hook_same(
	struct network_vr_hook const *a,
	struct network_vr_hook const *b)
{
	return a->state == _network_vr_hook_holds && b->state == _network_vr_hook_holds && a->kind == b->kind &&
		a->object_index == b->object_index && a->node_index == b->node_index &&
		distance_squared3d(&a->claw, &b->claw) <= NETWORK_VR_HOOK_MOVED * NETWORK_VR_HOOK_MOVED;
}

/* nothing of the level between the two, but for the end's last part */
static boolean network_vr_hook_sees(
	long unit_index,
	real_point3d const *from,
	real_point3d const *to)
{
	struct collision_result collision;
	real_vector3d ray;
	real length;

	vector_from_points3d(from, to, &ray);
	length = magnitude3d(&ray);
	if (length <= NETWORK_VR_HOOK_SHORT)
		return TRUE;
	scale_vector3d(&ray, (length - NETWORK_VR_HOOK_SHORT) / length, &ray);
	return !collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		from, &ray, unit_index, &collision);
}

/* (the host) why a client's player's claw did not bite there; NULL: it did */
static char const *network_vr_hook_refusal(
	short player_index,
	short hand,
	struct network_vr_hook const *hook)
{
	struct player_datum *player = distributed_player(player_index);
	struct unit_datum *unit = player ? (struct unit_datum *)network_vr_hook_biped(player->unit_index) : NULL;
	struct network_vr_pose const *pose = unit ? network_vr_pose_get(unit->unit.player_index) : NULL;
	struct network_vr_hook_line const *line = &network_vr_hooks[player_index].lines[hand];
	long now = game_time_get();
	real_point3d place, eyes, claw;

	if (!unit)
		return "not on foot";
	if (!pose || !TEST_FLAG(pose->flags, _network_vr_pose_left_hand_bit + hand))
		return "no pose of the hand";
	if (hand == (TEST_FLAG(pose->flags, _network_vr_pose_left_handed_bit) ? 0 : 1) ?
		!TEST_FLAG(pose->flags, _network_vr_pose_bare_bit) : pose->off_slot != NONE)
	{
		return "the hand holds a weapon";
	}
	if (line->bitten_time != NONE && now >= line->bitten_time && now - line->bitten_time < NETWORK_VR_HOOK_APART)
		return "too soon";
	/* (a claw does not move but by another shot) */
	if (line->bitten_time != NONE && hook->shots == line->bite.shots && !network_vr_hook_same(hook, &line->bite))
		return "elsewhere by the same shot";
	if (!network_vr_hook_place(hook, &claw))
		return "nothing there";
	point_from_line3d(&unit->object.position, &pose->hands[hand], 1.0f, &place);
	point_from_line3d(&unit->object.position, &pose->head, 1.0f, &eyes);
	if (!(distance_squared3d(&place, &claw) <= NETWORK_VR_HOOK_REACH * NETWORK_VR_HOOK_REACH))
		return "out of its reach";
	if (hook->kind == _network_vr_hook_level)
	{
		struct collision_result collision;
		real_point3d over;
		real_vector3d under;

		point_from_line3d(&claw, &hook->normal, NETWORK_VR_HOOK_SHORT, &over);
		scale_vector3d(&hook->normal, -2.0f * NETWORK_VR_HOOK_SHORT, &under);
		if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
			&over, &under, player->unit_index, &collision))
		{
			return "nothing there";
		}
	}
	else
	{
		struct object_datum const *object = network_vr_hook_object(hook);

		if (hook->object_index == player->unit_index || !object)
			return "nothing there";
		if (!(distance_squared3d(&claw, &object->object.bounding_sphere_center) <=
			(object->object.bounding_sphere_radius + 1.0f) * (object->object.bounding_sphere_radius + 1.0f)))
		{
			return "not on it";
		}
		if ((hook->kind == _network_vr_hook_item) !=
			(TEST_FLAG(FLAG(_object_type_weapon) | FLAG(_object_type_equipment), object->object.type) != 0))
		{
			return "no such thing";
		}
		if (hook->kind == _network_vr_hook_item && (object->object.parent_object_index != NONE ||
			(object->object.type == _object_type_weapon && !unit_can_use_weapon(player->unit_index, hook->object_index))))
		{
			return "an item that does not come";
		}
	}
	if (!network_vr_hook_sees(player->unit_index, &place, &claw) &&
		!network_vr_hook_sees(player->unit_index, &eyes, &claw))
	{
		return "out of sight";
	}
	return NULL;
}

/* (the host) the player's claw holds, by a word not old */
static boolean network_vr_hook_holding(
	short player_index,
	short hand)
{
	struct network_vr_hook_line const *line = &network_vr_hooks[player_index].lines[hand];
	long age = game_time_get() - line->taken_time;

	return line->time != NONE && line->bitten && line->hook.state == _network_vr_hook_holds && age >= 0 &&
		age <= NETWORK_VR_HOOK_TICKS;
}

/* a word taken, newer than the hand's last; FALSE for another. On the host,
of a client's player (`checked`), a bite not taken is no hold: `refused` once
it was read so many times */
static boolean network_vr_hook_take(
	short player_index,
	short hand,
	long time,
	struct network_vr_hook const *hook,
	boolean checked,
	boolean *refused)
{
	struct network_vr_hook_line *line = &network_vr_hooks[player_index].lines[hand];

	*refused = FALSE;
	if (line->time != NONE && time <= line->time)
		return FALSE;
	if (hook->state != _network_vr_hook_holds)
	{
		line->bitten = FALSE;
		line->tries = 0;
	}
	else if (!checked)
	{
		line->bitten = TRUE;
	}
	else if (!line->bitten || !network_vr_hook_same(hook, &line->bite))
	{
		char const *why = network_vr_hook_refusal(player_index, hand, hook);

		if (line->bitten)
			line->tries = 0;
		line->bitten = !why;
		if (!why)
		{
			line->tries = 0;
			line->bitten_time = game_time_get();
			line->bite = *hook;
			platform_log("network vr hook: player %d's %s hand's holds %s %08lx", player_index, hand ? "right" : "left",
				hook->kind == _network_vr_hook_level ? "the level" : hook->kind == _network_vr_hook_foe ? "a foe" :
				hook->kind == _network_vr_hook_item ? "an item" : "an object", hook->object_index);
		}
		else
		{
			if (line->tries < NETWORK_VR_HOOK_TRIES && ++line->tries == NETWORK_VR_HOOK_TRIES)
			{
				platform_log("network vr hook: player %d's %s hand's not taken: %s", player_index,
					hand ? "right" : "left", why);
			}
			*refused = line->tries >= NETWORK_VR_HOOK_TRIES;
		}
	}
	line->time = time;
	line->taken_time = game_time_get();
	line->hook = *hook;
	if (checked && line->bitten)
	{
		/* (where it was taken, whatever is said since: a claw that holds does
		not move) */
		line->hook.claw = line->bite.claw;
		line->hook.normal = line->bite.normal;
	}
	network_vr_hook_any = TRUE;
	return TRUE;
}

/* (the host) a player's hand's hook to each client machine that can see the
player, but the one it came from (NONE: the host's) */
static void network_vr_hook_relay(
	short player_index,
	short hand,
	long from_machine_index)
{
	long machines[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	struct distributed_vr_hook_message message;
	word size = sizeof(message.header) + sizeof(message.entries[0]);
	short count, index;

	network_vr_hook_pack(player_index, hand, &network_vr_hooks[player_index].lines[hand].hook, &message.entries[0]);
	count = distributed_client_machines(machines, NUMBEROF(machines));
	for (index = 0; index < count; index++)
	{
		if (machines[index] != from_machine_index && distributed_machine_sees_player(machines[index], player_index))
			distributed_send_to_machine(machines[index], &message, _distributed_message_vr_hook_down, 1, size);
	}
}

/* (the host) an item the player's claw holds, drawn to them */
static void network_vr_hook_item(
	struct network_vr_hook_line *line,
	real_point3d const *chest)
{
	struct item_datum *item = (struct item_datum *)network_vr_hook_object(&line->hook);
	real_point3d place;
	real_vector3d to, push;

	if (!item || item->object.parent_object_index != NONE || !network_vr_hook_place(&line->hook, &place))
	{
		line->bitten = FALSE;
		return;
	}
	vector_from_points3d(&place, chest, &to);
	/* (nor from further than any cable) */
	if (!(magnitude_squared3d(&to) <= NETWORK_VR_HOOK_LONGEST * NETWORK_VR_HOOK_LONGEST))
	{
		line->bitten = FALSE;
		return;
	}
	if (normalize3d(&to) < NETWORK_VR_HOOK_ITEM_NEAR)
		return;
	scale_vector3d(&to, NETWORK_VR_HOOK_ITEM_SPEED, &to);
	to.k += NETWORK_VR_HOOK_ITEM_UP;
	push.i = to.i - item->object.translational_velocity.i;
	push.j = to.j - item->object.translational_velocity.j;
	push.k = to.k - item->object.translational_velocity.k;
	/* (what the map laid there to stay is moved by nothing till a hand takes
	it: the claw has) */
	item->item.flags &= ~FLAG(_item_does_not_accelerate_bit);
	item_accelerate(line->hook.object_index, &push, FALSE);
}

/* (the host) a foe that the player's claw holds: those that are no heavier
than the player come to them, as far as vr_flung.c has it */
static void network_vr_hook_foe(
	struct network_vr_hook_line const *line,
	real_point3d const *chest)
{
	struct object_datum const *object = network_vr_hook_object(&line->hook);
	real share = object ? vr_flung_share(line->hook.object_index) : 0.0f;

	if (share > 0.0f && distance_squared3d(&object->object.bounding_sphere_center, chest) <=
		NETWORK_VR_HOOK_LONGEST * NETWORK_VR_HOOK_LONGEST)
	{
		(void)vr_flung_draws(line->hook.object_index, chest, share);
	}
}

/* the client's player whose biped it is, on the host; or NONE */
static short network_vr_hook_player(
	long biped_index)
{
	struct biped_datum *biped;
	short player_index;

	if (!network_vr_hook_any || game_connection() != _game_connection_network_server)
		return NONE;
	biped = network_vr_hook_biped(biped_index);
	if (!biped || biped->unit.player_index == NONE || distributed_player_is_local(biped->unit.player_index))
		return NONE;
	player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(biped->unit.player_index);
	return player_index >= 0 && player_index < MAXIMUM_TRACKED_PLAYERS ? player_index : NONE;
}

/* a landing off the hook does no harm, and a fall over ground is held under
the speed that the game kills for alone (vr_hook.c does so for its own) */
static void network_vr_hook_soften(
	struct biped_physics *physics)
{
	/* (no harm, nor the second on one's knees) */
	if (physics->landing_velocity > 0.0f)
	{
		struct game_globals_falling_damage const *falling = TAG_BLOCK_GET_ELEMENT(
			&scenario_get_game_globals()->falling_damage, 0, struct game_globals_falling_damage);
		struct biped_datum const *biped = biped_get(physics->biped_index);
		real most = MIN(biped_definition_get(biped->definition_index)->biped.minimum_hard_landing_velocity *
			(1.0f / TICKS_PER_SECOND), falling->runtime_minimum_damage_velocity) * 0.95f;

		if (physics->landing_velocity > most)
		{
			platform_log("vr hook: landed at %.1f m/s, unhurt", physics->landing_velocity / VR_ROPE_SPEED);
			physics->landing_velocity = most;
		}
	}
	/* (the game kills who falls faster than about 31 m/s, before any ground) */
	if (physics->new_velocity.k <= -VR_ROPE_FASTEST)
	{
		struct collision_result collision;
		real_vector3d down;

		set_real_vector3d(&down, 0.0f, 0.0f, -NETWORK_VR_HOOK_GROUND);
		if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
			&physics->new_position, &down, physics->biped_index, &collision) && collision.material_index != NONE)
		{
			physics->new_velocity.k = -VR_ROPE_FASTEST;
		}
	}
}

/* ---------- code */

void network_vr_hook_reset(
	void)
{
	short index, hand;

	csmemset(network_vr_hooks, 0, sizeof(network_vr_hooks));
	for (index = 0; index < MAXIMUM_TRACKED_PLAYERS; index++)
	{
		network_vr_hooks[index].unit_index = NONE;
		for (hand = 0; hand < 2; hand++)
			network_vr_hooks[index].lines[hand].time = network_vr_hooks[index].lines[hand].bitten_time = NONE;
	}
	network_vr_hook_any = FALSE;
	network_vr_hook_sent_time = NONE;
	network_vr_hook_words[0] = network_vr_hook_words[1] = 0;
}

void network_vr_hook_forget(
	short player_index)
{
	short hand;

	for (hand = 0; hand < 2; hand++)
	{
		struct network_vr_hook_line *line = &network_vr_hooks[player_index].lines[hand];

		line->bitten = FALSE;
		line->hook.state = _network_vr_hook_none;
	}
	network_vr_hooks[player_index].soft = 0;
	network_vr_hooks[player_index].unit_index = NONE;
	network_vr_hooks[player_index].falls = 0;
}

boolean network_vr_hook_served(
	boolean vr_rules,
	boolean cooperative)
{
	char const *chosen = config_string("network.vr_hook");

	/* (never but on a VR server) */
	if (!vr_rules)
		return FALSE;
	return !strcmp(chosen, "on") ||
		(!strcmp(chosen, "auto") && cooperative && !halo_server_mode() && config_boolean("vr.hook"));
}

boolean network_vr_hook_rules(
	void)
{
	struct network_game *game = network_game_get_game();

	return game && TEST_FLAG(game->cooperative_flags, _network_game_port_vr_rules_bit) &&
		TEST_FLAG(game->cooperative_flags, _network_game_port_vr_hook_bit);
}

word network_vr_hook_entry_size(
	void)
{
	return (word)sizeof(struct distributed_vr_hook);
}

void network_vr_hook_send(
	long player,
	struct network_vr_hook const hooks[2])
{
	struct distributed_vr_hook_message message;
	short player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player);
	long time = game_time_get();
	short hand, count = 0;
	boolean refused;

	if (player == NONE || player_index >= MAXIMUM_TRACKED_PLAYERS || time == network_vr_hook_sent_time ||
		!game_in_progress() || !network_vr_hook_rules())
	{
		return;
	}
	network_vr_hook_sent_time = time;
	for (hand = 0; hand < 2; hand++)
	{
		/* (in, it is told a few times more: any may be lost) */
		if (hooks[hand].state != _network_vr_hook_none)
			network_vr_hook_words[hand] = NETWORK_VR_HOOK_LAST_WORDS;
		else if (network_vr_hook_words[hand] > 0)
			network_vr_hook_words[hand]--;
		else
			continue;
		if (!network_vr_hook_valid(&hooks[hand]))
			continue;
		if (game_connection() == _game_connection_network_server)
		{
			if (network_vr_hook_take(player_index, hand, time, &hooks[hand], FALSE, &refused))
				network_vr_hook_relay(player_index, hand, NONE);
		}
		else if (game_connection() == _game_connection_network_client)
		{
			network_vr_hook_pack(player_index, hand, &hooks[hand], &message.entries[count++]);
		}
	}
	if (count)
	{
		distributed_send(&message, _distributed_message_vr_hook_up, count,
			(word)(sizeof(message.header) + count * sizeof(message.entries[0])), _distributed_to_host);
	}
}

void network_vr_hook_handle_up(
	long machine_index,
	long game_time,
	void const *entries,
	short count)
{
	short index;

	if (count < 1 || count > 2 || !network_vr_hook_rules() || game_time > game_time_get() + NETWORK_VR_HOOK_AHEAD)
		return;
	for (index = 0; index < count; index++)
	{
		struct distributed_vr_hook entry;
		struct network_vr_hook hook;
		struct network_vr_hook_line *line;
		short hand;
		boolean refused;

		csmemcpy(&entry, (struct distributed_vr_hook const *)entries + index, sizeof(entry));
		if (entry.player_index >= MAXIMUM_TRACKED_PLAYERS || distributed_player_from_byte(entry.player_index) == NONE ||
			!distributed_machine_has_player(machine_index, entry.player_index) || !network_vr_hook_unpack(&entry, &hook))
		{
			continue;
		}
		hand = TEST_FLAG(entry.flags, _distributed_vr_hook_right_hand_bit) ? 1 : 0;
		line = &network_vr_hooks[entry.player_index].lines[hand];
		/* (one a tick, as a player tells them) */
		if (line->time != NONE && line->taken_time == game_time_get())
			continue;
		if (!network_vr_hook_take(entry.player_index, hand, game_time, &hook, TRUE, &refused))
			continue;
		if (refused)
		{
			/* (to its own machine, whose claw lets go: none) */
			struct distributed_vr_hook_message message;
			struct network_vr_hook none;

			csmemset(&none, 0, sizeof(none));
			none.object_index = NONE;
			none.shots = hook.shots;
			network_vr_hook_pack(entry.player_index, hand, &none, &message.entries[0]);
			distributed_send_to_machine(machine_index, &message, _distributed_message_vr_hook_down, 1,
				sizeof(message.header) + sizeof(message.entries[0]));
		}
		/* (one not taken is not shown to hold) */
		if (hook.state != _network_vr_hook_holds || line->bitten)
			network_vr_hook_relay(entry.player_index, hand, machine_index);
	}
}

void network_vr_hook_handle_down(
	long game_time,
	void const *entries,
	short count)
{
	struct distributed_vr_hook entry;
	struct network_vr_hook hook;
	long player;
	short hand;
	boolean refused;

	if (count != 1 || !network_vr_hook_rules())
		return;
	csmemcpy(&entry, entries, sizeof(entry));
	if (entry.player_index >= MAXIMUM_TRACKED_PLAYERS)
		return;
	player = distributed_player_from_byte(entry.player_index);
	if (player == NONE || !network_vr_hook_unpack(&entry, &hook))
		return;
	hand = TEST_FLAG(entry.flags, _distributed_vr_hook_right_hand_bit) ? 1 : 0;
	if (distributed_player_is_local(player))
	{
		if (hook.state == _network_vr_hook_none)
			vr_hook_refused(hand, hook.shots);
		return;
	}
	network_vr_hook_take(entry.player_index, hand, game_time, &hook, FALSE, &refused);
}

struct network_vr_hook const *network_vr_hook_get(
	long player,
	short hand)
{
	short player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player);
	struct network_vr_hook_line const *line;
	long age;

	if (!network_vr_hook_any || player == NONE || player_index >= MAXIMUM_TRACKED_PLAYERS || hand < 0 || hand > 1 ||
		distributed_player_is_local(player))
	{
		return NULL;
	}
	line = &network_vr_hooks[player_index].lines[hand];
	age = game_time_get() - line->taken_time;
	return line->time != NONE && line->hook.state != _network_vr_hook_none &&
		(line->hook.state != _network_vr_hook_holds || line->bitten) && age >= 0 && age <= NETWORK_VR_HOOK_TICKS ?
		&line->hook : NULL;
}

boolean network_vr_hook_place(
	struct network_vr_hook const *hook,
	real_point3d *place)
{
	if (hook->kind < _network_vr_hook_object)
	{
		*place = hook->claw;
		return TRUE;
	}
	if (!network_vr_hook_object(hook))
		return FALSE;
	matrix4x3_transform_point(object_get_node_matrix(hook->object_index, hook->node_index), &hook->claw, place);
	return TRUE;
}

void network_vr_hook_lands_softly(
	long unit_index)
{
	short player_index;

	/* (though no rope was ever thrown) */
	network_vr_hook_any = TRUE;
	player_index = network_vr_hook_player(unit_index);
	if (player_index == NONE)
		return;
	network_vr_hooks[player_index].falls_index = unit_index;
	network_vr_hooks[player_index].falls = NETWORK_VR_HOOK_SOFT_TICKS;
}

long network_vr_hook_held(
	long unit_index,
	short hand)
{
	short player_index = network_vr_hook_player(unit_index);
	struct network_vr_hook const *hook;

	if (player_index == NONE || !network_vr_hook_holding(player_index, hand))
		return NONE;
	hook = &network_vr_hooks[player_index].lines[hand].hook;
	return hook->kind == _network_vr_hook_object || hook->kind == _network_vr_hook_foe ? hook->object_index : NONE;
}

boolean network_vr_hook_flying(
	short player_index,
	long unit_index,
	boolean *hangs)
{
	struct object_datum const *object;
	short hand;

	*hangs = FALSE;
	if (!network_vr_hook_any || player_index < 0 || player_index >= MAXIMUM_TRACKED_PLAYERS)
		return FALSE;
	if (!network_vr_hook_rules())
		return FALSE;
	if (!network_vr_hook_biped(unit_index))
	{
		network_vr_hook_forget(player_index);
		return FALSE;
	}
	object = object_get(unit_index);
	for (hand = 0; hand < 2; hand++)
	{
		struct network_vr_hook_line *line = &network_vr_hooks[player_index].lines[hand];
		real_point3d claw;

		if (!network_vr_hook_holding(player_index, hand) || line->hook.kind == _network_vr_hook_item)
			continue;
		if (!network_vr_hook_place(&line->hook, &claw) || !(distance_squared3d(&claw, &object->object.position) <=
			NETWORK_VR_HOOK_LONGEST * NETWORK_VR_HOOK_LONGEST))
		{
			line->bitten = FALSE;
			continue;
		}
		network_vr_hooks[player_index].unit_index = unit_index;
		network_vr_hooks[player_index].soft = NETWORK_VR_HOOK_SOFT_TICKS;
		/* (a rope holds no one up over its claw) */
		if (object->object.position.z <= claw.z + NETWORK_VR_HOOK_OVER)
			*hangs = TRUE;
	}
	return network_vr_hooks[player_index].soft > 0 && network_vr_hooks[player_index].unit_index == unit_index;
}

void network_vr_hook_biped_prepare(
	struct biped_physics *physics)
{
	short player_index = network_vr_hook_player(physics->biped_index);
	real_point3d chest = physics->position;
	short hand;

	if (player_index == NONE)
		return;
	chest.z += NETWORK_VR_HOOK_CHEST;
	for (hand = 0; hand < 2; hand++)
	{
		struct network_vr_hook_line *line = &network_vr_hooks[player_index].lines[hand];

		if (network_vr_hook_holding(player_index, hand) && line->hook.kind == _network_vr_hook_item)
			network_vr_hook_item(line, &chest);
		else if (network_vr_hook_holding(player_index, hand) && line->hook.kind == _network_vr_hook_foe)
			network_vr_hook_foe(line, &chest);
	}
}

void network_vr_hook_biped_land(
	struct biped_physics *physics)
{
	short player_index = network_vr_hook_player(physics->biped_index);
	boolean lands = !TEST_FLAG(physics->out_flags, _biped_physics_out_airborne_bit);
	boolean softly = FALSE;

	if (player_index == NONE)
		return;
	if (network_vr_hooks[player_index].soft > 0 && network_vr_hooks[player_index].unit_index == physics->biped_index)
	{
		softly = TRUE;
		if (lands)
			network_vr_hooks[player_index].soft--;
	}
	if (network_vr_hooks[player_index].falls > 0 && network_vr_hooks[player_index].falls_index == physics->biped_index)
	{
		softly = TRUE;
		if (lands)
			network_vr_hooks[player_index].falls--;
	}
	if (softly)
		network_vr_hook_soften(physics);
}
