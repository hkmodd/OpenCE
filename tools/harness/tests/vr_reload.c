#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "harness.h"
/* The true reload (port/linux/game/vr_reload.c, whole): the steps found in an
animation, and the hand's way through them. The weapon is the assault rifle's
in short: a handle pulled back, a magazine out, set short of its place and
struck home, the handle sent forward; a round goes with the magazine, a slide
moves by itself. Places are metres from the gun, a world unit a metre. */
#define MAXIMUM_NODES_PER_ANIMATION 64
typedef union { real n[3]; struct { real x, y, z; }; } test_point3d;
typedef union { real n[3]; struct { real i, j, k; }; } test_vector3d;
#define real_point3d test_point3d
#define real_vector3d test_vector3d
typedef struct { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
#include "under_test.inc"

enum { ROOT, GUN, HANDLE, MAGAZINE, ROUND, SLIDE, NODES };
static short const parents[NODES] = { NONE, ROOT, GUN, GUN, GUN, GUN };
#define FRAMES 100
static boolean far_hand, lid, falls;

static float ramp(short frame, short from, short to) { return frame <= from ? 0.0f : frame >= to ? 1.0f : (float)(frame - from) / (to - from); }
static void node(real_matrix4x3 *matrix, float x, float y, float z, float degrees)
{
	float a = degrees / 57.2957795f;

	memset(matrix, 0, sizeof(*matrix));
	matrix->scale = 1.0f;
	matrix->forward.i = cosf(a); matrix->forward.j = sinf(a);
	matrix->left.i = -sinf(a); matrix->left.j = cosf(a);
	matrix->up.k = 1.0f;
	/* (the gun is away from the world's origin, and turned) */
	matrix->position.x = 5.0f + x; matrix->position.y = 2.0f + y; matrix->position.z = 1.0f + z;
}
static real_point3d at(float x, float y, float z) { real_point3d p; p.x = x; p.y = y; p.z = z; return p; }

/* handle back over 8-13, home over 68-72; the magazine out from 29, farthest
at 38, set 0.13 short at 48, struck home over 52-56; the slide over 80-83 */
static boolean frame_get(void *data, short frame, real_matrix4x3 *m, real_point3d *palm)
{
	float back = ramp(frame, 8, 13) - ramp(frame, 68, 72);
	float drop = 0.48f * ramp(frame, 29, 38) - 0.35f * ramp(frame, 38, 48) - 0.13f * ramp(frame, 52, 56);
	(void)data;
	node(&m[ROOT], 0, 0, 0, 0);
	node(&m[GUN], 0, 0, 0, 0);
	if (lid) node(&m[HANDLE], 0.04f, 0.0f, 0.18f, 90.0f * back);
	else node(&m[HANDLE], 0.04f - 0.09f * back, 0.0f, 0.18f, 0);
	node(&m[MAGAZINE], -0.16f, 0.0f, -0.03f - drop, 0);
	node(&m[ROUND], -0.16f, 0.0f, 0.02f - drop, 0);
	node(&m[SLIDE], 0.05f * ramp(frame, 80, 83), 0.0f, 0.02f, 0);
	if (frame <= 20) *palm = at(5.07f - 0.09f * back, 2.07f, 1.21f);
	else if (frame <= 58) *palm = at(4.80f, 2.0f, 0.93f - drop);
	else *palm = at(4.89f + 0.08f * ramp(frame, 64, 72), 2.08f, 1.22f);
	if (falls && frame < 40) *palm = at(5.3f, 2.4f, 0.4f);
	if (far_hand) palm->y += 1.0f;
	return TRUE;
}

static struct vr_reload_script script;
static struct vr_reload reload;
static struct vr_reload_hand hand;
static unsigned long all;
static unsigned long step_frame(void) { unsigned long bits = vr_reload_update(&reload, &script, &hand); all |= bits; return bits; }
#define BIT(name) (1UL << _vr_reload_##name##_bit)
#define DT (1.0f / 90.0f)
/* the hand goes there over some frames */
static unsigned long go(float x, float y, float z, int frames)
{
	real_point3d from = hand.palm, to = at(x, y, z);
	unsigned long bits = 0;
	int i, k;
	for (i = 1; i <= frames; i++)
	{
		for (k = 0; k < 3; k++)
		{
			hand.palm.n[k] = from.n[k] + (to.n[k] - from.n[k]) * i / frames;
			hand.velocity.n[k] = (to.n[k] - from.n[k]) / (frames * DT);
		}
		bits |= step_frame();
	}
	memset(&hand.velocity, 0, sizeof(hand.velocity));
	return bits;
}
static unsigned long grip(boolean closed) { hand.closed = closed; return step_frame(); }
static unsigned long wait(int frames) { unsigned long bits = 0; while (frames-- > 0) bits |= step_frame(); return bits; }
static boolean learn(void) { return vr_reload_learn(&script, FRAMES, NODES, parents, GUN, MAGAZINE, 1.0f, frame_get, NULL); }
static void start(void)
{
	CHECK(learn(), "a script");
	vr_reload_reset(&reload);
	memset(&hand, 0, sizeof(hand));
	hand.valid = hand.free = hand.wanted = TRUE;
	hand.seconds = DT;
	hand.metre = 1.0f;
	hand.palm = at(0.3f, 0.3f, 0.0f);
	all = 0;
}
static int near_to(float a, float b) { return fabsf(a - b) < 0.011f; }

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	unsigned long bits;

	CASE("learn") {
		static short const kinds[] = { _vr_reload_pull, _vr_reload_out, _vr_reload_in, _vr_reload_knock, _vr_reload_home, _vr_reload_own };
		short i;
		CHECK(learn(), "it has a magazine");
		CHECK(script.count == 6, "six steps (%d)", script.count);
		for (i = 0; i < 6; i++)
			CHECK(script.steps[i].kind == kinds[i], "step %d is %d", i, script.steps[i].kind);
		CHECK(script.steps[0].part == HANDLE && script.steps[4].part == HANDLE && script.steps[5].part == SLIDE, "whose they are");
		CHECK(script.steps[0].from == 8 && script.steps[0].to == 13, "the handle's frames %d-%d", script.steps[0].from, script.steps[0].to);
		CHECK(near_to(script.steps[0].palm.x, 0.07f) && near_to(script.steps[0].palm.z, 0.21f), "the palm, from the gun");
		CHECK(near_to(script.steps[2].place_to.z, -0.16f) && near_to(script.steps[3].place_to.z, -0.03f), "set short, struck home");
		CHECK(script.steps[1].to == 38 && script.steps[2].from == 38, "farthest at %d", script.steps[1].to);
	}
	CASE("learn-none") {
		far_hand = TRUE;
		CHECK(!learn(), "no hand puts it in");
		far_hand = FALSE;
		CHECK(!vr_reload_learn(&script, FRAMES, NODES, parents, GUN, HANDLE, 1.0f, frame_get, NULL), "a lever is no magazine");
		CHECK(!vr_reload_learn(&script, 1, NODES, parents, GUN, MAGAZINE, 1.0f, frame_get, NULL), "one frame");
		CHECK(!vr_reload_learn(&script, FRAMES, NODES, parents, MAGAZINE, HANDLE, 1.0f, frame_get, NULL), "not of the gun");
	}
	CASE("learn-falls") {
		falls = TRUE;
		CHECK(learn(), "it falls by itself");
		for (bits = 0; script.steps[bits].kind != _vr_reload_out; bits++) ;
		CHECK(near_to(script.steps[bits].palm.x, script.steps[bits + 1].palm_to.x) && near_to(script.steps[bits].palm.z, script.steps[bits + 1].palm_to.z), "taken as it is put in");
	}
	/* the whole of it, as the Chief does */
	CASE("chief") {
		start();
		go(0.07f, 0.07f, 0.21f, 20);
		CHECK(!all, "nothing of an open hand");
		bits = grip(TRUE);
		CHECK(bits == BIT(touched) && reload.held, "the handle taken (%lx)", bits);
		bits = go(0.03f, 0.07f, 0.21f, 5);
		CHECK(!bits && near_to(reload.progress, 0.444f), "it comes with the hand (%f)", reload.progress);
		CHECK(fabsf(vr_reload_part_frame(&reload, &script, HANDLE) - 10.2f) < 0.2f, "and is seen there");
		bits = go(-0.02f, 0.07f, 0.21f, 5);
		CHECK((bits & (BIT(done) | BIT(press))) == (BIT(done) | BIT(press)) && reload.sounded == 0, "it catches: the game reloads");
		CHECK(vr_reload_part_frame(&reload, &script, HANDLE) == 13.0f, "it stays back");
		hand.reloading = TRUE;
		grip(FALSE);
		go(-0.20f, 0.0f, -0.07f, 20);
		grip(TRUE);
		CHECK(!reload.out && reload.held, "the magazine taken");
		bits = go(-0.20f, 0.0f, -0.12f, 5);
		CHECK((bits & BIT(done)) && reload.out && reload.in_hand && !reload.fresh, "it is out");
		bits = go(-0.20f, 0.0f, -0.20f, 5);
		CHECK(reload.out && !(bits & BIT(done)), "the old one does not go back in");
		bits = go(-0.20f, 0.0f, -0.55f, 10);
		CHECK((bits & BIT(fresh)) && reload.fresh, "a full one");
		bits = go(-0.20f, 0.0f, -0.22f, 10);
		CHECK((bits & BIT(done)) && !reload.out && reload.sounded == 2, "in, short of home");
		CHECK(reload.held && vr_reload_part_frame(&reload, &script, MAGAZINE) == 48.0f, "still in the hand, set where it is set");
		bits = go(-0.20f, 0.0f, -0.06f, 10);
		CHECK((bits & BIT(struck)) && reload.sounded == 3 && vr_reload_part_frame(&reload, &script, MAGAZINE) == 56.0f, "pushed home");
		CHECK(vr_reload_part_frame(&reload, &script, HANDLE) == 13.0f, "the handle waits");
		grip(FALSE);
		go(-0.18f, 0.08f, 0.22f, 30);
		go(-0.12f, 0.08f, 0.22f, 30);
		CHECK(reload.next == 4, "a slow hand does nothing");
		bits = go(0.07f, 0.08f, 0.22f, 10);
		CHECK((bits & BIT(struck)) && reload.sounded >= 4, "the open hand sends it forward");
		bits = wait(40);
		CHECK((all & BIT(whole)) && reload.whole && reload.begun, "whole, and the game not done yet");
		CHECK(!(all & (BIT(dry) | BIT(dropped))), "nothing else came of it");
		hand.reloading = FALSE; hand.wanted = FALSE;
		wait(1);
		CHECK(!reload.begun, "done");
	}
	CASE("press-once") {
		int presses = 0, i;
		start();
		go(-0.20f, 0.0f, -0.07f, 10);
		grip(TRUE);
		CHECK(!(all & BIT(press)), "a touch is no reload");
		for (i = 0; i < 40; i++)
			presses += (go(-0.20f, 0.0f, -0.07f - 0.01f * i, 1) & BIT(press)) != 0;
		CHECK(presses == 1, "one press (%d)", presses);
		CHECK(reload.skipped[0], "the handle passed over");
		go(-0.20f, 0.0f, -0.06f, 40);
		CHECK(reload.next == 5 || reload.whole, "nor asked for after (%d)", reload.next);
	}
	CASE("joined") {
		start();
		hand.wanted = FALSE;
		go(-0.20f, 0.0f, -0.07f, 10);
		grip(TRUE);
		CHECK(!reload.begun, "a full weapon is left alone");
		grip(FALSE);
		hand.reloading = TRUE;
		grip(TRUE);
		go(-0.20f, 0.0f, -0.20f, 10);
		CHECK(reload.out && !(all & BIT(press)), "the game's own reload is joined, not asked for again");
	}
	CASE("dropped") {
		start();
		go(-0.20f, 0.0f, -0.07f, 10);
		grip(TRUE);
		go(-0.20f, 0.0f, -0.15f, 5);
		bits = grip(FALSE);
		CHECK((bits & BIT(dropped)) && reload.out && !reload.in_hand, "let fall");
		bits = grip(TRUE);
		CHECK(!reload.in_hand, "none by the weapon");
		grip(FALSE);
		bits = go(0.2f, 0.3f, -0.4f, 10);
		CHECK(!(bits & BIT(fresh)), "none in an open hand");
		bits = grip(TRUE);
		CHECK((bits & BIT(fresh)) && reload.in_hand && reload.fresh, "a new one away from it");
		hand.valid = FALSE;
		wait(10);
		CHECK(reload.in_hand, "kept while the hand is not seen");
	}
	CASE("from-hip") {
		start();
		hand.closed = hand.magazine = TRUE;
		step_frame();
		CHECK(!reload.begun, "far from it");
		bits = go(-0.20f, 0.0f, -0.36f, 20);
		CHECK((bits & (BIT(dropped) | BIT(done) | BIT(press))) == (BIT(dropped) | BIT(done) | BIT(press)) && reload.out && reload.fresh &&
			reload.sounded == 1, "the old one falls out, heard, as it comes near (%lx)", bits);
		bits = go(-0.20f, 0.0f, -0.20f, 10);
		CHECK((bits & BIT(done)) && !reload.out && reload.sounded == 2, "in for it (%lx)", bits);
	}
	CASE("trigger") {
		start();
		go(-0.20f, 0.0f, -0.07f, 10);
		grip(TRUE);
		go(-0.20f, 0.0f, -0.55f, 10);
		hand.reloading = TRUE;
		hand.trigger = TRUE;
		bits = step_frame();
		CHECK((bits & BIT(dry)) && reload.out, "dry with no magazine");
		hand.trigger = FALSE;
		go(-0.20f, 0.0f, -0.25f, 10);
		CHECK(!reload.out && reload.next == 3, "in");
		grip(FALSE);
		hand.trigger = TRUE;
		step_frame();
		hand.trigger = FALSE;
		CHECK(reload.finishing && !(all & BIT(whole)), "it closes itself");
		bits = wait(27);
		CHECK((bits & BIT(whole)) && !reload.held, "within a third of a second");
	}
	CASE("left-alone") {
		start();
		go(-0.20f, 0.0f, -0.07f, 10);
		grip(TRUE);
		go(-0.20f, 0.0f, -0.55f, 10);
		hand.reloading = TRUE;
		grip(FALSE);
		wait(300);
		CHECK(reload.out, "it waits as long as the game reloads");
		hand.reloading = FALSE;
		wait(80);
		CHECK(reload.out, "and a second more");
		bits = wait(60);
		CHECK(!reload.begun && (bits & BIT(whole)), "then it is whole");
		grip(TRUE);
		hand.palm = at(-0.20f, 0.0f, -0.07f);
		grip(FALSE);
		bits = grip(TRUE);
		grip(FALSE);
		CHECK(reload.begun, "touched");
		all = 0;
		wait(300);
		CHECK(!reload.begun && !(all & BIT(press)), "a touch alone comes to nothing");
	}
	/* the sniper rifle's: its bolt is back from the start, and only sent home */
	CASE("locked") {
		start();
		CHECK(vr_reload_lever(&script, HANDLE) && !vr_reload_lever(&script, ROUND) && !vr_reload_lever(&script, SLIDE), "the handle is seen");
		CHECK(vr_reload_locked(&script) == NONE && !vr_reload_levered(&script), "a handle pulled first, a slide last");
		script.steps[5].from = 0;
		CHECK(vr_reload_locked(&script) == 5, "a slide back at once");
		script.steps[5].from = 80;
		script.steps[0].part = SLIDE;
		script.count = 5;
		CHECK(vr_reload_locked(&script) == 4 && vr_reload_levered(&script), "the handle never pulled");
	}
	CASE("lid") {
		lid = TRUE;
		start();
		CHECK(script.steps[0].kind == _vr_reload_pull && script.steps[0].around, "a lid");
		go(-0.20f, 0.0f, -0.07f, 10);
		grip(TRUE);
		CHECK(!reload.begun, "not past it");
		grip(FALSE);
		go(0.07f, 0.07f, 0.21f, 10);
		grip(TRUE);
		go(0.05f, 0.07f, 0.21f, 4);
		CHECK(reload.held && !reload.moving, "not far enough to fall");
		bits = go(0.02f, 0.07f, 0.21f, 4);
		CHECK((bits & BIT(done)) && reload.moving && reload.sounded == 0 && reload.next == 0, "it falls open");
		wait(12);
		CHECK(reload.next == 1 && !reload.moving, "opened");
	}
	/* a magazine brought to a weapon still shut */
	CASE("lid-shut") {
		lid = TRUE;
		start();
		hand.magazine = hand.closed = TRUE;
		bits = go(-0.20f, 0.0f, -0.20f, 10);
		CHECK((bits & BIT(done)) && reload.moving && reload.sounded == 0 && !reload.out, "it opens for it");
		bits = wait(12);
		CHECK((bits & BIT(dropped)) && (bits & BIT(done)) && reload.next == 3 && !reload.out, "the old out, the new in (%d)", reload.next);
		go(-0.20f, 0.0f, -0.02f, 4);
		hand.reloading = TRUE; hand.magazine = FALSE; grip(FALSE);
		CHECK(reload.next == 4, "it waits to be shut");
		CHECK(vr_reload_part_frame(&reload, &script, HANDLE) == 13.0f, "open");
	}
	/* the game's reload ends before the hand's */
	CASE("late") {
		int heard = 0, i;
		start();
		go(0.07f, 0.07f, 0.21f, 10); grip(TRUE); go(-0.02f, 0.07f, 0.21f, 10);
		hand.reloading = TRUE; grip(FALSE);
		go(-0.20f, 0.0f, -0.07f, 10); grip(TRUE);
		go(-0.20f, 0.0f, -0.55f, 20); go(-0.20f, 0.0f, -0.06f, 20);
		grip(FALSE);
		hand.reloading = hand.wanted = FALSE;
		go(-0.12f, 0.08f, 0.22f, 20);
		go(0.07f, 0.08f, 0.22f, 10);
		CHECK(reload.sounded == 4, "the handle sent home");
		for (i = 0; i < 60; i++)
		{
			bits = step_frame();
			if (bits & (BIT(done) | BIT(struck)))
			{
				CHECK(reload.begun && reload.sounded == 5, "the last step is known as it is done");
				heard++;
			}
			if (bits & BIT(whole))
				CHECK(reload.begun, "and all of it for a frame more");
		}
		CHECK(heard == 1 && !reload.begun, "then it is done");
	}
	/* the slide goes home as the animation has it: 8 frames of a 30th after the handle */
	CASE("slide") {
		int i;
		start();
		go(0.07f, 0.07f, 0.21f, 10); grip(TRUE); go(-0.02f, 0.07f, 0.21f, 10);
		hand.reloading = TRUE; grip(FALSE);
		go(-0.20f, 0.0f, -0.07f, 10); grip(TRUE);
		go(-0.20f, 0.0f, -0.55f, 20); go(-0.20f, 0.0f, -0.06f, 20);
		grip(FALSE);
		go(-0.12f, 0.08f, 0.22f, 20);
		go(0.07f, 0.08f, 0.22f, 10);
		for (i = 0; i < 90 && reload.next < 5; i++) step_frame();
		for (i = 0; i < 90 && !reload.moving; i++) step_frame();
		CHECK(i > 20 && i < 27 && reload.sounded == 5, "in its time (%d)", i);
	}
	return 0;
}
