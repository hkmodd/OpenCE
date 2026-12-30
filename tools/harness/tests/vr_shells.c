#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "harness.h"
/* The shotgun by hand (port/linux/game/vr_shells.c, whole), with the game's
own count of its rounds (weapon_magazine_finish_reload, weapons.c). The
weapon is the game's in short: a shell from below to the port on top of the
receiver, the palm 12 cm beside it, and a pump that goes back 10 cm and home
with the palm on it. Places are metres from the gun, a world unit a metre. */
#define MAXIMUM_NODES_PER_ANIMATION 64
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#ifndef PIN
#define PIN(value, least, most) ((value) < (least) ? (least) : (value) > (most) ? (most) : (value))
#endif
typedef union { real n[3]; struct { real x, y, z; }; } test_point3d;
typedef union { real n[3]; struct { real i, j, k; }; } test_vector3d;
#define real_point3d test_point3d
#define real_vector3d test_vector3d
typedef struct { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
#include "under_test.inc"

enum { ROOT, GUN, SHELL, LID, PUMP, NODES };
static short const parents[NODES] = { NONE, ROOT, GUN, GUN, GUN };
#define FRAMES 9
#define PUMP_FRAMES 34
static boolean far_hand, slips;
static real_point3d at(float x, float y, float z) { real_point3d p; p.x = x; p.y = y; p.z = z; return p; }
static float ramp(short frame, short from, short to) { return frame <= from ? 0.0f : frame >= to ? 1.0f : (float)(frame - from) / (to - from); }
static void node(real_matrix4x3 *matrix, float x, float y, float z)
{
	memset(matrix, 0, sizeof(*matrix));
	matrix->scale = matrix->forward.i = matrix->left.j = matrix->up.k = 1.0f;
	/* (the gun is away from the world's origin) */
	matrix->position.x = 5.0f + x; matrix->position.y = 2.0f + y; matrix->position.z = 1.0f + z;
}

/* data NULL: a shell, in its place from frame 7 on; else the pump, back over 15-18, home over 20-23 */
static boolean frame_get(void *data, short frame, real_matrix4x3 *m, real_point3d *palm)
{
	node(&m[ROOT], 0, 0, 0);
	node(&m[GUN], 0, 0, 0);
	node(&m[SHELL], -0.17f, 0, 0.04f);
	/* (a lid that goes farther than any pump) */
	node(&m[LID], data ? 0.6f * ramp(frame, 2, 6) : 0.0f, 0, 0);
	node(&m[PUMP], 0.128f, 0, -0.047f);
	if (!data)
	{
		float left = 1.0f - ramp(frame, 0, 8);

		node(&m[SHELL], -0.107f - 0.235f * left, 0.25f * left, 0.07f - 0.41f * left);
		*palm = at(5.0f - 0.121f - 0.05f * left, 2.0f + (far_hand ? 0.9f : 0.124f), 1.075f);
	}
	else
	{
		float back = 0.104f * (ramp(frame, 15, 18) - ramp(frame, 20, 23));

		m[PUMP].position.x -= back;
		*palm = at(5.078f - (slips ? 0.0f : back), 2.02f, 0.888f);
	}
	return TRUE;
}

/* ---------- the game's count */

#define _magazine_unchambered 1

#define TAG_BLOCK_GET_ELEMENT(block, index, type) ((type *)(block)->elements + (index))
struct weapon_magazine { short state, state_timer, rounds_total, rounds_loaded; };
struct weapon_magazine_definition { unsigned long flags; short rounds_loaded_maximum, rounds_reloaded; };
struct weapon_datum { long definition_index; struct { unsigned long flags; } item; struct { unsigned long flags, control_flags; struct weapon_magazine magazines[2]; } weapon; };
struct weapon_definition { struct { struct { void *elements; } magazines; } weapon; };
static struct { boolean infinite_ammo; } cheat;
static boolean mcc_campaign_unlimited_ammo(void) { return FALSE; }
static struct weapon_magazine_definition shotgun = { 0, 12, 1 };
static struct weapon_definition definition = { { { &shotgun } } };
static struct weapon_datum weapon;
static int started;
static struct vr_shells shells;
static struct weapon_datum *weapon_get(long index) { (void)index; return &weapon; }
static struct weapon_magazine *weapon_magazine_get(struct weapon_datum *of, short index) { return &of->weapon.magazines[index]; }
static struct weapon_definition *weapon_definition_get(long index) { (void)index; return &definition; }
static void weapon_magazine_start_reload(long index, short magazine, boolean first) { (void)index; (void)magazine; (void)first; started++; }
static int vr_player_shell_loaded(long index) { (void)index; return vr_shells_loaded(&shells); }
#define _weapon_needs_to_reload_bit 3
static int vr_player_shell_waits(long index) { (void)index; return shells.set > 0; }
#include "game.inc"
#define LOADED weapon.weapon.magazines[0].rounds_loaded
#define TOTAL weapon.weapon.magazines[0].rounds_total

/* ---------- the hands */

static struct vr_shells_script script;
static struct vr_shells_hand hand;
#define BIT(name) (1UL << _vr_shells_##name##_bit)
#define DT (1.0f / 90.0f)
static unsigned long frames(int count) { unsigned long bits = 0; while (count-- > 0) bits |= vr_shells_update(&shells, &script, &hand); return bits; }
static boolean learn(void) { static int pump = 1; return vr_shells_learn(&script, FRAMES, PUMP_FRAMES, NODES, parents, GUN, SHELL, 1.0f, frame_get, NULL, &pump); }
static real_point3d const port = { { -0.115f, 0.124f, 0.075f } }, pouch = { { -0.3f, 0.3f, -0.5f } };
static void start(void)
{
	CHECK(learn(), "a script");
	vr_shells_reset(&shells);
	memset(&hand, 0, sizeof(hand));
	hand.valid = hand.free = TRUE;
	hand.seconds = DT;
	hand.metre = 1.0f;
	hand.room = 6;
	hand.palm = pouch;
	hand.squeeze = 1.0f;
	hand.apart = 0.46f;
	hand.off = at(0, 0, -0.46f);
	memset(&weapon, 0, sizeof(weapon));
	weapon.item.flags = 2;
	LOADED = 6;
	TOTAL = 20;
}
/* the second hand along the gun by `off`, the first by `aims`, over so many frames */
static unsigned long pull(float off, float aims, int count)
{
	float from_off = hand.off.z, from_main = hand.main.z;
	unsigned long bits = 0;
	int i;
	for (i = 1; i <= count; i++)
	{
		hand.off.z = from_off + off * i / count;
		hand.main.z = from_main + aims * i / count;
		hand.apart = fabsf(hand.off.z - hand.main.z);
		bits |= frames(1);
	}
	return bits;
}
static unsigned long shell_in(void) { hand.taken = hand.closed = TRUE; hand.palm = pouch; frames(20); hand.palm = port; return frames(1); }

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	unsigned long bits;

	CASE("learn") {
		CHECK(learn(), "a shell");
		CHECK(script.shell.count == 2 && script.shell.steps[_vr_shell_set].part == SHELL, "its steps");
		CHECK(script.shell.steps[_vr_shell_set].from == 0 && script.shell.steps[_vr_shell_set].to == 8, "frames %d-%d", script.shell.steps[_vr_shell_set].from, script.shell.steps[_vr_shell_set].to);
		CHECK(fabsf(script.shell.steps[_vr_shell_set].palm_to.y - 0.124f) < 0.001f && fabsf(script.shell.steps[_vr_shell_set].place_to.z - 0.07f) < 0.001f, "where it goes in");
		CHECK(script.pump.count == 3 && script.part == PUMP, "the pump is %d", script.part);
		CHECK(fabsf(script.travel - 0.104f) < 0.001f && script.way.i < -0.999f, "it goes back %.3f", script.travel);
		CHECK(script.pump.steps[_vr_pump_starts].to == 15 && script.pump.steps[_vr_pump_back].to == 18 && script.pump.steps[_vr_pump_home].from == 20 && script.pump.steps[_vr_pump_home].to == 23, "when: %d %d %d %d", script.pump.steps[0].to, script.pump.steps[1].to, script.pump.steps[2].from, script.pump.steps[2].to);
	}
	CASE("learn-none") {
		far_hand = TRUE;
		CHECK(!learn(), "no hand brings it");
		far_hand = FALSE;
		slips = TRUE;
		CHECK(learn() && !script.pump.count, "a pump that no hand works");
		slips = FALSE;
		CHECK(vr_shells_learn(&script, FRAMES, 0, NODES, parents, GUN, SHELL, 1.0f, frame_get, NULL, NULL) && !script.pump.count, "no pump");
		CHECK(!vr_shells_learn(&script, FRAMES, 0, NODES, parents, GUN, LID, 1.0f, frame_get, NULL, NULL), "what stays is no shell");
		CHECK(!vr_shells_learn(&script, 1, 0, NODES, parents, GUN, SHELL, 1.0f, frame_get, NULL, NULL), "one frame");
	}
	CASE("loaded") {
		CHECK(!vr_shells_loaded(&shells), "none set: the game's own");
		shells.set = 2;
		CHECK(!vr_shells_loaded(&shells), "another waits: it goes on");
		CHECK(vr_shells_loaded(&shells) && shells.set == 0, "the last");
	}
	/* one shell, one round of the reserve's, and the game stops there */
	CASE("one-each") {
		start();
		CHECK(shell_in() == BIT(set), "in");
		CHECK(shells.set == 1 && !shells.in_hand, "one waits for the game");
		CHECK(!frames(30) && shells.set == 1, "not twice");
		weapon_magazine_finish_reload(0, 0);
		CHECK(LOADED == 7 && TOTAL == 19 && !started, "%d in it, %d to spare, %d started", LOADED, TOTAL, started);
		/* (the button's: the game goes on by itself) */
		weapon_magazine_finish_reload(0, 0);
		CHECK(LOADED == 8 && TOTAL == 18 && started == 1, "the button's stopped");
	}
	/* a shell set begins the game's loading, after the shot of a trigger held, at once in an empty weapon */
	CASE("trigger") {
		int flag;

		start();
		begins(0);
		CHECK(!started, "none set");
		shell_in();
		for (flag = 1; flag < 6; flag++)
		{
			if (flag == 3 || flag == 4)
				continue;
			weapon.weapon.control_flags = 1UL << flag;
			begins(0);
			CHECK(!started, "before the shot (%d)", flag);
		}
		weapon.weapon.control_flags = 0;
		begins(0);
		CHECK(started == 1, "after it");
		weapon.weapon.control_flags = 2;
		LOADED = 0;
		begins(0);
		CHECK(started == 2, "an empty weapon has no shot to wait for");
		LOADED = 6;
		weapon.weapon.flags = 1UL << _weapon_needs_to_reload_bit;
		begins(0);
		CHECK(started == 3, "the button's reload is the game's");
	}
	/* the grip still closed: another shell once the hand has gone back, and the pouch's is spent */
	CASE("closed") {
		start();
		shell_in();
		weapon_magazine_finish_reload(0, 0);
		hand.room = 5;
		hand.palm = at(-0.2f, 0.2f, -0.05f);
		CHECK(!frames(5) && !shells.in_hand, "none so near");
		hand.palm = at(-0.3f, 0.25f, -0.15f);
		CHECK(frames(1) == BIT(fresh) && shells.in_hand, "another");
		hand.palm = port;
		CHECK(frames(1) == BIT(set), "in");
		hand.closed = hand.taken = FALSE;
		hand.palm = pouch;
		CHECK(!frames(5) && !shells.in_hand && !shells.again, "an open hand has none");
		hand.closed = TRUE;
		CHECK(!frames(5) && !shells.in_hand, "nor one closed again elsewhere");
		hand.closed = hand.taken = TRUE;
		frames(1);
		hand.closed = hand.taken = FALSE;
		CHECK(frames(1) == BIT(let_go) && shells.set == 1, "let go");
	}
	CASE("full") {
		start();
		hand.room = 1;
		CHECK(shell_in() == BIT(set), "the last there is room for");
		hand.palm = pouch;
		CHECK(!frames(5) && !shells.in_hand, "no more in the hand");
		hand.closed = FALSE; frames(1); hand.closed = TRUE;
		CHECK(!(shell_in() & BIT(set)) && shells.set == 1, "nor in the weapon");
		/* (the game filled it otherwise) */
		hand.room = 0;
		frames(1);
		CHECK(shells.set == 0, "%d still wait", shells.set);
	}
	CASE("button") {
		start();
		hand.loading = TRUE;
		CHECK(!shell_in() && !shells.set && shells.in_hand, "not into a weapon the game loads by itself");
		weapon_magazine_finish_reload(0, 0);
		CHECK(started == 1 && shells.set == 0, "which it does to the end");
		hand.loading = FALSE;
		CHECK(frames(1) == BIT(set), "then it goes in");
		/* (and one after it, while the game loads that) */
		hand.loading = TRUE;
		hand.palm = pouch; frames(10); hand.palm = port;
		CHECK(frames(1) == BIT(set) && shells.set == 2, "the next");
	}
	/* 0.6 of the game's 15 ticks since the shell was taken, no sooner */
	CASE("soonest") {
		start();
		CHECK(!vr_shells_ends(&shells, 15.0f, 15.0f, 1.0f / 30.0f, 0.6f), "none set");
		hand.taken = hand.closed = TRUE; hand.palm = port;
		frames(1);
		CHECK(shells.set == 1 && !vr_shells_ends(&shells, 8.0f, 15.0f, 1.0f / 30.0f, 0.6f) && vr_shells_ends(&shells, 9.1f, 15.0f, 1.0f / 30.0f, 0.6f), "taken at the port");
		start();
		hand.taken = hand.closed = TRUE;
		frames(32); hand.palm = port; frames(1);
		CHECK(shells.set == 1 && vr_shells_ends(&shells, 0.0f, 15.0f, 1.0f / 30.0f, 0.6f), "brought: at once (%.2f s)", shells.set_carried);
	}
	CASE("pump") {
		start();
		hand.on_pump = TRUE;
		frames(5);
		bits = pull(0.05f, 0, 8);
		CHECK(bits == BIT(pump_starts) && shells.pump > 0.2f && shells.pump < 0.6f, "on its way (%lx, %.2f)", bits, shells.pump);
		bits = pull(0.08f, 0, 10);
		CHECK(bits == BIT(pump_back) && shells.pump == 1.0f, "back (%lx, %.2f)", bits, shells.pump);
		CHECK(!frames(60), "held there");
		bits = pull(-0.05f, 0, 8);
		CHECK(!bits && shells.pump > 0.3f && shells.pump < 0.7f, "halfway home, from as far as it was (%.2f)", shells.pump);
		bits = pull(-0.05f, 0, 8);
		CHECK(bits == BIT(pump_home) && !shells.back, "home (%lx)", bits);
		frames(20);
		CHECK(shells.pump == 0.0f, "at rest %.2f", shells.pump);
		CHECK(!shells.set, "it loads nothing");
	}
	/* the hands' distance changes all the time */
	CASE("drift") {
		start();
		hand.on_pump = TRUE;
		frames(5);
		CHECK(!pull(0.12f, 0, 90) && shells.pump == 0.0f, "slowly");
		pull(-0.12f, 0, 5);
		hand.squeeze = 0.3f;
		CHECK(!pull(0.12f, 0, 12), "with a slack grip");
		hand.squeeze = 1.0f;
		pull(-0.12f, 0, 5);
		hand.trigger = TRUE;
		CHECK(!pull(0.12f, 0, 12), "as it fires");
	}
	CASE("aiming-hand") {
		start();
		hand.on_pump = TRUE;
		frames(5);
		CHECK(!(pull(0.02f, -0.10f, 12) & BIT(pump_back)) && !shells.back, "the weapon raised to the other hand");
		frames(20);
		CHECK(shells.pump == 0.0f, "it is home again");
	}
	CASE("let-go") {
		start();
		hand.on_pump = TRUE;
		frames(5);
		CHECK(pull(0.11f, 0, 12) & BIT(pump_back), "back");
		hand.on_pump = FALSE;
		CHECK(!frames(3) && shells.pump > 0.0f, "on its way home by itself");
		CHECK(frames(20) == BIT(pump_home) && shells.pump == 0.0f, "home, once");
	}
	/* it fired, and the player pumps it */
	CASE("unpumped") {
		start();
		hand.manual = TRUE;
		hand.on_pump = TRUE;
		frames(5);
		CHECK(!shells.unpumped, "ready as it is taken");
		hand.shot = TRUE; frames(1); hand.shot = FALSE;
		CHECK(shells.unpumped && shells.spent, "a shot, its case in it");
		CHECK(!frames(200) && shells.unpumped, "and it stays so");
		/* (slowly, the trigger held, with a slack grip: nothing else it could be) */
		hand.trigger = TRUE; hand.squeeze = 0.6f;
		CHECK(pull(0.10f, 0, 60) == (BIT(pump_starts) | BIT(pump_back)), "back");
		CHECK(shells.unpumped && !shells.spent, "the case thrown out, not ready yet");
		CHECK(pull(-0.09f, 0, 60) == BIT(pump_home) && !shells.unpumped, "home and ready");
		frames(30);
		CHECK(shells.pump == 0.0f, "at rest %.2f", shells.pump);
		CHECK(pull(0.12f, 0, 90) == 0, "... where it stays, the trigger held");
	}
	CASE("half-pumped") {
		start();
		hand.manual = TRUE; hand.on_pump = TRUE; frames(5);
		hand.shot = TRUE; frames(1); hand.shot = FALSE;
		pull(0.05f, 0, 10); pull(-0.05f, 0, 10);
		CHECK(shells.unpumped && shells.spent && !shells.back, "not all the way");
		pull(0.11f, 0, 12);
		hand.on_pump = FALSE;
		CHECK((frames(30) & BIT(pump_home)) && !shells.unpumped, "let go of when back: home by itself");
	}
	CASE("pumped-by-itself") {
		start();
		frames(1);
		hand.manual = TRUE; hand.shot = TRUE; frames(1); hand.shot = FALSE;
		hand.worked = TRUE; bits = frames(1); hand.worked = FALSE;
		CHECK(bits == BIT(pump_starts), "a whip or the button starts it (%lx)", bits);
		bits = frames(11);
		CHECK(bits == BIT(pump_back) && !shells.spent && shells.unpumped, "back by itself (%lx)", bits);
		bits = frames(16);
		CHECK(bits == BIT(pump_home) && !shells.unpumped && shells.pump == 0.0f, "and home (%lx)", bits);
		hand.worked = TRUE; CHECK(!frames(40), "a weapon that is ready has none to work");
	}
	CASE("last-shell") {
		start();
		hand.manual = TRUE; hand.on_pump = TRUE; frames(5);
		hand.empty = TRUE; hand.shot = TRUE; frames(1); hand.shot = FALSE;
		pull(0.11f, 0, 12); pull(-0.11f, 0, 12);
		CHECK(!shells.spent && shells.unpumped, "nothing in it to be ready with");
		hand.on_pump = FALSE; frames(5);
		shell_in(); hand.closed = hand.taken = FALSE; frames(1);
		CHECK(shells.unpumped, "a shell in the tube");
		hand.on_pump = TRUE; frames(5); pull(0.11f, 0, 12);
		CHECK(pull(-0.11f, 0, 12) == (BIT(pump_home) | BIT(chambered)) && !shells.unpumped, "chambered");
	}
	CASE("game-loads") {
		start();
		hand.manual = TRUE; hand.shot = TRUE; frames(1); hand.shot = FALSE;
		hand.loading = TRUE; frames(6);
		CHECK(shells.unpumped, "the tick in which the last by hand is counted");
		frames(30);
		CHECK(!shells.unpumped, "the game's own reload pumps");
	}
	CASE("auto") {
		start();
		hand.on_pump = TRUE; frames(5);
		hand.shot = TRUE; frames(1); hand.shot = FALSE;
		CHECK(!shells.unpumped && !shells.spent, "the game's own pump");
	}
	CASE("due") {
		start();
		hand.empty = TRUE;
		shell_in();
		hand.empty = FALSE;
		hand.closed = hand.taken = FALSE; frames(1);
		hand.on_pump = TRUE; frames(5);
		pull(0.11f, 0, 12);
		CHECK(pull(-0.11f, 0, 12) == (BIT(pump_home) | BIT(chambered)), "the first of an empty weapon's shells");
		frames(20); pull(0.11f, 0, 12);
		CHECK(pull(-0.11f, 0, 12) == BIT(pump_home), "once");
		start();
		hand.empty = TRUE;
		shell_in();
		hand.trigger = TRUE; frames(1);
		CHECK(!shells.due, "a shot chambers it too");
	}
	return 0;
}
