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
		CHECK(!after(0.2f), "not at once");
		CHECK(after(0.1f), "still and in line");
		look.turning = 1.0f;
		CHECK(after(1.0f), "it may turn then");
		held(0.55f, 7.0f);
		look.screen = 0;
		CHECK(after(1.0f), "a little off");
		held(0.55f, 11.0f);
		look.screen = 0;
		CHECK(!after(0.2f), "off");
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
		static float const away[2][3] = { { 0.0f, -0.2f, -0.1f }, { 0.05f, -0.15f, -0.18f } };
		static float const lamp[2][3] = { { 0.17f, -0.12f, -0.14f }, { 0.173f, -0.065f, -0.26f } };
		struct vr_scope_tap tap;
		float gone;

		memset(&tap, 0, sizeof(tap));
		CHECK(!vr_scope_tap_update(&tap, away[0], away[1], 0.5f, 1, FRAME), "away");
		CHECK(vr_scope_tap_update(&tap, lamp[0], lamp[1], 0.5f, 1, FRAME), "a tap");
		for (gone = 0.0f; gone < 1.0f; gone += FRAME)
			CHECK(!vr_scope_tap_update(&tap, lamp[0], lamp[1], 0.5f, 1, FRAME), "one alone");
		CHECK(!vr_scope_tap_update(&tap, away[0], away[1], 0.5f, 1, FRAME), "away again");
		CHECK(!vr_scope_tap_update(&tap, lamp[0], lamp[1], 0.5f, 1, FRAME), "a tremble is no second tap");
		for (gone = 0.0f; gone < 0.2f; gone += FRAME)
			vr_scope_tap_update(&tap, away[0], away[1], 0.5f, 1, FRAME);
		CHECK(vr_scope_tap_update(&tap, lamp[0], lamp[1], 0.5f, 1, FRAME), "a second tap");
		for (gone = 0.0f; gone < 0.2f; gone += FRAME)
			vr_scope_tap_update(&tap, away[0], away[1], 0.5f, 1, FRAME);
		CHECK(!vr_scope_tap_update(&tap, lamp[0], lamp[1], 0.5f, 1, FRAME), "too soon after it");
		for (gone = 0.0f; gone < 0.5f; gone += FRAME)
			vr_scope_tap_update(&tap, away[0], away[1], 0.5f, 1, FRAME);
		CHECK(!vr_scope_tap_update(&tap, lamp[0], lamp[1], 2.5f, 1, FRAME), "a punch");
		for (gone = 0.0f; gone < 0.5f; gone += FRAME)
			vr_scope_tap_update(&tap, away[0], away[1], 0.5f, 1, FRAME);
		CHECK(!vr_scope_tap_update(&tap, lamp[0], lamp[1], 0.5f, 0, FRAME), "a hand with something else to do");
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
