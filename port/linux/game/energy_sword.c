/*
ENERGY_SWORD.C

The Elites' energy sword as a weapon a headset's player may have.

The game's sword is a weapon that no one but an Elite can hold: a player's body
has no way to hold what it is labelled ("fb"), it has no first-person model, no
trigger and no magazine, and let go it blows up. By the VR rules, or in a
headset's own game, with vr.energy_sword:

- One let go stays where it fell, as any weapon.
- A player's body holds it as it holds a needler ("hp"), so that it is a weapon
  of the inventory like the others: at the shoulder, in either hand, dropped,
  thrown, kept by a checkpoint. Every machine of the game holds it so, by the
  host's rules, whoever has it: none is left with a body it cannot pose.
- Only a headset's player takes one: the others have no hands to hold it by.
- Its blade is out while a hand has it, and goes in when none does, or as its
  player has it (vr_sword.c; the others' by their poses). The model
  has the blades on a node of their own, on the handle's: that node is made
  small, and the light and the glow go with it. An Elite's is out from the
  start.

What the hand does with it is vr_sword.c's.
*/

#include "cseries.h"
#include "energy_sword.h"
#include "halo_vr.h"
#include "network_vr.h"
#include "network_vr_body.h"
#include "network_distributed.h"
#include "game/game.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "models/model_definitions.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "objects/objects.h"
#include "units/units.h"

int config_boolean(char const *name);

/* ---------- constants */

#define ENERGY_SWORD_LABEL "fb"
#define ENERGY_SWORD_HELD_AS "hp"
/* the swords whose blade moves of late, and the nodes of one (retail's: 2) */
#define ENERGY_SWORDS 16
#define ENERGY_SWORD_NODES 4
/* a blade that is in: too small to see */
#define ENERGY_SWORD_GONE 0.001f
/* as it comes out its light is brighter for this long (seconds) */
#define ENERGY_SWORD_FLASH 0.45f

/* ---------- structures */

struct energy_sword
{
	/* (NONE: none) */
	long weapon_index;
	boolean out;
	/* when it began to come out or to go in (ticks), and from how far */
	real since, from;
	/* the frame its nodes are of */
	long frame;
	short node_count;
	real_matrix4x3 nodes[ENERGY_SWORD_NODES];
};

/* ---------- globals */

static struct energy_sword energy_swords[ENERGY_SWORDS];
static short energy_sword_count;

/* ---------- code */

/* the game's rules let it: a headset's own game, or the host's word (the
host's own setting; a client's is not asked) */
static boolean energy_sword_rules(
	void)
{
	struct network_game *game = network_game_get_game();

	if (game_connection() == _game_connection_local || game_connection() == _game_connection_film_playback ||
		network_game_is_splitscreen_local())
	{
		return vr_active() && config_boolean("vr.energy_sword");
	}
	return game && TEST_FLAG(game->cooperative_flags, _network_game_port_vr_rules_bit) &&
		(network_game_distributed_client() || config_boolean("vr.energy_sword"));
}

boolean energy_sword_is(
	long weapon_index)
{
	struct object_datum *object = object_try_and_get(weapon_index);
	struct weapon_definition *definition;

	if (!object || object->object.type != _object_type_weapon)
		return FALSE;
	definition = weapon_definition_get(object->definition_index);
	return TEST_FLAG(definition->weapon.flags, _weapon_detonates_when_dropped_bit) &&
		!definition->weapon.triggers.count && !definition->weapon.magazines.count &&
		definition->weapon.interface_definition.first_person_model.index == NONE &&
		definition->weapon.interface_definition.first_person_animations.index == NONE &&
		definition->weapon.melee_attack_damage.index != NONE &&
		!_stricmp(definition->weapon.label, ENERGY_SWORD_LABEL);
}

boolean energy_sword_stays(
	long weapon_index)
{
	return energy_sword_is(weapon_index) && energy_sword_rules();
}

char const *energy_sword_label(
	long unit_index,
	char const *weapon_label)
{
	struct unit_datum const *unit = unit_try_and_get(unit_index);

	return weapon_label && !_stricmp(weapon_label, ENERGY_SWORD_LABEL) && unit && unit->unit.player_index != NONE &&
		energy_sword_rules() ? ENERGY_SWORD_HELD_AS : NULL;
}

