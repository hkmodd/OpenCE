#include "harness.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
typedef unsigned short word;
#include "enums.inc"
/* The words of a ride on a foe's vehicle in a VR server's game (port/linux/game/network_vr_board.c): what goes on the
wire and to whom, and which words of a client's machine reach the ride (vr_board.c). Player 0 is the host's, 1 machine
2's, 2 machine 3's; unit i is player i's, thing 4 a vehicle. */
typedef word message_header;
#define MAXIMUM_TRACKED_PLAYERS 16
#define csmemcpy memcpy
#define csmemset memset
#define TICKS_PER_SECOND 30
static short connection = _game_connection_network_server;
static long now = 300;
static boolean vr_rules = TRUE;
#define game_time_get() now
#define game_connection() connection
#define network_vr_server() vr_rules
#define distributed_object_index_valid(index) ((index) != NONE && (index) >> 16)
#define platform_log(...) ((void)0)
#define OBJECT(i) ((0x2222L << 16) | (i))
#define PLAYER(i) ((0x1234L << 16) | (i))
enum { _object_dead_bit = 2 };
struct unit_datum { struct { unsigned long damage_flags; long parent_object_index; } object; struct { long player_index; } unit; };
struct player_datum { long unit_index; short local_player_index; };
static struct unit_datum units[3];
static struct player_datum players[3];
static boolean gone[3], posed[3];
static long const owner[3] = { 0, 2, 3 };
static struct unit_datum *unit_try_and_get(long index)
{
 short i = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(index);
 return index != NONE && i < 3 && !gone[i] ? &units[i] : NULL;
}
static long distributed_player_from_byte(byte player_index) { return player_index < 3 ? PLAYER(player_index) : NONE; }
static struct player_datum *distributed_player(short player) { return player >= 0 && player < 3 ? &players[player] : NULL; }
static boolean distributed_machine_has_player(long machine, short player) { return player >= 0 && player < 3 && owner[player] == machine; }
#define network_vr_pose_get(player) (posed[(short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player)])
static int sent, sent_type, sent_to;
static long sent_machine;
static byte last_message[256];
static void distributed_send(void *message, byte type, short count, word size, short destination)
{
 CHECK(count == 1, "one word a message");
 sent++; sent_type = type; sent_to = destination; sent_machine = NONE; memcpy(last_message, message, size);
}
static void distributed_send_to_machine_reliably(long machine, void *message, byte type, short count, word size)
{
 distributed_send(message, type, count, size, NONE);
 sent_machine = machine;
}
struct network_vr_board;
static boolean vr_board_guest(short player_index, long unit_index, struct network_vr_board const *word);
static void vr_board_told(short player_index, long unit_index, boolean own, struct network_vr_board const *word);
#include "under_test.inc"

