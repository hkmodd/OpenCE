#include <math.h>
#include <string.h>
#include "harness.h"
/* A weapon held to the eye (port/linux/game/vr_scope.c, whole). */
#include "under_test.inc"
static struct { int stereo, scope; } vr_view;
#include "order.inc"

#define FRAME (1.0f / 90.0f)
static struct vr_scope scope;
static struct vr_scope_look look;

/* the weapon's picture this far ahead of the right eye (metres), the barrel
turned this much off that eye's line (degrees), and more off the other's */
static void held(float away, float off)
{
	memset(&look, 0, sizeof(look));
	look.screen = 1;
	look.eyes[0][0] = -0.036f;
	look.eyes[1][0] = 0.036f;
	look.gaze[2] = -1.0f;
	look.middle[0] = 0.036f;
	look.middle[2] = -away;
	look.along[0] = -(float)sin(off * 0.0174533f);
	look.along[2] = -(float)cos(off * 0.0174533f);
}

static int after(float seconds)
{
	float gone;

	for (gone = 0.0f; gone < seconds; gone += FRAME)
		vr_scope_look_update(&scope, &look, 0, FRAME);
	return scope.in;
}

/* all that is told of a finger held so for this long (one frame at least) */
static struct vr_scope_tap tap;
static int told(struct vr_scope_finger const *finger, float seconds)
{
	int all = 0;
	float gone;

	for (gone = 0.0f; !gone || gone < seconds; gone += FRAME)
		all |= vr_scope_tap_update(&tap, finger, FRAME);
	return all;
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";

	CASE("poses") {
		/* the design's table: the poses that are not aiming, then those that are */
		static float const rest[][2] = { { 0.49f, 13.0f }, { 0.29f, 21.0f }, { 0.44f, 26.0f }, { 0.45f, 1.0f } };
		static float const aimed[] = { 0.28f, 0.20f, 0.15f };
		int index;

		for (index = 0; index < 4; index++)
		{
			held(rest[index][0], rest[index][1]);
			CHECK(!after(1.0f), "pose %d is no aim", index);
		}
		for (index = 0; index < 3; index++)
		{
			memset(&scope, 0, sizeof(scope));
			held(aimed[index], 0.0f);
			CHECK(!after(0.05f), "not at once");
			CHECK(after(0.1f), "aimed at %.2f m", aimed[index]);
		}
		/* the left eye's as well */
		memset(&scope, 0, sizeof(scope));
		look.middle[0] = -0.036f;
		CHECK(after(0.2f), "either eye");
		/* let go: further, and not for a blink */
		held(0.33f, 0.0f);
		CHECK(after(1.0f), "it stays on a little further");
		held(0.40f, 0.0f);
		CHECK(after(0.1f), "it is not let go in a blink");
		CHECK(!after(0.1f), "it is let go");
		/* the head looks elsewhere */
		held(0.2f, 0.0f);
		look.gaze[0] = 0.5f;
		look.gaze[2] = -0.866f;
		CHECK(!after(1.0f), "it is not looked at");
	}
	CASE("close") {
		/* a screen 12 cm from the eye, which moves 5 cm off its axis as the
		weapon kicks: 25 degrees, and it is still at it */
		held(0.12f, 0.0f);
		CHECK(after(0.2f), "aimed");
		look.middle[0] += 0.05f;
		CHECK(after(1.0f), "a few centimetres are nothing, so near");
		look.middle[0] += 0.04f;
		CHECK(!after(0.3f), "nine are");
	}
	CASE("barred") {
		held(0.2f, 0.0f);
		CHECK(after(0.2f), "aimed");
		CHECK(!vr_scope_look_update(&scope, &look, 1, FRAME), "a strike ends it at once");
		CHECK(!after(0.05f), "and it begins anew");
		CHECK(after(0.1f), "it is back");
	}
	CASE("sight") {
		held(0.55f, 0.0f);
		look.screen = 0;
		look.turning = 1.0f;
		CHECK(!after(1.0f), "a hand that turns is no aim");
		look.turning = 0.1f;
		CHECK(!after(0.1f), "not at once");
		CHECK(after(0.2f), "still and in line");
		look.turning = 1.0f;
		CHECK(after(1.0f), "it may turn then");
		held(0.55f, 7.0f);
		look.screen = 0;
		CHECK(after(1.0f), "a little off");
		held(0.55f, 11.0f);
		look.screen = 0;
		CHECK(!after(0.3f), "off");
		held(0.55f, 7.0f);
		look.screen = 0;
		CHECK(!after(1.0f), "not near enough in line");
	}
	CASE("level") {
		CHECK(vr_scope_level(&scope, -1, 0, 2, FRAME) == -1, "no zoom");
		CHECK(vr_scope_level(&scope, 1, 1, 2, FRAME) == 1, "the button's own");
		scope.in = 1;
		CHECK(vr_scope_level(&scope, 1, 0, 2, FRAME) == 1, "the button's stays");
		CHECK(vr_scope_level(&scope, -1, 1, 2, FRAME) == 0, "round, never out");
		CHECK(vr_scope_level(&scope, 1, 1, 2, FRAME) == 1, "the next");
		scope.in = 0;
		CHECK(vr_scope_level(&scope, 1, 0, 2, FRAME) == -1, "the eye gone: out");
		CHECK(vr_scope_level(&scope, -1, 0, 2, FRAME) == -1, "and out it is");
		CHECK(vr_scope_level(&scope, 0, 1, 2, FRAME) == 0, "the button's again");
		scope.in = 1;
		vr_scope_level(&scope, -1, 0, 2, FRAME);
		scope.in = 0;
		vr_scope_level(&scope, 1, 0, 2, FRAME);
		scope.in = 1;
		CHECK(vr_scope_level(&scope, -1, 0, 2, FRAME) == 1, "the level it had");
		scope.in = 0;
		vr_scope_level(&scope, 1, 0, 2, FRAME);
		scope.in = 1;
		CHECK(vr_scope_level(&scope, -1, 0, 1, FRAME) == 0, "a weapon with one level");
		scope.in = 0;
		vr_scope_level(&scope, 0, 0, 1, FRAME);
		scope.in = 1;
		CHECK(vr_scope_level(&scope, -1, 0, 0, FRAME) == -1, "a weapon with none");
	}
	CASE("hit") {
		float gone;

		scope.in = 1;
		scope.kept = 1;
		CHECK(vr_scope_level(&scope, -1, 0, 2, FRAME) == 1, "zoomed");
		for (gone = 0.0f; gone < 0.45f; gone += FRAME)
			CHECK(vr_scope_level(&scope, -1, 0, 2, FRAME) == -1, "a hit puts it out (%.2f s)", gone);
		for (gone = 0.0f; gone < 0.1f; gone += FRAME)
			vr_scope_level(&scope, scope.dark > 0.0f ? -1 : 1, 0, 2, FRAME);
		CHECK(scope.dark == 0.0f, "for half a second");
		CHECK(vr_scope_level(&scope, -1, 0, 2, FRAME) == -1, "the next hit too");
		CHECK(vr_scope_level(&scope, 0, 1, 2, FRAME) == 0 && scope.dark == 0.0f, "the button brings it back");
	}
	CASE("tap") {
		/* a stretched finger on the lamp */
		struct vr_scope_finger away = { { 0.05f, -0.15f, 0.05f }, { 0.05f, -0.12f, -0.09f }, 0.5f, 1, 0, 1, 0 };
		struct vr_scope_finger lamp = { { 0.17f, -0.12f, -0.14f }, { 0.173f, -0.065f, -0.26f }, 0.5f, 1, 0, 1, 0 };
		struct vr_scope_finger finger;

		CHECK(!told(&away, 1.0f), "away");
		CHECK(told(&lamp, 0.0f) == (VR_SCOPE_CAME | VR_SCOPE_PRESSED), "it comes and it presses");
		CHECK(!told(&lamp, 1.0f), "once");
		told(&away, 0.0f);
		CHECK(!(told(&lamp, 0.0f) & VR_SCOPE_PRESSED), "a tremble is no second tap");
		told(&away, 0.2f);
		CHECK(told(&lamp, 0.0f) & VR_SCOPE_PRESSED, "a second tap");
		told(&away, 0.2f);
		CHECK(!(told(&lamp, 0.0f) & VR_SCOPE_PRESSED), "too soon after it");
		told(&away, 0.5f);
		finger = lamp;
		finger.speed = 2.5f;
		CHECK(!(told(&finger, 0.0f) & VR_SCOPE_PRESSED), "a punch");
		told(&away, 0.5f);
		finger.speed = 0.01f;
		CHECK(!(told(&finger, 0.0f) & VR_SCOPE_PRESSED), "a hand that only drifts there");
		told(&away, 0.5f);
		finger = lamp;
		finger.points = 0;
		CHECK(!(told(&finger, 0.0f) & VR_SCOPE_PRESSED), "a finger that rests on its trigger");
		told(&away, 0.5f);
		finger = lamp;
		finger.able = 0;
		CHECK(!told(&finger, 0.0f), "a hand with something else to do");
	}
	CASE("trigger") {
		/* the presses a player made (package 42, 2026-12-29), the finger on
		the trigger, as it began, in the scope's place: the third and the
		fourth with no eye at it */
		static float const played[5][2][3] = {
			{ { 0.09f, -0.04f, -0.33f }, { 0.23f, -0.03f, -0.32f } },
			{ { 0.11f, -0.07f, -0.30f }, { 0.25f, -0.05f, -0.29f } },
			{ { 0.12f, -0.09f, -0.30f }, { 0.25f, -0.03f, -0.31f } },
			{ { 0.10f, -0.10f, -0.30f }, { 0.22f, -0.03f, -0.31f } },
			{ { 0.10f, -0.06f, -0.32f }, { 0.23f, -0.03f, -0.30f } },
		};
		struct vr_scope_finger away = { { -0.2f, -0.3f, -0.1f }, { -0.2f, -0.3f, -0.24f }, 0.0f, 0, 0, 1, 0 };
		struct vr_scope_finger finger = away;
		int press;

		for (press = 0; press < 5; press++)
		{
			told(&away, 0.6f);
			memcpy(finger.palm, played[press][0], sizeof(finger.palm));
			memcpy(finger.tip, played[press][1], sizeof(finger.tip));
			finger.trigger = 0;
			CHECK(told(&finger, 0.0f) == VR_SCOPE_CAME, "press %d: the hand is there, and no more", press);
			CHECK(!told(&finger, 0.3f), "press %d: the lamp waits", press);
			finger.trigger = 1;
			CHECK(told(&finger, 0.0f) == VR_SCOPE_PRESSED, "press %d", press);
			CHECK(!told(&finger, 1.0f), "press %d: once", press);
		}
		/* a hand 3 cm short of it is at it; one 10 cm short is not */
		told(&away, 0.6f);
		finger.trigger = 0;
		finger.palm[0] = -0.11f;
		finger.tip[0] = 0.03f;
		finger.palm[1] = finger.tip[1] = -0.06f;
		finger.palm[2] = finger.tip[2] = -0.28f;
		CHECK(told(&finger, 0.0f) == VR_SCOPE_CAME, "3 cm short");
		told(&away, 0.6f);
		finger.palm[0] -= 0.07f;
		finger.tip[0] -= 0.07f;
		CHECK(!told(&finger, 0.0f), "10 cm short");
		finger.palm[0] += 0.1f;
		finger.tip[0] += 0.1f;
		/* one held as the hand comes is another's (a grenade's, a shot's) */
		told(&away, 0.6f);
		away.trigger = 1;
		told(&away, 0.1f);
		CHECK(!(told(&finger, 0.5f) & VR_SCOPE_PRESSED), "a trigger pulled elsewhere");
		away.trigger = 0;
		told(&away, 0.5f);
		finger.able = 0;
		finger.trigger = 0;
		told(&finger, 0.1f);
		finger.trigger = 1;
		CHECK(!told(&finger, 0.1f), "a hand with something else to do");
		/* the hand on the fore-end, the eye at the scope; and with no eye there */
		told(&away, 0.5f);
		away.holds = 1;
		away.able = 0;
		away.trigger = 1;
		CHECK(told(&away, 0.0f) == VR_SCOPE_PRESSED, "the fore-end's trigger");
		away.trigger = 0;
		told(&away, 0.5f);
		away.holds = 0;
		away.trigger = 1;
		CHECK(!told(&away, 0.0f), "and none with the eye away");
	}
	CASE("night") {
		struct vr_scope_night night;
		int on = 0, presses = 0, frame;

		memset(&night, 0, sizeof(night));
		/* pressed before the eye is there: lit at once, on once it zooms */
		CHECK(!vr_scope_night_update(&night, 1, on, 0, FRAME), "not zoomed");
		CHECK(vr_scope_night_lamp(&night, on), "the lamp is lit at once");
		for (frame = 0; frame < 90; frame++)
			CHECK(!vr_scope_night_update(&night, 0, on, 0, FRAME), "not zoomed yet");
		for (frame = 0; frame < 90; frame++)
		{
			CHECK(vr_scope_night_lamp(&night, on), "the lamp stays lit (frame %d)", frame);
			if (vr_scope_night_update(&night, 0, on, 1, FRAME))
			{
				CHECK(frame > 10, "the game has zoomed by then (frame %d)", frame);
				presses++;
			}
			/* (the game is three ticks late) */
			if (presses && frame > 30)
				on = 1;
		}
		CHECK(presses == 1, "one press, not %d", presses);
		/* off, and a second thought before the game heard the first */
		CHECK(vr_scope_night_update(&night, 1, on, 1, FRAME), "off at once");
		CHECK(!vr_scope_night_lamp(&night, on), "dark at once");
		CHECK(!vr_scope_night_update(&night, 1, on, 1, FRAME), "on again: the first is not there yet");
		CHECK(vr_scope_night_lamp(&night, on), "lit");
		on = 0;
		CHECK(vr_scope_night_update(&night, 0, on, 1, FRAME), "the first is there, now the second");
		/* asked twice before the zoom: as it was */
		memset(&night, 0, sizeof(night));
		vr_scope_night_update(&night, 1, 0, 0, FRAME);
		vr_scope_night_update(&night, 1, 0, 0, FRAME);
		for (frame = 0; frame < 90; frame++)
			CHECK(!vr_scope_night_update(&night, 0, 0, 1, FRAME), "nothing is asked");
	}
	CASE("picture") {
		float size[2], corner, before[2] = { 0.0f, 0.0f };
		int step;

		for (step = 0; step <= 10; step++)
		{
			vr_scope_picture((float)step / 10.0f, size, &corner);
			CHECK(size[0] > before[0] && size[1] > before[1], "it opens (%d)", step);
			CHECK(corner * 2.0f <= size[1], "its corners are within it (%d)", step);
			memcpy(before, size, sizeof(before));
		}
		vr_scope_picture(0.0f, size, &corner);
		CHECK(size[0] < 11.6f && size[1] < 4.3f, "shut, it is on the plate's glass");
	}
	CASE("order") {
		/* the scope's window first, each window once, and the two agree */
		short place, seen = 0;

		vr_view.stereo = vr_view.scope = 1;
		CHECK(vr_render_window_at(0) == 2, "the scope is first");
		for (place = 0; place < 5; place++)
		{
			seen |= (short)(1 << vr_render_window_at(place));
			CHECK(vr_render_window_place(vr_render_window_at(place)) == place, "place %d", place);
		}
		CHECK(seen == 31, "every window");
		vr_view.scope = 0;
		for (place = 0; place < 5; place++)
			CHECK(vr_render_window_at(place) == place && vr_render_window_place(place) == place, "as they are");
	}
	return 0;
}
