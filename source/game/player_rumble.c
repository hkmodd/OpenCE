/*
PLAYER_RUMBLE.C

symbols in this file:
000A8EA0 0020:
	_rumble_initialize (0000)
000A8EC0 0010:
	_rumble_dispose (0000)
000A8ED0 0020:
	_rumble_initialize_for_new_map (0000)
000A8EF0 0020:
	_rumble_player_set_scripted_values (0000)
000A8F10 0020:
	_rumble_player_set_scale (0000)
000A8F30 0170:
	_rumble_player_impulse (0000)
000A90A0 0030:
	_rumble_player_clear (0000)
000A90D0 0040:
	_rumble_clear_all_now (0000)
000A9110 0030:
	_rumble_player_continuous (0000)
000A9140 0060:
	_rumble_dispose_from_old_map (0000)
000A91A0 01a0:
	_rumble_calculate (0000)
000A9340 0130:
	_rumble_update (0000)
0025CE94 0007:
	??_C@_06OLEBFMCD@rumble?$AA@ (0000)
0025CE9C 0012:
	??_C@_0BC@NEAPFALG@rumble_definition?$AA@ (0000)
0025CEB0 0024:
	??_C@_0CE@KKOMCMLO@c?3?2halo?2SOURCE?2game?2player_rumbl@ (0000)
00453404 0004:
	_rumble_globals (0000)
*/

/* ---------- headers */

#include "game/player_rumble.h"

#include "game/players.h"
#include "input/input.h"
#include "interface/player_ui.h"
#include "math/periodic_functions.h"
#include "memory/data.h"
#include "saved games/game_state.h"
#include "halo_vr.h" /* port: port/linux/game/vr_view.c */

/* ---------- constants */

enum
{
	MAXIMUM_RUMBLE_IMPULSES = 8,
	MAXIMUM_RUMBLE_MOTOR_VALUE = 65535
};

/* ---------- macros */

/* ---------- structures */

struct rumble_player
{
	struct rumble_definition impulses[MAXIMUM_RUMBLE_IMPULSES];
	real impulse_time[MAXIMUM_RUMBLE_IMPULSES];
	real continuous_left;
	real continuous_right;
};

struct rumble_globals
{
	struct rumble_player players[MAXIMUM_LOCAL_PLAYERS];
	real scripted_left_motor;
	real scripted_right_motor;
	real scripted_scale;
};

struct rumble_motor_values
{
	word left;
	word right;
};

/* ---------- prototypes */

/* port: and of the impulses felt in one hand (NONE: every impulse) */
static struct rumble_motor_values rumble_calculate(
	struct rumble_player *player,
	short hand);
static void rumble_hands(
	struct rumble_player *player,
	short gamepad_index,
	struct rumble_motor_values *motors);

/* ---------- globals */

static struct rumble_globals *rumble_globals;
/* port: what the impulses started now are felt in (rumble_set_impulse_hand) */
static short rumble_impulse_hand = _rumble_hand_body;

/* ---------- public code */

void rumble_initialize(
	void)
{
	rumble_globals = (struct rumble_globals *)game_state_malloc(
		"rumble",
		NULL,
		sizeof(*rumble_globals));

	return;
}

void rumble_dispose(
	void)
{
	return;
}

void rumble_initialize_for_new_map(
	void)
{
	csmemset(rumble_globals, 0, sizeof(*rumble_globals));

	return;
}

void rumble_player_set_scripted_values(
	real left_motor,
	real right_motor)
{
	rumble_globals->scripted_left_motor = left_motor;
	rumble_globals->scripted_right_motor = right_motor;

	return;
}

void rumble_player_set_scale(
	real scale)
{
	rumble_globals->scripted_scale = scale;

	return;
}

