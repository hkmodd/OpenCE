#include "harness.h"
#include <math.h>
typedef unsigned short word;
#include "enums.inc"
/* The grappling hook in a VR server's game (port/linux/game/network_vr_hook.c):
its wire, the bites of clients' players that the host takes, what it lets such a
player do, and what the others are told. Player 0 is the host's, 1 machine 2's,
2 machine 3's; a wall stands at x 5, thick to x 6, but for a gap over z 3. */
typedef word message_header;
#define MAXIMUM_TRACKED_PLAYERS 16
#define HALO_PORT_MAXIMUM_NETWORK_MACHINES 8
#define NUMBEROF(array) ((short)(sizeof(array) / sizeof((array)[0])))
#define csmemcpy memcpy
#define csmemset memset
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define CEILING(n,ceiling) ((n)>(ceiling)?(ceiling):(n))
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : CEILING((n),(ceiling)))
#define DISTRIBUTED_UNIT_SCALE 32767.0f
#define TICKS_PER_SECOND 30
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
struct network_game { byte cooperative_flags; };
static struct network_game game;
static short connection = _game_connection_network_server;
static long now = 100;
static struct network_game *network_game_get_game(void){return &game;}
static long game_time_get(void){return now;}
static boolean game_in_progress(void){return TRUE;}
static short game_connection(void){return connection;}
void platform_log(char const *format, ...){(void)format;}
static char const *served = "auto";
static int own_hook, dedicated;
int config_boolean(char const *name){(void)name;return own_hook;}
char const *config_string(char const *name){(void)name;return served;}
static int halo_server_mode(void){return dedicated;}
/* the players: whose, and which machines see them */
static long const owner[3] = { 0, 2, 3 };
static boolean local[3];
static boolean sees[HALO_PORT_MAXIMUM_NETWORK_MACHINES][3];
static long distributed_player_from_byte(byte player_index){return player_index < 3 ? (0x1234L << 16) | player_index : NONE;}
static boolean distributed_player_is_local(long player){return local[DATUM_INDEX_TO_ABSOLUTE_INDEX(player)];}
static boolean distributed_machine_has_player(long machine, short player){return player >= 0 && player < 3 && owner[player] == machine;}
static short distributed_client_machines(long *machines, short maximum)
{
 short index, count = 0;
 for (index = 1; index < 5 && count < maximum; index++) machines[count++] = index;
 return count;
}
static boolean distributed_machine_sees_player(long machine, short player){return sees[machine][player];}
static int sent_up, up_count, sent_down[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
static byte last_message[256], last_down[HALO_PORT_MAXIMUM_NETWORK_MACHINES][256];
static void distributed_send(void *message, byte type, short count, word size, short destination)
{
 if (type == _distributed_message_vr_hook_up && destination == _distributed_to_host) { sent_up++; up_count = count; }
 memcpy(last_message, message, size);
}
static void distributed_send_to_machine(long machine, void *message, byte type, short count, word size)
{
 if (type == _distributed_message_vr_hook_down && count == 1) sent_down[machine]++;
 memcpy(last_down[machine], message, size);
}
static int refused_hand = NONE, refused_shots;
static void vr_hook_refused(int hand, int shots){refused_hand = hand;refused_shots = shots;}
/* the world: units 0 to 2 the players', 3 a vehicle, 4 a rifle, 5 a health pack */
typedef struct { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
enum { _object_type_biped, _object_type_vehicle, _object_type_weapon, _object_type_equipment };
enum { _object_dead_bit };
enum { _item_does_not_accelerate_bit };
#define _object_mask_biped 1
struct object_header { short type; long parent_object_index; word damage_flags; real_point3d position;
 real_vector3d translational_velocity; real_point3d bounding_sphere_center; real bounding_sphere_radius; struct { long size; } node_matrices; };
struct object_datum { struct object_header object; };
struct unit_datum { struct object_header object; struct { long player_index; } unit; };
struct item_datum { struct object_header object; struct { unsigned long flags; } item; };
struct biped_datum { struct object_header object; struct { long player_index; } unit; long definition_index; };
#define OBJECT(i) ((0x2222L << 16) | (i))
static union { struct object_datum object; struct biped_datum biped; struct item_datum item; } things[6];
static boolean gone[6];
static struct player_datum { long unit_index; } player_data[3];
static struct player_datum *distributed_player(short player){return player >= 0 && player < 3 ? &player_data[player] : NULL;}
static boolean distributed_object_index_valid(long index){return (index >> 16) == 0x2222;}
static void *object_try_and_get(long index){short i=(short)DATUM_INDEX_TO_ABSOLUTE_INDEX(index);
 return index != NONE && i < 6 && !gone[i] ? (void *)&things[i] : NULL;}
static struct object_datum *object_get(long index){return object_try_and_get(index);}
static struct biped_datum *biped_get(long index){return object_try_and_get(index);}
static void *object_try_and_get_and_verify_type(long index, unsigned long types)
{
 struct object_datum *object = object_try_and_get(index);
 return object && types == _object_mask_biped && object->object.type == _object_type_biped ? object : NULL;
}
static boolean unit_can_use_weapon(long unit, long weapon){(void)unit;(void)weapon;return TRUE;}
static real_vector3d accelerated;static int accelerations;
static void item_accelerate(long item, real_vector3d const *by, boolean detonates){(void)item;(void)detonates;accelerated=*by;accelerations++;}
static real_matrix4x3 nodes[6];
/* how much of the way a hooked foe comes, and that it was drawn (vr_flung.c's) */
static real foe_share=1.0f;static int draws;static long drawn_index;
static real vr_flung_share(long index){(void)index;return foe_share;}
static boolean vr_flung_draws(long index, real_point3d const *chest, real share)
{CHECK(share==foe_share&&chest->z>0.3f,"to the chest, by its weight");draws++;drawn_index=index;return FALSE;}
static real_matrix4x3 *object_get_node_matrix(long index, short node)
{
 short i=(short)DATUM_INDEX_TO_ABSOLUTE_INDEX(index);
 CHECK(node >= 0 && node < 2,"a node of the object's asked for: %d",node);
 nodes[i].position = things[i].object.object.position;
 return &nodes[i];
}
static void matrix4x3_transform_point(real_matrix4x3 const *m, real_point3d const *p, real_point3d *r)
{
 r->x=m->position.x+p->x;r->y=m->position.y+p->y;r->z=m->position.z+p->z;
}
static real_point3d *point_from_line3d(real_point3d const *p, real_vector3d const *v, real t, real_point3d *result)
{
 result->x=v->i*t+p->x;result->y=v->j*t+p->y;result->z=v->k*t+p->z;return result;
}
static real_vector3d *scale_vector3d(real_vector3d const *a, real c, real_vector3d *result)
{
 result->i=c*a->i;result->j=c*a->j;result->k=c*a->k;return result;
}
static void set_real_vector3d(real_vector3d *v, real i, real j, real k){v->i=i;v->j=j;v->k=k;}
static real magnitude3d(real_vector3d const *v){return (real)sqrt(v->i*v->i+v->j*v->j+v->k*v->k);}
static real normalize3d(real_vector3d *v){real l=magnitude3d(v);if(l>0.0f){v->i/=l;v->j/=l;v->k/=l;}return l;}
struct collision_result { short type, material_index; };
/* the wall, met from its face, and a floor at z 0 (a pit past x -50, and past
-70 one whose floor is none to stand on) */
static boolean collision_test_vector(unsigned long flags, real_point3d const *p, real_vector3d const *v, long ignored,
 struct collision_result *result)
{
 real t;
 (void)flags;(void)ignored;result->material_index=p->x > -70.0f ? 0 : -1;
 if (p->x < 5.0f && p->x + v->i >= 5.0f)
 {
  t=(5.0f-p->x)/v->i;
  if (p->z+v->k*t < 3.0f) return TRUE;
 }
 return (p->x > -50.0f || p->x < -70.0f) && p->z >= 0.0f && p->z + v->k < 0.0f;
}
/* the players' poses */
static struct network_vr_pose poses[3];static boolean posed[3];
static struct network_vr_pose const *network_vr_pose_get(long player)
{
 short i=(short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player);
 return posed[i] ? &poses[i] : NULL;
}
/* the falls */
struct tag_reference { long unused[4]; };
struct tag_block { long count; void *address; };
#define TAG_BLOCK_GET_ELEMENT(block, index, type) ((type *)(block)->address + (index))
static struct { struct tag_block falling_damage; } globals;
#define scenario_get_game_globals() (&globals)
struct biped_definition { struct { real minimum_hard_landing_velocity; } biped; };
static struct biped_definition definition = { { 5.0f } };
static struct biped_definition *biped_definition_get(long index){(void)index;return &definition;}
enum { _biped_physics_out_airborne_bit };
struct biped_physics { long biped_index; real_point3d position, new_position; real_vector3d new_velocity; real landing_velocity; unsigned long out_flags; };
/* back to a checkpoint */
static int own_checkpoints;
static void vr_hook_checkpoint(void){own_checkpoints++;}
static int own_boardings;
static void vr_board_checkpoint(void){own_boardings++;}
static int own_lunges;
static void vr_sword_checkpoint(void){own_lunges++;}
static int own_flung;
static void vr_flung_reset(void){own_flung++;}
static void distributed_reset_checkpoint_state(boolean all){(void)all;}
static void network_objects_discard_client_effects(void){}
static void network_objects_reverted(void){}
static void network_damage_new_game(void){}
static void network_actors_new_game(void){}
static void network_coop_reset_recovery(void){}
#include "under_test.inc"

static struct game_globals_falling_damage falling;

static void world(void)
{
 short i;
 memset(things,0,sizeof(things));memset(gone,0,sizeof(gone));memset(poses,0,sizeof(poses));
 memset(sent_down,0,sizeof(sent_down));sent_up=up_count=accelerations=0;refused_hand=NONE;
 for (i=0;i<6;i++)
 {
  struct object_header *object=&things[i].object.object;
  object->type=i<3?_object_type_biped:i==3?_object_type_vehicle:i==4?_object_type_weapon:_object_type_equipment;
  object->parent_object_index=NONE;object->bounding_sphere_radius=0.5f;object->node_matrices.size=2*sizeof(real_matrix4x3);
  object->position.x=i<3?0.0f:3.0f;object->position.y=(real)i;object->bounding_sphere_center=object->position;
  if (i<3)
  {
   things[i].biped.unit.player_index=(0x1234L<<16)|i;player_data[i].unit_index=OBJECT(i);
   posed[i]=TRUE;poses[i].flags=FLAG(_network_vr_pose_left_hand_bit)|FLAG(_network_vr_pose_right_hand_bit);
   poses[i].off_slot=NONE;poses[i].head.k=0.6f;poses[i].hands[0].k=poses[i].hands[1].k=0.4f;
  }
 }
 memset(local,0,sizeof(local));local[0]=TRUE;
 memset(sees,0,sizeof(sees));sees[1][1]=sees[2][1]=sees[3][1]=TRUE;
 falling.runtime_minimum_damage_velocity=0.2f;globals.falling_damage.count=1;globals.falling_damage.address=&falling;
 connection=_game_connection_network_server;now=100;
 game.cooperative_flags=FLAG(_network_game_port_vr_rules_bit)|FLAG(_network_game_port_vr_hook_bit);
 network_vr_hook_reset();
}
/* the left hand's claw in the wall, `z` up */
static struct network_vr_hook on_wall(real z)
{
 struct network_vr_hook hook;
 memset(&hook,0,sizeof(hook));
 hook.state=_network_vr_hook_holds;hook.kind=_network_vr_hook_level;hook.object_index=NONE;hook.way=1.0f;
 hook.claw.x=5.0f;hook.claw.y=1.0f;hook.claw.z=z;hook.normal.i=-1.0f;hook.shots=7;
 return hook;
}
static struct network_vr_hook on_thing(short i, short kind)
{
 struct network_vr_hook hook=on_wall(0.0f);
 hook.kind=kind;hook.object_index=OBJECT(i);memset(&hook.claw,0,sizeof(hook.claw));
 return hook;
}
/* player 1's word, a tick on, of machine 2 */
static void tell(struct network_vr_hook const *hook, short hand)
{
 struct distributed_vr_hook entry;
 network_vr_hook_pack(1,hand,hook,&entry);now++;
 network_vr_hook_handle_up(2,now,&entry,1);
}
static boolean holds(short hand){return network_vr_hook_holding(1,hand);}

int main(int argc,char **argv)
{
 const char *case_name=argc>1?argv[1]:"";
 CASE("wire") {
  struct network_vr_hook hook,back;struct distributed_vr_hook entry;
  world();hook=on_thing(3,_network_vr_hook_object);
  hook.node_index=1;hook.claw.x=0.25f;hook.reels=TRUE;hook.slack=0.5f;hook.bend_count=2;
  hook.bends[0].x=-5.0f;hook.bends[0].z=9.0f;hook.bends[1].x=2.0f;hook.bends[1].z=1.0f;
  network_vr_hook_pack(1,1,&hook,&entry);
  CHECK(network_vr_hook_entry_size()==64,"the entry is 64 bytes: %d",(int)network_vr_hook_entry_size());
  CHECK(network_vr_hook_unpack(&entry,&back),"taken back");
  CHECK(entry.player_index==1 && TEST_FLAG(entry.flags,_distributed_vr_hook_right_hand_bit) && back.reels,"whose, which hand");
  CHECK(back.state==hook.state && back.kind==hook.kind && back.object_index==hook.object_index && back.node_index==1 &&
   back.shots==7 && fabsf(back.slack-0.5f)<0.01f && back.way==1.0f,"what it does");
  CHECK(back.claw.x==0.25f && fabsf(back.normal.i+1.0f)<1e-3f,"where");
  CHECK(back.bend_count==2 && fabsf(back.bends[0].x+5.0f)<1e-3f && fabsf(back.bends[0].z-9.0f)<1e-3f &&
   fabsf(back.bends[1].x-2.0f)<1e-3f,"its bends: %d %f",back.bend_count,back.bends[0].x);
 } else CASE("rules") {
  struct network_vr_hook hook;
  world();
  own_hook=1;
  CHECK(network_vr_hook_served(TRUE,TRUE),"auto: in co-op, its host's own on");
  CHECK(!network_vr_hook_served(TRUE,FALSE),"auto: not in another game");
  CHECK(!network_vr_hook_served(FALSE,TRUE),"never but on a VR server");
  dedicated=1;CHECK(!network_vr_hook_served(TRUE,TRUE),"auto: not on a dedicated server");dedicated=0;
  own_hook=0;CHECK(!network_vr_hook_served(TRUE,TRUE),"auto: not with its host's own off");
  served="on";CHECK(network_vr_hook_served(TRUE,FALSE),"on");
  CHECK(!network_vr_hook_served(FALSE,FALSE),"on, but on a normal server");
  own_hook=1;served="off";CHECK(!network_vr_hook_served(TRUE,TRUE),"off");
  CHECK(network_vr_hook_rules(),"both bits");
  game.cooperative_flags=FLAG(_network_game_port_vr_hook_bit);CHECK(!network_vr_hook_rules(),"no VR server");
  game.cooperative_flags=FLAG(_network_game_port_vr_rules_bit);CHECK(!network_vr_hook_rules(),"a VR server without it");
  hook=on_wall(1.0f);tell(&hook,0);
  CHECK(!holds(0) && !sent_down[1] && !network_vr_hook_any,"nothing taken there");
 } else CASE("bite") {
  struct network_vr_hook hook,none;short i;boolean hangs;
  world();hook=on_wall(1.0f);tell(&hook,0);
  CHECK(holds(0),"a bite in the wall, in sight and reach");
  CHECK(sent_down[1]==1 && sent_down[3]==1 && !sent_down[2] && !sent_down[4],"told to those who see the player, not back");
  CHECK(network_vr_hook_flying(1,OBJECT(1),&hangs) && hangs,"and hangs by it");
  /* one after another: the hand's next no nearer than a hook can be fired */
  memset(&none,0,sizeof(none));none.object_index=NONE;tell(&none,0);CHECK(!holds(0),"let go");
  tell(&hook,0);CHECK(!holds(0),"too soon after the last");
  now+=NETWORK_VR_HOOK_APART;tell(&hook,0);CHECK(holds(0),"then taken");
  /* a claw that holds stays where it was taken: a hair further a word, never a wall further */
  world();hook=on_wall(1.0f);tell(&hook,0);
  for (i=0;i<100;i++)
  {
   real_point3d place;
   hook.claw.x+=0.04f;hook.normal.k=1.0f;hook.normal.i=0.0f;tell(&hook,0);
   network_vr_hook_place(&network_vr_hooks[1].lines[0].hook,&place);
   CHECK(!holds(0) || (place.x==5.0f && network_vr_hooks[1].lines[0].hook.normal.k==0.0f),"word %d has it at %f",i,place.x);
  }
  CHECK(!holds(0) && !network_vr_hook_get(player_data[1].unit_index?(0x1234L<<16)|1:0,0),"and once out of it, no more a hold");
  world();hook=on_thing(3,_network_vr_hook_object);tell(&hook,0);CHECK(holds(0),"in a vehicle");
  for (i=0;i<100;i++)
  {
   things[3].object.object.position.x-=0.1f;things[3].object.object.bounding_sphere_center.x-=0.1f;
   tell(&hook,0);CHECK(holds(0),"it moves, the claw in it: word %d",i);
  }
  for (i=0;i<100;i++)
  {
   hook.claw.z+=0.04f;tell(&hook,0);
   CHECK(!holds(0) || network_vr_hooks[1].lines[0].hook.claw.z==0.0f,"and does not climb off it: %f",network_vr_hooks[1].lines[0].hook.claw.z);
  }
  CHECK(!holds(0),"told far from it, it is let go");
  /* nothing there: given back after so many words, and shown to no one */
  world();hook=on_wall(1.0f);hook.claw.x=2.0f;
  for (i=1;i<NETWORK_VR_HOOK_TRIES;i++) tell(&hook,0);
  CHECK(!holds(0) && !sent_down[1] && !sent_down[2],"in the air: not taken, nor told");
  tell(&hook,0);
  CHECK(!holds(0) && !sent_down[1] && sent_down[2]==1,"given back to its machine");
  {
   struct distributed_vr_hook_message *back=(struct distributed_vr_hook_message *)last_down[2];
   CHECK(back->entries[0].state==_network_vr_hook_none && back->entries[0].player_index==1 && back->entries[0].shots==7,"as none, of that shot");
  }
  CHECK(!network_vr_hook_flying(1,OBJECT(1),&hangs),"and no further than a jump");
  world();poses[1].off_slot=1;hook=on_wall(1.0f);tell(&hook,0);CHECK(!holds(0),"a hand with a weapon in it");
  world();tell(&hook,1);CHECK(!holds(1),"the weapon's own hand");
  poses[1].flags|=FLAG(_network_vr_pose_bare_bit);tell(&hook,1);CHECK(holds(1),"bare, it may");
  world();posed[1]=FALSE;tell(&hook,0);CHECK(!holds(0),"no pose");
  world();things[1].object.object.damage_flags=FLAG(_object_dead_bit);tell(&hook,0);CHECK(!holds(0),"the dead");
  world();things[1].object.object.parent_object_index=OBJECT(3);tell(&hook,0);CHECK(!holds(0),"in a seat");
  world();things[1].object.object.position.x=4.5f-NETWORK_VR_HOOK_REACH;tell(&hook,0);CHECK(!holds(0),"further than it reaches");
  /* behind the wall */
  world();hook=on_thing(3,_network_vr_hook_object);
  tell(&hook,0);CHECK(holds(0),"a vehicle this side of it");
  world();things[3].object.object.position.x=7.0f;things[3].object.object.bounding_sphere_center.x=7.0f;
  tell(&hook,0);CHECK(!holds(0),"one behind it");
  world();hook.claw.z=2.0f;tell(&hook,0);CHECK(!holds(0),"a place that is not on it");
  world();hook=on_thing(3,_network_vr_hook_item);tell(&hook,0);CHECK(!holds(0),"a vehicle that is no item");
  world();hook=on_thing(1,_network_vr_hook_foe);tell(&hook,0);CHECK(!holds(0),"the player themselves");
 } else CASE("untrusted") {
  struct network_vr_hook hook;struct distributed_vr_hook entry,two[3];short i;
  union { real number; unsigned long bits; } odd;
  odd.bits=0x7FC00000UL;
#define REFUSED(change, what) world();hook=on_wall(1.0f);network_vr_hook_pack(1,0,&hook,&entry);change;now++; \
  network_vr_hook_handle_up(2,now,&entry,1);CHECK(network_vr_hooks[1].lines[0].time==NONE,what)
  world();hook=on_wall(1.0f);network_vr_hook_pack(1,0,&hook,&entry);now++;
  network_vr_hook_handle_up(3,now,&entry,1);CHECK(!network_vr_hook_any,"another machine's player");
  network_vr_hook_handle_up(2,now+NETWORK_VR_HOOK_AHEAD+1,&entry,1);CHECK(!network_vr_hook_any,"far ahead of the host's clock");
  two[0]=two[1]=two[2]=entry;network_vr_hook_handle_up(2,now,two,3);CHECK(!network_vr_hook_any,"three hands");
  network_vr_hook_handle_up(2,now,&entry,1);CHECK(holds(0),"else taken");
  hook.reels=TRUE;network_vr_hook_pack(1,0,&hook,&entry);
  network_vr_hook_handle_up(2,now+1,&entry,1);CHECK(!network_vr_hooks[1].lines[0].hook.reels && sent_down[1]==1,"one a tick");
  now++;network_vr_hook_handle_up(2,now-1,&entry,1);CHECK(!network_vr_hooks[1].lines[0].hook.reels,"one older than the last");
  REFUSED(entry.player_index=200,"no such player");
  REFUSED(entry.state=9,"no such state");
  REFUSED(entry.kind=9,"no such kind");
  REFUSED(entry.flags=0x40,"an unknown flag");
  REFUSED(entry.bend_count=NETWORK_VR_HOOK_BENDS+1,"too many bends");
  REFUSED(entry.claw.y=odd.number,"a place that is no number");
  REFUSED(entry.claw.y=1.0e30f,"a place out of the world");
  REFUSED(entry.kind=_network_vr_hook_nothing,"holding nothing");
  for (i=0;i<4;i++)
  {
   world();hook=on_thing(3,_network_vr_hook_object);network_vr_hook_pack(1,0,&hook,&entry);
   if (i==0) entry.node_index=30000; else if (i==1) entry.node_index=-1; else if (i==2) entry.object_index=0x7FFFFFFF; else gone[3]=TRUE;
   now++;network_vr_hook_handle_up(2,now,&entry,1);CHECK(!holds(0),"a thing or a node that is not: %d",i);
  }
 } else CASE("bound") {
  struct network_vr_hook hook;boolean hangs;
  world();CHECK(!network_vr_hook_flying(1,OBJECT(1),&hangs) && !hangs,"none");
  hook=on_wall(1.0f);tell(&hook,0);
  CHECK(network_vr_hook_flying(1,OBJECT(1),&hangs) && hangs,"on the rope");
  things[1].object.object.position.z=1.0f+NETWORK_VR_HOOK_OVER+0.1f;
  CHECK(network_vr_hook_flying(1,OBJECT(1),&hangs) && !hangs,"nothing holds them up over the claw");
  things[1].object.object.position.z=0.0f;now+=NETWORK_VR_HOOK_TICKS+1;
  CHECK(network_vr_hook_flying(1,OBJECT(1),&hangs) && !hangs,"no word any more: flying off it, held by nothing");
  world();tell(&hook,0);things[1].object.object.position.y=NETWORK_VR_HOOK_LONGEST+2.0f;
  CHECK(!network_vr_hook_flying(1,OBJECT(1),&hangs) && !holds(0),"further than the rope is long: it holds no more");
  world();hook=on_thing(4,_network_vr_hook_item);tell(&hook,0);
  CHECK(holds(0) && !network_vr_hook_flying(1,OBJECT(1),&hangs) && !hangs,"an item takes no one anywhere");
  world();hook=on_wall(1.0f);hook.claw.x=2.0f;tell(&hook,0);
  CHECK(!network_vr_hook_flying(1,OBJECT(1),&hangs),"a bite not taken: nowhere");
  world();hook=on_wall(1.0f);tell(&hook,0);network_vr_hook_flying(1,OBJECT(1),&hangs);
  things[1].object.object.damage_flags=FLAG(_object_dead_bit);
  CHECK(!network_vr_hook_flying(1,OBJECT(1),&hangs),"nor the dead");
  things[1].object.object.damage_flags=0;CHECK(!network_vr_hook_flying(1,OBJECT(1),&hangs),"nor their next life");
 } else CASE("item") {
  struct network_vr_hook hook;struct biped_physics physics;
  world();memset(&physics,0,sizeof(physics));physics.biped_index=OBJECT(1);physics.position=things[1].object.object.position;
  hook=on_thing(4,_network_vr_hook_item);things[4].item.item.flags=FLAG(_item_does_not_accelerate_bit);tell(&hook,0);
  network_vr_hook_biped_prepare(&physics);
  CHECK(accelerations==1 && accelerated.i<0.0f && accelerated.k>0.0f && magnitude3d(&accelerated)<0.2f && !things[4].item.item.flags,
   "it comes: %f %f",accelerated.i,accelerated.k);
  things[4].object.object.position=physics.position;things[4].object.object.position.x+=0.1f;things[4].object.object.position.z=0.35f;
  network_vr_hook_biped_prepare(&physics);CHECK(accelerations==1,"no nearer than so far");
  things[4].object.object.position.x=3.0f;things[4].object.object.parent_object_index=OBJECT(2);
  network_vr_hook_biped_prepare(&physics);CHECK(accelerations==1 && !holds(0),"not from who took it");
  world();things[4].object.object.parent_object_index=OBJECT(2);tell(&hook,0);CHECK(!holds(0),"nor bitten there");
  world();accelerations=0;tell(&hook,0);things[4].object.object.position.x=NETWORK_VR_HOOK_LONGEST-0.5f;
  network_vr_hook_biped_prepare(&physics);CHECK(accelerations==1 && holds(0),"as far as a cable is long");
  things[4].object.object.position.x=NETWORK_VR_HOOK_LONGEST+0.5f;
  network_vr_hook_biped_prepare(&physics);CHECK(accelerations==1 && !holds(0),"no further");
 } else CASE("foe") {
  struct network_vr_hook hook;struct biped_physics physics;
  world();memset(&physics,0,sizeof(physics));physics.biped_index=OBJECT(1);physics.position=things[1].object.object.position;
  hook=on_thing(2,_network_vr_hook_foe);tell(&hook,0);CHECK(holds(0),"a foe holds");
  foe_share=1.0f;draws=0;network_vr_hook_biped_prepare(&physics);CHECK(draws==1&&drawn_index==OBJECT(2),"the light one comes");
  foe_share=0.0f;network_vr_hook_biped_prepare(&physics);CHECK(draws==1,"the heavy one does not");
  foe_share=1.0f;things[2].object.object.bounding_sphere_center.x=NETWORK_VR_HOOK_LONGEST+5.0f;
  network_vr_hook_biped_prepare(&physics);CHECK(draws==1,"nor one further than any cable");
  world();network_vr_hook_biped_prepare(&physics);CHECK(draws==1,"nor with no hook in it");
 } else CASE("land") {
  struct network_vr_hook hook,none;struct biped_physics physics;boolean hangs;short i;
  world();memset(&physics,0,sizeof(physics));physics.biped_index=OBJECT(1);physics.landing_velocity=1.0f;
  network_vr_hook_biped_land(&physics);CHECK(physics.landing_velocity==1.0f,"a fall of the player's own is the game's");
  hook=on_wall(1.0f);tell(&hook,0);network_vr_hook_flying(1,OBJECT(1),&hangs);
  memset(&none,0,sizeof(none));none.object_index=NONE;tell(&none,0);
  physics.out_flags=FLAG(_biped_physics_out_airborne_bit);
  for (i=0;i<200;i++) network_vr_hook_biped_land(&physics);
  physics.landing_velocity=1.0f;physics.out_flags=0;network_vr_hook_biped_land(&physics);
  CHECK(physics.landing_velocity>0.0f && physics.landing_velocity<5.0f/30.0f,"off the hook it does no harm: %f",physics.landing_velocity);
  for (i=0;i<NETWORK_VR_HOOK_SOFT_TICKS;i++) network_vr_hook_biped_land(&physics);
  physics.landing_velocity=1.0f;network_vr_hook_biped_land(&physics);
  CHECK(physics.landing_velocity==1.0f,"till they have stood a second");
  /* off a foe's vehicle in the air (vr_board.c), no rope thrown, in a game with none: soft, and no leave to fly */
  world();game.cooperative_flags=FLAG(_network_game_port_vr_rules_bit);network_vr_hook_lands_softly(OBJECT(1));
  CHECK(!network_vr_hook_flying(1,OBJECT(1),&hangs) && !hangs,"no faster than on foot");
  physics.landing_velocity=1.0f;network_vr_hook_biped_land(&physics);CHECK(physics.landing_velocity<5.0f/30.0f,"no harm off a vehicle: %f",physics.landing_velocity);
  for (i=0;i<NETWORK_VR_HOOK_SOFT_TICKS;i++) network_vr_hook_biped_land(&physics);
  physics.landing_velocity=1.0f;network_vr_hook_biped_land(&physics);CHECK(physics.landing_velocity==1.0f,"for a second");
  network_vr_hook_lands_softly(OBJECT(1));network_vr_hook_forget(1);
  physics.landing_velocity=1.0f;network_vr_hook_biped_land(&physics);CHECK(physics.landing_velocity==1.0f,"not after a seat");
  world();hook=on_wall(1.0f);tell(&hook,0);CHECK(network_vr_hook_held(OBJECT(1),0)==NONE,"a wall is no thing held");
  world();hook=on_thing(3,_network_vr_hook_object);tell(&hook,0);CHECK(network_vr_hook_held(OBJECT(1),0)==OBJECT(3) && network_vr_hook_held(OBJECT(1),1)==NONE,"the vehicle at the rope's end");
  world();hook=on_wall(1.0f);tell(&hook,0);network_vr_hook_flying(1,OBJECT(1),&hangs);physics.landing_velocity=0.0f;
  physics.new_position.z=2.0f;physics.new_velocity.k=-0.5f;network_vr_hook_biped_land(&physics);
  CHECK(physics.new_velocity.k>-0.34f,"nor kills in the air");
  physics.new_position.x=-60.0f;physics.new_velocity.k=-0.5f;network_vr_hook_biped_land(&physics);
  CHECK(physics.new_velocity.k==-0.5f,"but a pit does");
  physics.new_position.x=-80.0f;physics.new_velocity.k=-0.5f;network_vr_hook_biped_land(&physics);
  CHECK(physics.new_velocity.k==-0.5f,"but a pit does");
  network_vr_hooks[1].soft=5;physics.biped_index=OBJECT(2);physics.landing_velocity=1.0f;network_vr_hook_biped_land(&physics);
  CHECK(physics.landing_velocity==1.0f,"another's fall is their own");
 } else CASE("checkpoint") {
  /* the clock back and forth in one tick: neither the bite nor the landing it spares is kept */
  struct network_vr_hook hook;struct biped_physics physics;boolean hangs;
  world();memset(&physics,0,sizeof(physics));physics.biped_index=OBJECT(1);
  hook=on_wall(1.0f);tell(&hook,0);CHECK(network_vr_hook_flying(1,OBJECT(1),&hangs),"it flies");
  distributed_restore_checkpoint();
  CHECK(!holds(0) && !network_vr_hook_flying(1,OBJECT(1),&hangs) && own_checkpoints==1 && own_boardings==1 && own_lunges==1 && own_flung==1,"the hook let go, the player's own too");
  physics.landing_velocity=1.0f;network_vr_hook_biped_land(&physics);CHECK(physics.landing_velocity==1.0f,"and a fall is one");
  tell(&hook,0);CHECK(holds(0),"a bite after it is taken");
 } else CASE("send") {
  struct network_vr_hook hooks[2];short i;
  world();memset(local,0,sizeof(local));local[1]=TRUE;connection=_game_connection_network_client;
  memset(hooks,0,sizeof(hooks));hooks[0].object_index=hooks[1].object_index=NONE;
  network_vr_hook_send((0x1234L<<16)|1,hooks);CHECK(!sent_up,"none out: no word");
  hooks[0]=on_wall(1.0f);now++;
  network_vr_hook_send((0x1234L<<16)|1,hooks);network_vr_hook_send((0x1234L<<16)|1,hooks);
  CHECK(sent_up==1 && up_count==1,"one a tick, of the hand it is of: %d %d",sent_up,up_count);
  hooks[1]=on_wall(2.0f);now++;network_vr_hook_send((0x1234L<<16)|1,hooks);CHECK(up_count==2,"both");
  memset(hooks,0,sizeof(hooks));hooks[0].object_index=hooks[1].object_index=NONE;sent_up=0;
  for (i=0;i<20;i++) { now++;network_vr_hook_send((0x1234L<<16)|1,hooks); }
  CHECK(sent_up==NETWORK_VR_HOOK_LAST_WORDS,"in: told a few times: %d",sent_up);
  game.cooperative_flags=FLAG(_network_game_port_vr_rules_bit);hooks[0]=on_wall(1.0f);now++;sent_up=0;
  network_vr_hook_send((0x1234L<<16)|1,hooks);CHECK(!sent_up,"nothing to a server without it");
  world();now++;network_vr_hook_send(0x1234L<<16,hooks);
  CHECK(!sent_up && !sent_down[1],"the host's own, whom no one sees");
  sees[1][0]=TRUE;now++;network_vr_hook_send(0x1234L<<16,hooks);CHECK(sent_down[1]==1 && !sent_down[2],"... and one does");
 } else CASE("down") {
  struct network_vr_hook hook;struct network_vr_hook const *seen;struct distributed_vr_hook entry;real_point3d place;
  world();memset(local,0,sizeof(local));local[2]=TRUE;connection=_game_connection_network_client;
  hook=on_thing(3,_network_vr_hook_object);network_vr_hook_pack(1,0,&hook,&entry);
  network_vr_hook_handle_down(now,&entry,1);
  seen=network_vr_hook_get((0x1234L<<16)|1,0);
  CHECK(seen && seen->state==_network_vr_hook_holds && network_vr_hook_place(seen,&place) && place.x==3.0f,"another's, seen");
  things[3].object.object.position.x=4.0f;CHECK(network_vr_hook_place(seen,&place) && place.x==4.0f,"where the thing goes");
  CHECK(!network_vr_hook_get((0x1234L<<16)|1,1),"the other hand's none");
  now+=NETWORK_VR_HOOK_TICKS+1;CHECK(!network_vr_hook_get((0x1234L<<16)|1,0),"not heard of: gone");
  network_vr_hook_pack(2,1,&hook,&entry);network_vr_hook_handle_down(now,&entry,1);
  CHECK(refused_hand==NONE,"a hold of one's own from the host means nothing");
  memset(&hook,0,sizeof(hook));hook.shots=9;hook.object_index=NONE;network_vr_hook_pack(2,1,&hook,&entry);
  network_vr_hook_handle_down(now,&entry,1);CHECK(refused_hand==1 && refused_shots==9,"given back: it lets go");
  world();memset(local,0,sizeof(local));connection=_game_connection_network_client;game.cooperative_flags=0;
  hook=on_wall(1.0f);network_vr_hook_pack(1,0,&hook,&entry);network_vr_hook_handle_down(now,&entry,1);
  CHECK(!network_vr_hook_any,"nothing on another server");
 }
 return 0;
}