boolean energy_sword_refused(
	long unit_index,
	long weapon_index)
{
	struct unit_datum const *unit = unit_try_and_get(unit_index);

	if (!unit || !energy_sword_is(weapon_index))
		return FALSE;
	return distributed_player_is_local(unit->unit.player_index) ? !vr_active() :
		!network_vr_pose_get(unit->unit.player_index);
}

/* now, in ticks */
static real energy_sword_time(
	void)
{
	return (real)game_time_get() + game_time_get_tick_fraction();
}

static real energy_sword_out_at(
	struct energy_sword const *sword,
	real time)
{
	real way = (time - sword->since) / TICKS_PER_SECOND / (sword->out ? ENERGY_SWORD_OUT : -ENERGY_SWORD_IN);

	/* (a clock set back by a checkpoint: it is where it was going) */
	if (time < sword->since)
		return sword->out ? 1.0f : 0.0f;
	return PIN(sword->from + way, 0.0f, 1.0f);
}

/* the sword's own record, as this frame has it */
static struct energy_sword *energy_sword_get(
	long weapon_index)
{
	struct weapon_datum const *weapon = weapon_get(weapon_index);
	boolean out = weapon->object.parent_object_index != NONE && !network_vr_body_hides(weapon_index) &&
		!network_vr_sword_dark(weapon_index);
	real time = energy_sword_time();
	struct energy_sword *sword;
	short index;

	for (index = 0; index < energy_sword_count && energy_swords[index].weapon_index != weapon_index; index++)
	{
	}
	if (index == energy_sword_count)
	{
		/* (as it is, seen first: an Elite's is out, one on the ground is
		in; in the place of one that is gone, else of the first) */
		for (index = 0; index < energy_sword_count && object_try_and_get(energy_swords[index].weapon_index); index++)
		{
		}
		if (index == energy_sword_count)
		{
			if (energy_sword_count < ENERGY_SWORDS)
				energy_sword_count++;
			else
				index = 0;
		}
		sword = &energy_swords[index];
		sword->weapon_index = weapon_index;
		sword->out = out;
		sword->since = time;
		sword->from = out ? 1.0f : 0.0f;
		sword->frame = NONE;
		return sword;
	}
	sword = &energy_swords[index];
	if (sword->out != out)
	{
		sword->from = energy_sword_out_at(sword, time);
		sword->since = time;
		sword->out = out;
	}
	return sword;
}

real energy_sword_blade(
	long weapon_index)
{
	/* (without the rules an Elite's is out, and there is no other) */
	if (!energy_sword_stays(weapon_index))
		return 1.0f;
	return energy_sword_out_at(energy_sword_get(weapon_index), energy_sword_time());
}

real energy_sword_light(
	long weapon_index)
{
	struct energy_sword const *sword;
	real since;

	if (!energy_sword_stays(weapon_index))
		return 1.0f;
	sword = energy_sword_get(weapon_index);
	since = (energy_sword_time() - sword->since) / TICKS_PER_SECOND / ENERGY_SWORD_FLASH;
	return energy_sword_out_at(sword, energy_sword_time()) *
		(sword->out && sword->from < 1.0f && since >= 0.0f && since < 1.0f ? 1.0f + 1.5f * (1.0f - since) : 1.0f);
}

real_matrix4x3 *energy_sword_node_matrices(
	long object_index,
	real_matrix4x3 *nodes,
	long frame)
{
	struct object_datum *object = object_try_and_get(object_index);
	struct energy_sword *sword;
	real blade;
	long count;
	short index;

	if (!object || object->object.type != _object_type_weapon || !energy_sword_stays(object_index))
		return nodes;
	count = object->object.node_matrices.size / (long)sizeof(real_matrix4x3);
	if (count < 2 || count > ENERGY_SWORD_NODES)
		return nodes;
	sword = energy_sword_get(object_index);
	if (sword->frame == frame)
		return sword->node_count ? sword->nodes : nodes;
	blade = energy_sword_out_at(sword, energy_sword_time());
	sword->frame = frame;
	sword->node_count = blade < 1.0f ? (short)count : 0;
	if (!sword->node_count)
		return nodes;
	csmemcpy(sword->nodes, nodes ? nodes :
		(real_matrix4x3 *)object_header_block_get(object_index, &object->object.node_matrices),
		count * sizeof(real_matrix4x3));
	for (index = 1; index < count; index++)
		sword->nodes[index].scale *= MAX(blade, ENERGY_SWORD_GONE);
	return sword->nodes;
}