void rumble_player_impulse(
	short local_player_index,
	struct rumble_definition *rumble_definition,
	real scale,
	real duration_scale)
{
	struct rumble_player *player = &rumble_globals->players[local_player_index];
	struct rumble_definition *impulse = player->impulses;
	real longest = player->impulse_time[0];
	real motor_scale;
	long impulse_index;

	match_assert(
		"c:\\halo\\SOURCE\\game\\player_rumble.c",
		0xa4,
		rumble_definition);

	if (longest < player->impulse_time[1])
	{
		impulse = &player->impulses[1];
		longest = player->impulse_time[1];
	}
	if (longest < player->impulse_time[2])
	{
		impulse = &player->impulses[2];
		longest = player->impulse_time[2];
	}
	if (longest < player->impulse_time[3])
	{
		impulse = &player->impulses[3];
		longest = player->impulse_time[3];
	}
	if (longest < player->impulse_time[4])
	{
		impulse = &player->impulses[4];
		longest = player->impulse_time[4];
	}
	if (longest < player->impulse_time[5])
	{
		impulse = &player->impulses[5];
		longest = player->impulse_time[5];
	}
	if (longest < player->impulse_time[6])
	{
		impulse = &player->impulses[6];
		longest = player->impulse_time[6];
	}
	if (longest < player->impulse_time[7])
		impulse = &player->impulses[7];

	*impulse = *rumble_definition;
	/* port: felt in the body or in a hand (rumble_hands) */
	impulse->hand = (byte)rumble_impulse_hand;

	motor_scale = (1.0f - rumble_definition->scale_floor) * scale +
		rumble_definition->scale_floor;

	impulse->motors[0].scale *= motor_scale;
	impulse->motors[1].scale *= motor_scale;
	impulse->motors[0].duration *= duration_scale;
	impulse->motors[1].duration *= duration_scale;

	impulse_index = impulse - player->impulses;
	player->impulse_time[impulse_index] = 0.0f;

	return;
}

void rumble_player_clear(
	short local_player_index)
{
	csmemset(
		&rumble_globals->players[local_player_index],
		0,
		sizeof(struct rumble_player));

	return;
}

void rumble_clear_all_now(
	void)
{
	long gamepad_index;

	csmemset(rumble_globals, 0, sizeof(*rumble_globals));

	for (gamepad_index = 0;
		gamepad_index < MAXIMUM_LOCAL_PLAYERS;
		gamepad_index++)
	{
		if (input_has_gamepad((short)gamepad_index))
		{
			input_set_gamepad_rumbler_state(
				(short)gamepad_index,
				0,
				0);
		}
	}

	return;
}

void rumble_player_continuous(
	short local_player_index,
	real left_motor,
	real right_motor)
{
	struct rumble_player *player = &rumble_globals->players[local_player_index];

	player->continuous_left = left_motor;
	player->continuous_right = right_motor;

	return;
}

void rumble_dispose_from_old_map(
	void)
{
	short gamepad_index;
	long index;

	for (gamepad_index = 0;
		gamepad_index < MAXIMUM_LOCAL_PLAYERS;
		gamepad_index++)
	{
		input_set_gamepad_rumbler_state(gamepad_index, 0, 0);
	}

	csmemset(rumble_globals, 0, sizeof(*rumble_globals));

	for (index = 0; index < MAXIMUM_LOCAL_PLAYERS; index++)
	{
		if (input_has_gamepad((short)index))
		{
			input_set_gamepad_rumbler_state((short)index, 0, 0);
		}
	}

	return;
}

void rumble_update(
	void)
{
	short local_player_index;
	long impulse_index;

	for (local_player_index = 0;
		local_player_index < MAXIMUM_LOCAL_PLAYERS;
		local_player_index++)
	{
		struct rumble_player *player =
			&rumble_globals->players[local_player_index];
		struct rumble_motor_values motors = rumble_calculate(player, NONE);
		long player_index;

		player_index = local_player_get_player_index(local_player_index);
		if (player_index != NONE)
		{
			long controller_index = player_get(player_index)->local_player_index;

			if (controller_index != NONE)
			{
				if (!player_ui_rumble_disabled(
					player_ui_get_single_player_local_player_from_controller(
						(short)controller_index)))
				{
					/* port: a headset's controllers feel each weapon's shots
					in the hand that holds it */
					rumble_hands(player, (short)controller_index, &motors);
					input_set_gamepad_rumbler_state(
						(short)controller_index,
						motors.left,
						motors.right);
				}
				else
				{
					input_set_gamepad_rumbler_state(
						(short)controller_index,
						0,
						0);
				}
			}
		}
		else
		{
			input_set_gamepad_rumbler_state(local_player_index, 0, 0);
		}

		/* port: moved after rumble_hands, which feels the impulses as this
		tick's motors do: a new one at its full strength */
		for (impulse_index = 0;
			impulse_index < MAXIMUM_RUMBLE_IMPULSES;
			impulse_index++)
		{
			player->impulse_time[impulse_index] += 1.0f / 30.0f;
		}
	}

	return;
}

