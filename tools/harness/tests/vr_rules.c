#include "harness.h"
/* By whose rules a headset's player plays (port/linux/game/vr_view.c's
vr_rules_active): a game with no network, a local one, and a VR server's
(its host's word: _network_game_port_vr_rules_bit); none in a network game
before its host's word comes. And the melee by the hand: what it touched as it
struck, kept until the blow lands (vr_melee_latch, vr_render_melee_point), at
once by a VR server's rules alone (vr_render_strike_at_once). */
enum { _game_connection_local = 0, _game_connection_network_client, _game_connection_network_server,
	_game_connection_film_playback };
enum { _network_game_port_vr_rules_bit = 2 };
enum { VR_HAND_LEFT = 0, VR_HAND_RIGHT, VR_HAND_COUNT };
enum { VR_TOUCH_NONE, VR_TOUCH_ANY, VR_TOUCH_FOE };
struct network_game { byte cooperative_flags; };
struct vr_melee_touch { short kind; long object_index; real_point3d point; real_vector3d place; real along; };
static struct
{
	int stereo, main_hand;
	boolean weapon_in_hand;
	long unit_index;
	struct vr_melee_touch touch[VR_HAND_COUNT], strike;
	unsigned long strikes;
} vr_view;
/* the world: the connection, the network game (none: NULL), a split
screen's own server, the hand that struck */
static int connection;
static struct network_game game;
static struct network_game *network_game;
static boolean splitscreen;
static int melee_hand, buzzed;
static unsigned long strikes;
static int game_connection(void){return connection;}
static struct network_game *network_game_get_game(void){return network_game;}
static boolean network_game_is_splitscreen_local(void){return splitscreen;}
static int vr_input_melee_hand(void){return melee_hand;}
static unsigned long vr_input_strikes(void){return strikes;}
static int twirls[2];
static void vr_twirl_begin(short other){twirls[other]++;}
static void vr_haptic(int hand, float amplitude, float seconds){(void)amplitude;(void)seconds;buzzed |= 1 << hand;}
static void vr_melee_place(struct vr_melee_touch const *touch, real_point3d *point)
{ point->x = touch->place.i; }
static void platform_log(char const *format, ...){(void)format;}
/* (the fists' own: tools/harness/tests/vr_punch_bodies.c) */
static void vr_punch_latch(void){}
#include "under_test.inc"

static void world(int connected, struct network_game *of, byte flags)
{
	connection = connected;
	network_game = of;
	game.cooperative_flags = flags;
	splitscreen = FALSE;
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	byte vr = FLAG(_network_game_port_vr_rules_bit);

	CASE("rules") {
		world(_game_connection_local, NULL, 0);
		CHECK(vr_rules_active(), "a game with no network");
		world(_game_connection_film_playback, NULL, 0);
		CHECK(vr_rules_active(), "a film");
		world(_game_connection_network_server, &game, 0);
		splitscreen = TRUE;
		CHECK(vr_rules_active(), "a split screen's own server");
		world(_game_connection_network_client, &game, vr);
		CHECK(vr_rules_active(), "a VR server's client");
		world(_game_connection_network_server, &game, vr);
		CHECK(vr_rules_active(), "a VR server");
		world(_game_connection_network_client, &game, 0);
		CHECK(!vr_rules_active(), "an ordinary server's client");
		world(_game_connection_network_server, &game, 0);
		CHECK(!vr_rules_active(), "an ordinary server");
	} else CASE("closed") {
		world(_game_connection_network_client, NULL, vr);
		CHECK(!vr_rules_active(), "a network game before its host's word");
		world(_game_connection_network_server, NULL, vr);
		CHECK(!vr_rules_active(), "a server with no game yet");
	} else CASE("melee") {
		real_point3d point = { 0 };
		long object_index = NONE;
		int other = 0;

		vr_view.stereo = vr_view.weapon_in_hand = TRUE;
		vr_view.unit_index = 7;
		vr_view.main_hand = VR_HAND_RIGHT;
		vr_view.touch[VR_HAND_LEFT].kind = VR_TOUCH_FOE;
		vr_view.touch[VR_HAND_LEFT].object_index = 31;
		vr_view.touch[VR_HAND_LEFT].place.i = 3.0f;
		world(_game_connection_network_client, &game, vr);
		melee_hand = NONE;
		CHECK(!vr_render_melee_point(7, &point, &object_index), "the melee's button: where the weapon aims");
		CHECK(!vr_render_hand_strike(7, &other), "its own animation");
		melee_hand = VR_HAND_LEFT;
		strikes = 1;
		CHECK(vr_render_melee_point(7, &point, &object_index) && point.x == 3.0f && object_index == 31, "what the hand touched");
		CHECK(buzzed == 1 << VR_HAND_LEFT, "felt in it (%d)", buzzed);
		CHECK(vr_render_hand_strike(7, &other) && other, "the other hand's");
		CHECK(vr_render_strike_at_once(7), "a VR server's: at once");
		CHECK(twirls[1] == 1 && !twirls[0], "that hand's weapon alone twirls, once");
		CHECK(!vr_render_melee_point(8, &point, &object_index) && !vr_render_strike_at_once(8), "another player's unit");
		world(_game_connection_network_client, &game, 0);
		CHECK(vr_render_melee_point(7, &point, &object_index), "an ordinary server's: what the hand touched too");
		CHECK(!vr_render_strike_at_once(7), "in every player's time");
		melee_hand = NONE;
		CHECK(!vr_render_melee_point(7, &point, &object_index), "a button's after it");
	} else CASE("latch") {
		real_point3d point = { 0 };
		long object_index = NONE;

		vr_view.stereo = TRUE;
		vr_view.unit_index = 7;
		vr_view.main_hand = VR_HAND_RIGHT;
		vr_view.touch[VR_HAND_RIGHT].kind = VR_TOUCH_ANY;
		vr_view.touch[VR_HAND_RIGHT].object_index = 5;
		melee_hand = VR_HAND_RIGHT;
		strikes = 4;
		CHECK(vr_struck(7), "seen first by the game's tick");
		/* the hand goes through, the next frames touch nothing, or another */
		vr_view.touch[VR_HAND_RIGHT].object_index = 6;
		vr_melee_latch();
		CHECK(vr_render_melee_point(7, &point, &object_index) && object_index == 5, "what it struck, kept (%ld)", object_index);
		strikes = 5;
		vr_melee_latch();
		vr_view.touch[VR_HAND_RIGHT].kind = VR_TOUCH_NONE;
		CHECK(vr_render_melee_point(7, &point, &object_index) && object_index == 6, "the next strike's (%ld)", object_index);
		/* (its pose is told between two frames' pictures) */
		vr_view.stereo = FALSE;
		CHECK(!vr_struck(7) && vr_strike_kept(), "no picture: kept for the others");
		melee_hand = NONE;
		CHECK(!vr_strike_kept(), "a button's: no strike to tell");
	} else return 2;
	return 0;
}
