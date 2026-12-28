/*
VR_HUM.C

The game's rumble is its shots' and its blows': a plasma pistol held charged
lies dead in the hand. The states a weapon's own tag times are felt here,
made each tick from the weapon as it is, with nothing kept: a charge that
climbs, one that is held and trembles, a barrel that runs hot, and the
plasma let off when it has overheated, dying away as it cools.
*/

#include "cseries.h"
#include "math/real_math.h"
#include "vr_hum.h"
#include "game/game.h"
#include "items/weapon_datum_flags.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"

/* a charge as it begins and as it is full, on the light motor */
#define VR_HUM_CHARGE_FROM 0.08f
#define VR_HUM_CHARGE_TO 0.35f
/* one held trembles, this many ticks deep and as many light: in strength and
not in pitch alone, which not every controller has */
#define VR_HUM_HELD_DEEP 0.3f
#define VR_HUM_HELD_LIGHT 0.25f
#define VR_HUM_HELD_TICKS 2
/* vented: at the heat it overheated at, a hiss of alternate ticks */
#define VR_HUM_VENT 0.4f
#define VR_HUM_VENT_LOW 0.6f
/* a barrel hotter than this much of what overheats it, and at its hottest */
#define VR_HUM_HOT_FROM 0.5f
#define VR_HUM_HOT 0.15f

void vr_weapon_hum(
	long weapon_index,
	real motors[2])
{
	struct weapon_datum *weapon = weapon_index == NONE ? NULL : weapon_try_and_get(weapon_index);
	struct weapon_definition *definition;
	struct weapon_trigger *trigger;
	struct weapon_trigger_definition *trigger_definition;
	real heat;

	motors[0] = motors[1] = 0.0f;
	if (!weapon)
		return;
	definition = weapon_definition_get(weapon->definition_index);
	heat = definition->weapon.heat_overheated_threshold > 0.0f ?
		PIN(weapon->weapon.heat / definition->weapon.heat_overheated_threshold, 0.0f, 1.0f) : 0.0f;
	if (TEST_FLAG(weapon->weapon.flags, _weapon_overheated_bit))
	{
		motors[1] = VR_HUM_VENT * heat * (game_time_get() & 1 ? VR_HUM_VENT_LOW : 1.0f);
		return;
	}
	if (heat > VR_HUM_HOT_FROM)
		motors[1] = VR_HUM_HOT * (heat - VR_HUM_HOT_FROM) / (1.0f - VR_HUM_HOT_FROM);
	if (definition->weapon.triggers.count < 1)
		return;
	trigger = &weapon->weapon.triggers[0];
	trigger_definition = TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 0, struct weapon_trigger_definition);
	if (trigger->state == _trigger_charging && trigger_definition->charging_time > 0.0f)
	{
		real charged = 1.0f - trigger->state_timer / (trigger_definition->charging_time * TICKS_PER_SECOND);

		motors[1] = VR_HUM_CHARGE_FROM + (VR_HUM_CHARGE_TO - VR_HUM_CHARGE_FROM) * PIN(charged, 0.0f, 1.0f);
	}
	else if (trigger->state == _trigger_charged)
	{
		boolean deep = (game_time_get() / VR_HUM_HELD_TICKS & 1) != 0;

		motors[0] = deep ? VR_HUM_HELD_DEEP : 0.0f;
		motors[1] = deep ? VR_HUM_CHARGE_TO : VR_HUM_HELD_LIGHT;
	}
}
