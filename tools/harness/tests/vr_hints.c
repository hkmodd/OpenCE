#include "harness.h"
/* The gestures told to a headset's player who has not found them
(port/linux/game/vr_hints.c): one is told after its moment has lasted, not
at once; made in time it is never told; a break starts the wait again; once
each; never two together, the second after the first has been read. */
#include "vr_hints.h"
#include "under_test.inc"

static struct vr_hints hints;

/* the seconds until a hint is told while these are wanted, and which; -1: none within the limit */
static float until(unsigned int wanted, float limit, int *hint)
{
	int frame;

	for (frame = 1; frame <= (int)(limit * 90.0f); frame++)
	{
		*hint = vr_hints_update(&hints, wanted, 1.0f / 90.0f);
		if (*hint != VR_HINT_NONE)
			return (float)frame / 90.0f;
	}
	return -1.0f;
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	unsigned int draw = 1u << VR_HINT_DRAW, reload = 1u << VR_HINT_RELOAD;
	float after;
	int hint, each;

	memset(&hints, 0, sizeof(hints));
	CASE("patience") {
		for (each = 0; each < VR_HINT_COUNT; each++)
		{
			memset(&hints, 0, sizeof(hints));
			after = until(1u << each, 20.0f, &hint);
			CHECK(hint == each, "each told for its own moment");
			CHECK(after > 3.0f && after < 6.0f, "told after some seconds, not at once");
		}
	} else CASE("break") {
		for (each = 0; each < 5; each++)
		{
			CHECK(until(draw, 3.0f, &hint) < 0.0f, "not told before its time");
			vr_hints_update(&hints, 0, 1.0f / 90.0f);
		}
		CHECK(until(0, 30.0f, &hint) < 0.0f, "not told unasked");
	} else CASE("once") {
		CHECK(until(draw, 20.0f, &hint) > 0.0f, "told");
		CHECK(until(draw, 60.0f, &hint) < 0.0f, "told once in one moment");
		vr_hints_update(&hints, 0, 1.0f);
		CHECK(until(draw, 60.0f, &hint) < 0.0f, "told once");
	} else CASE("apart") {
		CHECK(until(draw | reload, 20.0f, &hint) > 0.0f && hint == VR_HINT_DRAW, "the first told first");
		after = until(draw | reload, 20.0f, &hint);
		CHECK(hint == VR_HINT_RELOAD, "the other told after it");
		CHECK(after > 7.0f && after < 9.0f, "the second once the first has been read");
	} else CASE("remind") {
		vr_hints_remind(&hints, VR_HINT_RELOAD);
		CHECK(until(0, 30.0f, &hint) < 0.0f, "not told unwanted");
		vr_hints_remind(&hints, VR_HINT_RELOAD);
		CHECK(vr_hints_update(&hints, reload, 1.0f / 90.0f) == VR_HINT_RELOAD, "told at once");
		CHECK(until(reload, 60.0f, &hint) < 0.0f, "and once");
		vr_hints_remind(&hints, VR_HINT_RELOAD);
		CHECK(vr_hints_update(&hints, reload, 1.0f / 90.0f) == VR_HINT_RELOAD, "told again");
		vr_hints_remind(&hints, VR_HINT_RELOAD);
		after = until(reload, 20.0f, &hint);
		CHECK(after > 7.0f && after < 9.0f, "but once the one before has been read");
	} else return 2;
	return 0;
}
