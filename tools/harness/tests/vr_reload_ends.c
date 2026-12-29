/* a reload done by hand sooner than the game's ends with it, where no other player is (vr_player_reload_ends, vr_view.c) */
#include "harness.h"

struct vr_magazine_reload { boolean done; };
enum { _game_connection_local, _game_connection_network_client, _game_connection_network_server };
static struct { int stereo; } vr_view = { 1 };
static boolean done = TRUE, engine;
static short connection;
static long vr_held_weapon(void) { return 5; }
static short game_connection(void) { return connection; }
static boolean game_engine_running(void) { return engine; }
#define TICKS_PER_SECOND 30
static boolean shell;
static boolean vr_magazine_shell_ends(real elapsed, real whole, real tick, real soonest) { (void)elapsed; (void)whole; return shell && tick > 0.03f && soonest == 0.6f; }
static void vr_magazine_reload(struct vr_magazine_reload *out) { out->done = done; }

#include "under_test.inc"

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    CHECK(!vr_player_reload_ends(5, 52, 87), "not before 60 in a hundred of it");
    CHECK(vr_player_reload_ends(5, 53, 87), "then it ends");
    CHECK(!vr_player_reload_ends(6, 80, 87), "another's weapon does not");
    shell = TRUE;
    CHECK(vr_player_reload_ends(5, 0, 15), "a shell brought by hand is in at once");
    connection = _game_connection_network_server;
    CHECK(!vr_player_reload_ends(5, 0, 15), "not in a game with others");
    connection = _game_connection_local;
    shell = FALSE;
    done = FALSE;
    CHECK(!vr_player_reload_ends(5, 80, 87), "nor one the hand has not done");
    done = TRUE;
    connection = _game_connection_network_client;
    CHECK(!vr_player_reload_ends(5, 80, 87), "nor in a server's game");
    connection = _game_connection_network_server;
    CHECK(!vr_player_reload_ends(5, 80, 87), "nor in one hosted");
    connection = _game_connection_local;
    engine = TRUE;
    CHECK(!vr_player_reload_ends(5, 80, 87), "nor in a game of players on one machine");
    engine = FALSE;
    vr_view.stereo = 0;
    CHECK(!vr_player_reload_ends(5, 80, 87), "nor with no headset");
    return 0;
}
