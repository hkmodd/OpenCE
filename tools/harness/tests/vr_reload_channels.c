/* The channel that a step of a reload by hand is given (sound_manager.c's own
sound_find_channel and what it asks), beside the earlier steps of the same
weapon. The class is the game's for a reload: four of a sound, one of them
from one object, none cut short in its first half second. */
#include "harness.h"
#include "types.inc"
enum { CHANNELS = 8, SOUNDS = 16, WEAPON = 77, OTHER_WEAPON = 78 };
static struct sound_manager_globals sound_manager_globals;
static struct sound_definition test_definition;
static struct sound_class_definition reload = { 4, 1, 500 };
static struct sound_datum sounds[SOUNDS];
static struct sound_channel_datum channels[CHANNELS];
static boolean pieces[SOUNDS];
static int made;
#define sound_get(index) (&sounds[index])
#define channel_get(index) (&channels[index])
#define sound_definition_get(index) ((void)(index), &test_definition)
#define sound_class_get(index) ((void)(index), &reload)
#define sound_valid_for_channel(...) TRUE
#define source_distance_squared(...) 1.0f
#define vr_reload_sound_piece(index) pieces[index]
#undef match_assert
#define match_assert(file, line, holds) CHECK(holds, "the game's own assertion, line %d", (int)(line))
static short sound_find_best_channel(long index)
{
	short channel;
	(void)index;
	for (channel = 0; channel < CHANNELS && channels[channel].sound_index != NONE; channel++)
		;
	return channel < CHANNELS ? channel : NONE;
}
static short sound_find_like_channel(long sound_index, short const *channel_indices, short channel_count);
#include "under_test.inc"

/* a sound of a weapon begins now: its channel (NONE: it is not heard) */
static short begin(long weapon, boolean piece)
{
	long index = made++;
	short channel;

	CHECK(index < SOUNDS, "a sound");
	sounds[index].type = _sound_impulse;
	sounds[index].source_identifier = weapon;
	sounds[index].playing_channel_index = NONE;
	sounds[index].start_time = sound_manager_globals.render_time;
	pieces[index] = piece;
	channel = sound_find_channel(index);
	if (channel != NONE)
	{
		channels[channel].sound_index = index;
		sounds[index].playing_channel_index = channel;
	}
	/* (vr_reload_sound_take: it has begun) */
	pieces[index] = FALSE;
	return channel;
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	short index;

	sound_manager_globals.channel_count = CHANNELS;
	sound_manager_globals.render_time = 1000;
	for (index = 0; index < CHANNELS; index++)
		channels[index].sound_index = NONE;
	/* the magazine set, and struck home 40 ms later */
	CASE("steps") {
		CHECK(begin(WEAPON, TRUE) == 0, "the first");
		sound_manager_globals.render_time += 40;
		CHECK(begin(WEAPON, TRUE) == 1, "the second beside it");
		sound_manager_globals.render_time += 120;
		CHECK(begin(WEAPON, TRUE) == 2, "and the third");
	}
	/* the game's own sound of the weapon is as it was */
	CASE("game") {
		CHECK(begin(WEAPON, FALSE) == 0, "heard");
		sound_manager_globals.render_time += 40;
		CHECK(begin(WEAPON, FALSE) == NONE, "not again so soon");
		CHECK(begin(OTHER_WEAPON, FALSE) == 1, "another weapon's");
		sound_manager_globals.render_time += 500;
		CHECK(begin(WEAPON, FALSE) == 0, "in the place of the first");
	}
	/* ... after steps by hand too, of which more than one may be on */
	CASE("many") {
		begin(WEAPON, TRUE); begin(WEAPON, TRUE); begin(WEAPON, TRUE);
		CHECK(begin(WEAPON, FALSE) == NONE, "none beside them");
		sound_manager_globals.render_time += 500;
		CHECK(begin(WEAPON, FALSE) == 0, "in the place of one");
		CHECK(begin(WEAPON, TRUE) == 3, "a fourth of the sound");
		CHECK(begin(WEAPON, TRUE) == 1, "a fifth in the place of an old one");
	}
	return 0;
}