/* port: weapons.c's, about a shot's own damage effect */
void rumble_set_impulse_hand(
	short hand)
{
	rumble_impulse_hand = hand;

	return;
}

/* port: player_effects.c's, beside the impulse of the same effect */
void rumble_player_kick(
	short local_player_index,
	real translation,
	real rotation,
	real seconds)
{
	if (rumble_impulse_hand != _rumble_hand_body && vr_render_rumble(local_player_index))
	{
		vr_render_kick(rumble_impulse_hand == _rumble_hand_other, translation, rotation, seconds);
	}

	return;
}

/* ---------- private code */

/* port: the motors as a headset's controllers feel them (the left hand's,
the right's: vr_render_rumble_hands), from the body's impulses and each
weapon's shots; left as they are for any other gamepad */
static void rumble_hands(
	struct rumble_player *player,
	short gamepad_index,
	struct rumble_motor_values *motors)
{
	if (vr_render_rumble(gamepad_index))
	{
		real speeds[NUMBER_OF_RUMBLE_HANDS][NUMBER_OF_RUMBLE_MOTORS];
		real hands[NUMBER_OF_RUMBLE_MOTORS];
		short hand;

		for (hand = 0; hand < NUMBER_OF_RUMBLE_HANDS; hand++)
		{
			struct rumble_motor_values values = rumble_calculate(player, hand);

			speeds[hand][0] = values.left / (real)MAXIMUM_RUMBLE_MOTOR_VALUE;
			speeds[hand][1] = values.right / (real)MAXIMUM_RUMBLE_MOTOR_VALUE;
		}
		vr_render_rumble_hands(speeds[_rumble_hand_body], speeds[_rumble_hand_weapon],
			speeds[_rumble_hand_other], hands);
		motors->left = (word)fast_ftol(PIN(hands[0] * (real)MAXIMUM_RUMBLE_MOTOR_VALUE, 0.0f,
			(real)MAXIMUM_RUMBLE_MOTOR_VALUE));
		motors->right = (word)fast_ftol(PIN(hands[1] * (real)MAXIMUM_RUMBLE_MOTOR_VALUE, 0.0f,
			(real)MAXIMUM_RUMBLE_MOTOR_VALUE));
	}

	return;
}

static struct rumble_motor_values rumble_calculate(
	struct rumble_player *player,
	short hand)
{
	struct rumble_motor_values values;
	real motors[NUMBER_OF_RUMBLE_MOTORS];
	real value;
	long impulse_index;
	long motor_index;
	/* port: the continuous and the scripted rumble are the body's */
	boolean body = hand == NONE || hand == _rumble_hand_body;

	motors[0] = body ? player->continuous_left : 0.0f;
	motors[1] = body ? player->continuous_right : 0.0f;

	for (impulse_index = 0;
		impulse_index < MAXIMUM_RUMBLE_IMPULSES;
		impulse_index++)
	{
		real time = player->impulse_time[impulse_index];

		/* port: only those felt in the hand asked for */
		if (hand != NONE && player->impulses[impulse_index].hand != hand)
			continue;

		for (motor_index = 0;
			motor_index < NUMBER_OF_RUMBLE_MOTORS;
			motor_index++)
		{
			struct rumble_motor *motor =
				&player->impulses[impulse_index].motors[motor_index];

			if (motor->duration > time)
			{
				value = PIN(1.0f - time / motor->duration, 0.0f, 1.0f);
				motors[motor_index] +=
					transition_function_evaluate(
						motor->transition_function,
						value) * motor->scale;
			}
		}
	}

	if (body && rumble_globals->scripted_scale != 0.0f)
	{
		motors[0] += rumble_globals->scripted_left_motor *
			rumble_globals->scripted_scale;
		motors[1] += rumble_globals->scripted_right_motor *
			rumble_globals->scripted_scale;
	}

	value = PIN(
		motors[0] * (real)MAXIMUM_RUMBLE_MOTOR_VALUE,
		0.0f,
		(real)MAXIMUM_RUMBLE_MOTOR_VALUE);
	values.left = (word)fast_ftol(value);

	value = PIN(
		motors[1] * (real)MAXIMUM_RUMBLE_MOTOR_VALUE,
		0.0f,
		(real)MAXIMUM_RUMBLE_MOTOR_VALUE);
	values.right = (word)fast_ftol(value);

	return values;
}