static int rides, tolds; static short who; static boolean mine, takes = TRUE; static struct network_vr_board heard;
static boolean vr_board_guest(short player_index, long unit_index, struct network_vr_board const *word)
{
 CHECK(unit_index == OBJECT(player_index), "the player's own unit");
 rides++; who = player_index; heard = *word; return takes;
}
static void vr_board_told(short player_index, long unit_index, boolean own, struct network_vr_board const *word)
{
 CHECK(unit_index == OBJECT(player_index), "the player's own unit");
 tolds++; who = player_index; mine = own; heard = *word;
}
static void world(void)
{
 int i;
 memset(units, 0, sizeof(units));
 for (i = 0; i < 3; i++)
 {
  units[i].object.parent_object_index = NONE; units[i].unit.player_index = PLAYER(i); posed[i] = TRUE; gone[i] = FALSE;
  players[i].unit_index = OBJECT(i); players[i].local_player_index = NONE;
 }
 connection = _game_connection_network_server; vr_rules = takes = TRUE; sent = rides = tolds = 0; now += 60;
 network_vr_board_reset();
}
static struct distributed_vr_board entry(short player, short what)
{
 struct distributed_vr_board e;
 memset(&e, 0, sizeof(e)); e.player_index = (byte)player; e.what = (byte)what; e.count = 7; e.vehicle_index = OBJECT(4);
 return e;
}
#define CASE(name) if (!strcmp(arguments[1], name))
int main(int count, char **arguments)
{
 (void)count;
 CASE("wire") {
  real_vector3d way; struct distributed_vr_board_message *m = (struct distributed_vr_board_message *)last_message;
  world(); way.i = 0.05f; way.j = -0.1f; way.k = 0.02f;
  CHECK(network_vr_board_entry_size() == 16, "its size");
  network_vr_board_send(OBJECT(1), _network_vr_board_off, OBJECT(4), 0, 200, &way); CHECK(!sent, "the host tells itself nothing");
  network_vr_board_tell(OBJECT(1), _network_vr_board_on, OBJECT(4), 1, 200);
  CHECK(sent == 1 && sent_type == _distributed_message_vr_board_down && sent_to == _distributed_to_clients_reliably, "to every client");
  CHECK(m->entry.player_index == 1 && m->entry.what == _network_vr_board_on && m->entry.value == 1 && m->entry.count == 200 &&
   m->entry.vehicle_index == OBJECT(4), "whole");
  connection = _game_connection_network_client; sent = 0;
  network_vr_board_tell(OBJECT(1), _network_vr_board_on, OBJECT(4), 1, 200); CHECK(!sent, "a client tells nobody");
  network_vr_board_send(OBJECT(1), _network_vr_board_off, OBJECT(4), 0, 201, &way);
  CHECK(sent == 1 && sent_type == _distributed_message_vr_board_up && sent_to == _distributed_to_host_reliably, "but the host");
  connection = _game_connection_network_server;
  network_vr_board_handle_up(2, &m->entry, 1, TRUE);
  CHECK(rides == 1 && who == 1 && heard.what == _network_vr_board_off && heard.count == 201 && heard.vehicle_index == OBJECT(4) &&
   fabsf(heard.way.i - way.i) < 1e-4f && fabsf(heard.way.j - way.j) < 1e-4f && fabsf(heard.way.k - way.k) < 1e-4f, "as it was said");
  connection = _game_connection_network_client; sent = 0; vr_rules = FALSE;
  network_vr_board_send(OBJECT(1), _network_vr_board_off, OBJECT(4), 0, 1, &way); CHECK(!sent, "on a VR server alone");
 } else CASE("host") {
  struct distributed_vr_board e; struct distributed_vr_board_message *m = (struct distributed_vr_board_message *)last_message; int i;
  world(); e = entry(1, _network_vr_board_on);
  network_vr_board_handle_up(2, &e, 1, TRUE); CHECK(rides == 1 && !sent, "taken");
  network_vr_board_handle_up(3, &e, 1, TRUE); CHECK(rides == 1 && !sent, "another machine's player");
  network_vr_board_handle_up(2, &e, 1, FALSE); CHECK(rides == 1, "over the stream alone");
  network_vr_board_handle_up(2, &e, 2, TRUE); CHECK(rides == 1, "one at a time");
  vr_rules = FALSE; network_vr_board_handle_up(2, &e, 1, TRUE); CHECK(rides == 1 && !sent, "an ordinary server"); vr_rules = TRUE;
  /* refused: they are told, that ride of theirs */
  takes = FALSE; network_vr_board_handle_up(2, &e, 1, TRUE);
  CHECK(sent == 1 && sent_machine == 2 && m->entry.what == _network_vr_board_off && m->entry.count == 7 && m->entry.player_index == 1, "no");
  e.what = _network_vr_board_throw; network_vr_board_handle_up(2, &e, 1, TRUE); CHECK(sent == 1, "of a ride that is not, no word");
  /* nor asked of the ride */
  takes = TRUE; e.what = _network_vr_board_on; rides = 0; sent = 0;
  posed[1] = FALSE; network_vr_board_handle_up(2, &e, 1, TRUE); CHECK(!rides && sent == 1, "no headset"); posed[1] = TRUE;
  units[1].object.parent_object_index = OBJECT(4); network_vr_board_handle_up(2, &e, 1, TRUE); CHECK(!rides && sent == 2, "in a seat");
  units[1].object.parent_object_index = NONE; units[1].object.damage_flags = FLAG(_object_dead_bit);
  network_vr_board_handle_up(2, &e, 1, TRUE); CHECK(!rides && sent == 3, "dead"); units[1].object.damage_flags = 0;
  /* off is taken whatever else: no headset seen, in a seat */
  e.what = _network_vr_board_off; posed[1] = FALSE; units[1].object.parent_object_index = OBJECT(4);
  network_vr_board_handle_up(2, &e, 1, TRUE); CHECK(rides == 1 && heard.what == _network_vr_board_off, "off"); rides = 0;
  posed[1] = TRUE; units[1].object.parent_object_index = NONE; e.what = _network_vr_board_on;
  gone[1] = TRUE; network_vr_board_handle_up(2, &e, 1, TRUE); CHECK(!rides && sent == 3, "nobody"); gone[1] = FALSE;
  e.what = _network_vr_board_seat; network_vr_board_handle_up(2, &e, 1, TRUE); CHECK(!rides, "a seat is the host's to give");
  /* a flood */
  now += 30; e.what = _network_vr_board_on; rides = 0;
  for (i = 0; i < 500; i++) network_vr_board_handle_up(2, &e, 1, TRUE);
  CHECK(rides == NETWORK_VR_BOARD_TRIES, "so many in a second: %d", rides);
  e.what = _network_vr_board_off; network_vr_board_handle_up(2, &e, 1, TRUE); CHECK(rides == NETWORK_VR_BOARD_TRIES + 1, "but its end"); rides--;
  e = entry(2, _network_vr_board_on); network_vr_board_handle_up(3, &e, 1, TRUE); CHECK(rides == NETWORK_VR_BOARD_TRIES + 1, "each their own");
  now += 30; e = entry(1, _network_vr_board_on); network_vr_board_handle_up(2, &e, 1, TRUE); CHECK(rides == NETWORK_VR_BOARD_TRIES + 2, "and in the next");
 } else CASE("client") {
  struct distributed_vr_board e;
  world(); connection = _game_connection_network_client; players[1].local_player_index = 0;
  e = entry(1, _network_vr_board_seat); e.value = 2;
  network_vr_board_handle_down(&e, 1, TRUE); CHECK(tolds == 1 && mine && heard.what == _network_vr_board_seat && heard.value == 2, "its own");
  e = entry(2, _network_vr_board_on); network_vr_board_handle_down(&e, 1, TRUE); CHECK(tolds == 2 && !mine && who == 2, "another's");
  network_vr_board_handle_down(&e, 1, FALSE); network_vr_board_handle_down(&e, 0, TRUE); CHECK(tolds == 2, "over the stream, one");
  gone[2] = TRUE; network_vr_board_handle_down(&e, 1, TRUE); CHECK(tolds == 2, "no unit of theirs"); gone[2] = FALSE;
  vr_rules = FALSE; network_vr_board_handle_down(&e, 1, TRUE); CHECK(tolds == 2, "an ordinary server");
 } else CASE("untrusted") {
  struct distributed_vr_board e; int i, k;
  world(); srand(9);
  for (i = 0; i < 200000; i++)
  {
   byte *b = (byte *)&e;
   for (k = 0; k < (int)sizeof(e); k++) b[k] = (byte)rand();
   if (i & 1) e.player_index = (byte)(rand() % 4);
   if (i & 2) e.what = (byte)(rand() % 6);
   if (i & 4) e.vehicle_index &= 0xFFFF;
   now += i % 3 == 0; rides = tolds = 0;
   network_vr_board_handle_up(2, &e, 1, TRUE);
   CHECK(!rides || (e.player_index == 1 && e.what < _network_vr_board_seat && e.vehicle_index >> 16 && isfinite(heard.way.i + heard.way.j + heard.way.k)), "a word that is none");
   network_vr_board_handle_down(&e, 1, TRUE);
   CHECK(!tolds || (e.player_index < 3 && e.what < NUMBER_OF_NETWORK_VR_BOARD_WORDS && e.vehicle_index != NONE), "a word that is none");
  }
 } else return 2;
 return 0;
}
