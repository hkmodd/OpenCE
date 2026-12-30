#include "harness.h"
#include <math.h>
typedef unsigned short word;
#include "enums.inc"
/* A client's fist and blade in a VR server's co-op (port/linux/game/network_vr_blow.c):
its wire, which blows the host deals and how hard, and which it refuses. Player 0
is the host's, 1 machine 2's, 2 machine 3's; unit i is player i's, thing 3 a foe,
4 a vehicle, 5 a door, 6 a rifle; a wall stands at x 5. */
typedef word message_header;
#define MAXIMUM_TRACKED_PLAYERS 16
#define csmemcpy memcpy
#define csmemset memset
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define CEILING(n,ceiling) ((n)>(ceiling)?(ceiling):(n))
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : CEILING((n),(ceiling)))
#define TICKS_PER_SECOND 30
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
enum { VR_HAND_LEFT, VR_HAND_RIGHT };
static short connection = _game_connection_network_server;
static long now = 100;
static boolean vr_rules = TRUE;
static real infected = 1.0f;
static long game_time_get(void){return now;}
static short game_connection(void){return connection;}
static boolean network_vr_server(void){return vr_rules;}
#define distributed_object_index_valid(index) ((index) != NONE && (index) >> 16)
static real infection_melee_multiplier(long unit_index){(void)unit_index;return infected;}
static boolean zombie;
static boolean infection_unit_is_zombie(long unit_index){(void)unit_index;return zombie || infected != 1.0f;}
static boolean hull;
static boolean infection_melee_rider_visible(long unit_index,long object_index,real_vector3d const *way){(void)unit_index;(void)object_index;(void)way;return !hull;}
static boolean game_team_is_enemy(short a, short b){return a!=b;}
static char said[256];
#include <stdarg.h>
#include <stdio.h>
void platform_log(char const *format, ...){va_list list;va_start(list,format);vsnprintf(said,sizeof(said),format,list);va_end(list);}
static long const owner[3] = { 0, 2, 3 };
static long distributed_player_from_byte(byte player_index){return player_index < 3 ? (0x1234L << 16) | player_index : NONE;}
static boolean distributed_machine_has_player(long machine, short player){return player >= 0 && player < 3 && owner[player] == machine;}
static int sent, sent_type, sent_to;
static byte last_message[256];
static void distributed_send(void *message, byte type, short count, word size, short destination)
{
 CHECK(count==1,"one blow a message");
 sent++;sent_type=type;sent_to=destination;memcpy(last_message,message,size);
}
enum { _object_type_biped, _object_type_vehicle, _object_type_weapon, _object_type_machine };
#define _object_mask_biped FLAG(_object_type_biped)
#define _object_mask_vehicle FLAG(_object_type_vehicle)
#define _object_mask_machine FLAG(_object_type_machine)
enum { _object_dead_bit };
enum { _damage_area_of_effect_bit };
struct object_header { short type; long parent_object_index; word damage_flags; short owner_team_index; long location; real_point3d position;
 real_point3d bounding_sphere_center; real bounding_sphere_radius; real_vector3d translational_velocity, forward; };
struct object_datum { long definition_index; struct object_header object; };
struct unit_datum { long definition_index; struct object_header object; struct { long player_index; short current_weapon_index; } unit; struct { short airborne_ticks; } biped; };
#define weapon_datum object_datum
#define OBJECT(i) ((0x2222L << 16) | (i))
static struct unit_datum things[7];
static boolean gone[7];
static struct player_datum { long unit_index; } player_data[3];
static struct player_datum *distributed_player(short player){return player >= 0 && player < 3 ? &player_data[player] : NULL;}
static void *object_try_and_get(long index){short i=(short)DATUM_INDEX_TO_ABSOLUTE_INDEX(index);
 return index != NONE && ((index >> 16) == 0x2222 || !(index >> 16)) && i >= 0 && i < 7 && !gone[i] ? (void *)&things[i] : NULL;}
static void *there(long index){void *object=object_try_and_get(index);CHECK(object,"object %lx asked for, and gone",index);return object;}
#define object_get(i) ((struct object_datum *)there(i))
#define unit_get(i) ((struct unit_datum *)there(i))
#define biped_get(i) unit_get(i)
#define weapon_get(i) ((struct weapon_datum *)there(i))
#define unit_try_and_get(i) ((struct unit_datum *)object_try_and_get(i))
static void *object_try_and_get_and_verify_type(long index, unsigned long types)
{
 struct object_datum *object = object_try_and_get(index);
 return object && TEST_FLAG(types,object->object.type) ? object : NULL;
}
struct game_globals_player_information { real run_forward_speed; };
static struct { struct game_globals_player_information player_information; } globals = { { 2.25f } };
#define scenario_get_game_globals() (&globals)
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (block)
static void object_get_origin(long index, real_point3d *at){*at=object_get(index)->object.position;}
/* weapons: the sword 40, else the rifle */
static boolean sword, second;
static long unit_inventory_get_weapon(long unit, short slot){(void)unit;(void)slot;return OBJECT(6);}
static boolean energy_sword_is(long weapon){return weapon==OBJECT(6) ? sword : weapon==OBJECT(5) && second;}
static long dual_wield_weapon(long unit){(void)unit;return second ? OBJECT(5) : NONE;}
static struct { struct { struct { long index; } melee_attack_damage; } weapon; } weapon_definition = { { { 77 } } };
static struct { struct { struct { long index; } melee_damage; } unit; } unit_definition = { { { 78 } } };
#define weapon_definition_get(i) ((void)(i), &weapon_definition)
#define unit_definition_get(i) ((void)(i), &unit_definition)
#define unit_unarmed_melee_damage(unit) (78)
#define unit_fist_melee_damage() (79)
static struct { struct { real acceleration_scale; } object; } object_definition = { { 0.5f } };
#define object_definition_get(i) ((void)(i), &object_definition)
/* what is dealt */
struct damage_data { long definition; unsigned long flags; long location, owner_object_index, owner_player_index; short owner_team_index, material_type;
 real_point3d origin, epicenter; real_vector3d direction; real multiplier, scale; };
static void damage_data_new(struct damage_data *damage, long index){memset(damage,0,sizeof(*damage));damage->definition=index;damage->material_type=NONE;damage->multiplier=damage->scale=1.0f;}
static int blows, shoves, doors, throws, sends, dealing, dies_at;
static real hurt;
static struct damage_data last;
static real_vector3d shoved, thrown;
static boolean thrown_foe;
void network_damage_vr_dealing(boolean on){dealing=on;}
static int ridden;static real ridden_blows;
/* (after its damage: a driver whom it killed is off by that) */
static void vr_board_struck(long unit, long object, real strength){(void)unit;CHECK(!dealing && blows && object==OBJECT(3),"once dealt");ridden++;ridden_blows+=strength;}
static void object_cause_damage(struct damage_data *damage, long object, short a, short b, short c, void *d)
{
 (void)a;(void)b;(void)c;(void)d;
 CHECK(dealing && object==OBJECT(3),"dealt as the VR's own, to what was struck");
 blows++;hurt+=damage->multiplier;last=*damage;
 if (dies_at && blows==dies_at) gone[3]=TRUE;
}
static void vehicle_accelerate(long object, real_vector3d const *by){(void)object;shoves++;shoved=*by;}
static void machine_try_to_open_with_damage(long object){(void)object;doors++;}
static void vr_flung_by_fist(long unit, long object, long damage, real_vector3d const *punch, boolean foe)
{
 (void)unit;(void)object;(void)damage;throws++;thrown=*punch;thrown_foe=foe;
}
static void vr_flung_by_blade(long object, real_vector3d const *way){(void)object;(void)way;sends++;}
static int panes;static short broken;
static void breakable_surface_damage(short pane, struct damage_data *damage, long surface){CHECK(surface==9 && damage->material_type==31,"the pane's own");panes++;broken=pane;}
static real_point3d *point_from_line3d(real_point3d const *p, real_vector3d const *v, real t, real_point3d *result)
{
 result->x=v->i*t+p->x;result->y=v->j*t+p->y;result->z=v->k*t+p->z;return result;
}
static real_vector3d *scale_vector3d(real_vector3d const *a, real c, real_vector3d *result)
{
 result->i=c*a->i;result->j=c*a->j;result->k=c*a->k;return result;
}
static real magnitude3d(real_vector3d const *v){return (real)sqrt(v->i*v->i+v->j*v->j+v->k*v->k);}
static real normalize3d(real_vector3d *v){real l=magnitude3d(v);if(l>0.0f){v->i/=l;v->j/=l;v->k/=l;}return l;}
enum { _collision_result_structure = 2, _collision_result_object = 3 };
#define _collision_test_objects_all_types_flags 0x10000UL
struct collision_result { short type, material_type; long object_index; word flags; real_point3d point; long surface_index; short breakable_surface_index; };
/* a wall at x 5, no pane at 0.4 (whole here or not) unless asked for; and what nobody sees at 0.3 */
static int traces;static boolean glass, unseen, grate;
static boolean collision_test_vector(unsigned long flags, real_point3d const *p, real_vector3d const *v, long ignored, struct collision_result *result)
{
 real reached=p->x+v->i;
 (void)ignored;result->type=NONE;traces++;
 if (flags & _collision_test_objects_all_types_flags) { result->type=_collision_result_object;result->object_index=OBJECT(3);result->material_type=30;return TRUE; }
 result->type=_collision_result_structure;result->flags=0;result->point=*p;
 if (grate && p->x<0.3f && reached>=0.3f && !TEST_FLAG(flags,_collision_test_ignore_two_sided_surfaces_bit)) return TRUE;
 if (unseen && p->x<0.3f && reached>=0.3f && !TEST_FLAG(flags,_collision_test_ignore_invisible_surfaces_bit)) return TRUE;
 if (glass && p->x<0.4f && reached>=0.4f && !TEST_FLAG(flags,_collision_test_ignore_breakable_surfaces_bit))
 {
  result->flags=FLAG(3);result->point.x=0.4f;result->surface_index=9;result->breakable_surface_index=4;result->material_type=31;return TRUE;
 }
 return p->x < 5.0f && reached >= 5.0f;
}
static struct network_vr_pose poses[3];static boolean posed[3];
static struct network_vr_pose const *network_vr_pose_get(long player)
{
 short i=(short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player);
 return posed[i] ? &poses[i] : NULL;
}
#include "under_test.inc"

static void world(void)
{
 short i;
 memset(things,0,sizeof(things));memset(gone,0,sizeof(gone));memset(poses,0,sizeof(poses));
 for (i=0;i<7;i++)
 {
  struct object_header *object=&things[i].object;
  object->type=i<4?_object_type_biped:i==4?_object_type_vehicle:i==5?_object_type_machine:_object_type_weapon;
  object->parent_object_index=NONE;object->bounding_sphere_radius=0.2f;object->owner_team_index=i<3?1:2;
  object->position.x=i<3?0.0f:0.5f;object->position.y=i==1||i>2?0.0f:9.0f;object->bounding_sphere_center=object->position;
  things[i].unit.player_index=NONE;
  if (i<3)
  {
   things[i].unit.player_index=(0x1234L<<16)|i;player_data[i].unit_index=OBJECT(i);
   posed[i]=TRUE;poses[i].head.k=0.2f;poses[i].hands[0].i=poses[i].hands[1].i=0.2f;
   poses[i].flags=FLAG(_network_vr_pose_left_hand_bit)|FLAG(_network_vr_pose_right_hand_bit);things[i].object.forward.i=1.0f;
  }
 }
 connection=_game_connection_network_server;now=100;vr_rules=TRUE;infected=1.0f;zombie=FALSE;hull=FALSE;sword=second=FALSE;
 blows=shoves=doors=throws=sends=sent=dies_at=panes=traces=0;glass=unseen=grate=FALSE;hurt=0.0f;said[0]=0;
 network_vr_blow_reset();
}
#define METRE (1.0f / (3.048f * 30.0f))
/* player 1's machine tells of a blow; what the host hears of it */
static struct network_vr_blow fist(short object, real speed)
{
 struct network_vr_blow blow;
 memset(&blow,0,sizeof(blow));blow.hand=VR_HAND_LEFT;blow.object_index=OBJECT(object);blow.place.i=-0.1f;blow.way.i=speed*METRE;
 return blow;
}
static struct network_vr_blow blade(real share)
{
 struct network_vr_blow blow=fist(3,5.0f);
 blow.blade=TRUE;blow.hand=VR_HAND_RIGHT;blow.share=share;blow.way.i=0.0f;blow.way.j=1.0f;
 return blow;
}
static struct distributed_vr_blow told(struct network_vr_blow const *blow)
{
 short was=connection;
 connection=_game_connection_network_client;
 network_vr_blow_send(OBJECT(1),blow);
 connection=was;
 return ((struct distributed_vr_blow_message *)last_message)->entry;
}
static void tell(struct network_vr_blow blow)
{
 struct distributed_vr_blow entry=told(&blow);
 network_vr_blow_handle(2,&entry,1,TRUE);
}
#define REFUSED(why) CHECK(!panes && !blows && !shoves && !doors && !throws && !sends && strstr(said,why),"refused (%s): %s",why,said)

int main(int argc,char **argv)
{
 const char *case_name=argc>1?argv[1]:"";
 world();
 CASE("wire") {
  struct network_vr_blow blow=fist(3,7.0f);struct distributed_vr_blow entry;
  CHECK(network_vr_blow_entry_size()==20,"20 bytes: %d",(int)network_vr_blow_entry_size());
  entry=told(&blow);
  CHECK(sent==1 && sent_type==_distributed_message_vr_blow && sent_to==_distributed_to_host_reliably,"to the host, reliably");
  CHECK(entry.player_index==1 && entry.object_index==OBJECT(3) && !entry.flags,"whose, at what, the left fist");
  blow=fist(3,40.0f);entry=told(&blow);
  CHECK(fabsf(entry.way.i/16384.0f-VR_FIST_MOST*METRE)<0.001f,"no arm is faster, says the client: %d",entry.way.i);
  tell(blow);
  CHECK(fabsf(magnitude3d(&thrown)-VR_FIST_MOST)<0.05f,"no arm is faster: %f",magnitude3d(&thrown));
  blow=blade(5.0f);entry=told(&blow);
  CHECK(entry.share==128 && entry.flags==3,"the lunge's two are the most, of the right hand's blade: %d %d",entry.share,entry.flags);
  world();network_vr_blow_send(OBJECT(1),&blow);CHECK(!sent,"a host tells no one");
  connection=_game_connection_network_client;
  CHECK(network_vr_blow_asks(),"a client asks");
  vr_rules=FALSE;CHECK(!network_vr_blow_asks(),"nor on a normal server");network_vr_blow_send(OBJECT(1),&blow);
  CHECK(!sent,"and tells nothing there");
 }
 CASE("fist") {
  tell(fist(3,7.0f));
  CHECK(blows==1 && throws==1 && thrown_foe && !sends && !dealing,"one blow, and the foe thrown: %s",said);
  CHECK(fabsf(hurt-vr_fist_damage(vr_fist_strength(7.0f)))<0.05f && fabsf(thrown.i-7.0f)<0.05f,"as hard as it was fast: %f",hurt);
  CHECK(ridden==1 && fabsf(ridden_blows-hurt)<0.001f,"and told to their ride: %d",ridden);
  CHECK(last.definition==79 && last.scale==0.0f && last.owner_object_index==OBJECT(1) && last.owner_player_index==((0x1234L<<16)|1) &&
   last.material_type==30 && last.direction.i>0.0f,"its player's, by what they hold, where it met the foe");
  /* at another player who lives: a part of what they have; at a zombie's hand: by its skull */
  world();ridden_blows=0.0f;things[3].unit.player_index=(0x1234L<<16)|2;tell(fist(3,7.0f));CHECK(blows==1 && hurt==1.5f && ridden_blows==1.5f,"a player: %f",hurt);
  world();things[3].unit.player_index=(0x1234L<<16)|2;tell(fist(3,2.5f));CHECK(blows==1 && hurt<1.0f && hurt>0.7f,"by its speed: %f",hurt);
  world();things[3].unit.player_index=(0x1234L<<16)|2;infected=20.0f;tell(fist(3,7.0f));CHECK(hurt==30.0f && last.definition==77,"a zombie's, its skull's: %f",hurt);
  world();things[3].unit.player_index=(0x1234L<<16)|2;zombie=TRUE;tell(fist(3,7.0f));CHECK(last.definition==77,"... at the skull's own damage too");
  world();things[3].object.parent_object_index=OBJECT(4);infected=20.0f;hull=TRUE;tell(fist(3,7.0f));REFUSED("a rider behind the hull");
  world();things[3].object.parent_object_index=OBJECT(4);hull=TRUE;tell(fist(3,7.0f));CHECK(blows==1,"(who is none is not asked)");
  things[3].object.parent_object_index=NONE;
  world();tell(fist(3,3.0f));CHECK(blows==1 && hurt<vr_fist_damage(1.0f),"a soft one hurts less: %f",hurt);
  /* by its player's own speed ahead, as the host's own fist is */
  world();things[1].object.translational_velocity.i=2.25f/60.0f;tell(fist(3,7.0f));CHECK(fabsf(last.scale-0.5f)<0.001f,"half the run: %f",last.scale);
  world();things[1].object.translational_velocity.i=-1.0f;tell(fist(3,7.0f));CHECK(last.scale==0.0f,"backwards: %f",last.scale);
  world();things[1].object.translational_velocity.i=1.0f;tell(fist(3,7.0f));CHECK(last.scale==1.0f,"faster than a run: %f",last.scale);
  world();things[1].biped.airborne_ticks=16;tell(fist(3,7.0f));CHECK(last.scale==1.5f,"in a jump: %f",last.scale);
  world();tell(fist(4,7.0f));CHECK(shoves==1 && !blows && shoved.i>0.0f,"a vehicle is shoved");
  world();tell(fist(5,7.0f));CHECK(doors==1 && !blows,"a door opens");
  world();dies_at=1;tell(fist(3,7.0f));CHECK(blows==1 && !throws,"what is gone by it is thrown no more");
 }
 CASE("blade") {
  tell(blade(1.0f));REFUSED("no sword");
  world();sword=TRUE;tell(blade(1.0f));
  CHECK(blows==1 && hurt==1.0f && last.scale==1.0f && sends==1 && !throws && last.direction.j==1.0f,"a whole blow, the way of the stroke: %s",said);
  world();sword=TRUE;tell(blade(0.5f));CHECK(blows==1 && hurt==0.5f && !sends,"half a one, and nobody is sent");
  world();sword=TRUE;tell(blade(2.0f));CHECK(blows==2 && hurt==2.0f && sends==1,"the lunge: two");
  world();sword=TRUE;dies_at=1;tell(blade(2.0f));CHECK(blows==1 && !sends,"the second not at what is gone");
  world();second=TRUE;tell(blade(1.0f));CHECK(blows==1,"the other hand's sword");
  world();sword=TRUE;tell(blade(0.0f));REFUSED("no blow");
  world();sword=TRUE;things[3].object.owner_team_index=1;tell(blade(2.0f));REFUSED("a friend");
  world();things[3].object.owner_team_index=1;tell(fist(3,7.0f));CHECK(blows==1 && !thrown_foe,"a fist may, as the game's melee");
  /* carried to the foe, the hand well behind by then */
  world();sword=TRUE;poses[1].hands[1].i=-0.5f;tell(blade(2.0f));CHECK(blows==2,"the lunge's, wherever the hand is: %s",said);
 }
 CASE("refused") {
  struct network_vr_blow blow=fist(3,7.0f);
  tell(fist(3,0.0f));REFUSED("no blow");
  world();posed[1]=FALSE;tell(blow);REFUSED("no pose");
  world();things[1].object.damage_flags=FLAG(_object_dead_bit);tell(blow);REFUSED("not on foot");
  world();things[1].object.parent_object_index=OBJECT(4);tell(blow);REFUSED("not on foot");
  world();gone[3]=TRUE;tell(blow);REFUSED("no such thing");
  world();things[4].object.parent_object_index=OBJECT(3);tell(fist(4,7.0f));REFUSED("no such thing");
  world();things[3].object.parent_object_index=OBJECT(4);tell(blow);CHECK(blows==1,"a driver is struck in the seat: %s",said);
  world();tell(fist(6,7.0f));REFUSED("no such thing");
  world();tell(fist(1,7.0f));REFUSED("no such thing");
  world();blow.place.i=-0.45f;tell(blow);REFUSED("not on it");
  /* a hand elsewhere; a head elsewhere */
  world();blow=fist(3,7.0f);poses[1].hands[0].i=-0.2f;tell(blow);REFUSED("out of reach");
  /* it has moved on since: so far as it goes in the word's age, and no further */
  world();poses[1].hands[0].i=-0.2f;things[3].object.translational_velocity.j=0.02f;tell(blow);CHECK(blows==1,"a foe who runs: %s",said);
  world();poses[1].hands[0].i=-0.2f;things[3].object.parent_object_index=OBJECT(4);things[4].object.translational_velocity.j=0.1f;tell(blow);
  CHECK(blows==1,"one who drives: %s",said);
  world();poses[1].hands[0].i=-0.4f;things[3].object.translational_velocity.j=9.0f;tell(blow);REFUSED("out of reach");
  world();blow=blade(1.0f);sword=TRUE;poses[1].hands[1].i=-0.2f;tell(blow);CHECK(blows==1,"a blade is longer");
  world();sword=TRUE;poses[1].hands[1].i=-0.5f;tell(blow);REFUSED("out of reach");
  world();blow=fist(3,7.0f);poses[1].flags=FLAG(_network_vr_pose_right_hand_bit);tell(blow);REFUSED("no hand");
  world();blow=fist(3,7.0f);poses[1].head.i=-0.7f;tell(blow);REFUSED("out of reach");
  world();things[1].object.position.x=4.7f;things[3].object.position.x=things[3].object.bounding_sphere_center.x=5.2f;tell(blow);REFUSED("through a wall");
 }
 CASE("glass") {
  struct network_vr_blow blow=fist(3,7.0f);
  /* a pane at 0.4, struck from 0: for everybody */
  blow.object_index=NONE;blow.place.i=0.4f;blow.place.k=0.2f;glass=TRUE;tell(blow);
  CHECK(panes==1 && broken==4 && !blows && !throws,"the pane breaks: %s",said);
  world();blow.blade=TRUE;blow.share=1.0f;blow.hand=VR_HAND_RIGHT;glass=sword=TRUE;tell(blow);CHECK(panes==1 && !sends,"a blade's: %s",said);
  world();blow=fist(3,7.0f);blow.object_index=NONE;blow.place.i=0.4f;blow.place.k=0.1f;tell(blow);REFUSED("no glass");
  world();glass=TRUE;blow.place.i=0.62f;tell(blow);REFUSED("no glass");
  world();glass=TRUE;blow.place.i=0.9f;tell(blow);REFUSED("out of reach");
  /* the host's pane is whole yet where the guest's broke: no wall */
  world();glass=TRUE;tell(fist(3,7.0f));CHECK(blows==1,"through a pane: %s",said);
  world();grate=TRUE;tell(fist(3,7.0f));REFUSED("through a wall");
  world();unseen=TRUE;tell(fist(3,7.0f));CHECK(blows==1,"through what no hand meets: %s",said);
 }
 CASE("flood") {
  int i,lines=0;
  for (i=0;i<500;i++) { said[0]=0;tell(fist(1,7.0f));lines+=said[0]!=0; }
  CHECK(lines==1,"one line of a flood: %d",lines);
  world();things[3].object.position.x=things[3].object.bounding_sphere_center.x=5.2f;things[1].object.position.x=4.7f;
  for (i=0;i<500;i++) tell(fist(3,7.0f));
  CHECK(traces==NETWORK_VR_BLOW_TRIES,"nor is the level asked for all of it: %d",traces);
  things[3].object.position.x=things[3].object.bounding_sphere_center.x=0.5f;things[1].object.position.x=0.0f;
  tell(fist(3,7.0f));CHECK(!blows,"no more in this second");
  now+=TICKS_PER_SECOND;tell(fist(3,7.0f));CHECK(blows==1,"in the next one: %s",said);
 }
 CASE("purse") {
  int i;
  sword=TRUE;
  for (i=0;i<30;i++) tell(blade(2.0f));
  CHECK(hurt==NETWORK_VR_BLOW_PURSE,"a flood of them deals no more than two arms at once: %f",hurt);
  now+=TICKS_PER_SECOND;hurt=0.0f;
  for (i=0;i<30;i++) tell(blade(1.0f));
  CHECK(hurt==8.0f,"a second on, the purse is full again: %f",hurt);
  now+=3;hurt=0.0f;for (i=0;i<9;i++) tell(blade(1.0f));
  CHECK(hurt==1.0f,"a tenth of one: %f",hurt);
  now=40;hurt=0.0f;tell(blade(2.0f));CHECK(hurt==2.0f,"back at a checkpoint: full");
  /* a brisk pair of arms is never short of it: five whole strokes a second */
  world();sword=TRUE;for (i=0;i<50;i++) { now+=6;tell(blade(1.0f)); }
  CHECK(hurt==50.0f,"all of them: %f",hurt);
  /* nor of fists at a player, who pays for what is dealt */
  world();things[3].unit.player_index=(0x1234L<<16)|2;for (i=0;i<50;i++) { now+=6;tell(fist(3,7.0f)); }
  CHECK(blows==50,"all of those too: %d",blows);
 }
 CASE("untrusted") {
  struct network_vr_blow blow=fist(3,7.0f);struct distributed_vr_blow entry=told(&blow),bad;
  network_vr_blow_handle(3,&entry,1,TRUE);CHECK(!blows && !said[0],"another machine's player");
  network_vr_blow_handle(2,&entry,2,TRUE);CHECK(!blows,"more than one");
  network_vr_blow_handle(2,&entry,0,TRUE);CHECK(!blows,"none");
  network_vr_blow_handle(2,&entry,1,FALSE);CHECK(!blows,"not reliably");
  bad=entry;bad.player_index=200;network_vr_blow_handle(2,&bad,1,TRUE);CHECK(!blows,"no player");
  bad=entry;bad.flags=4;network_vr_blow_handle(2,&bad,1,TRUE);CHECK(!blows,"a flag that is none");
  bad=entry;bad.object_index=3;network_vr_blow_handle(2,&bad,1,TRUE);CHECK(!blows,"an index with no salt");
  bad=entry;bad.object_index=0x7fff7fff;network_vr_blow_handle(2,&bad,1,TRUE);CHECK(!blows,"no object");
  vr_rules=FALSE;network_vr_blow_handle(2,&entry,1,TRUE);CHECK(!blows,"on a normal server");vr_rules=TRUE;
  bad=entry;bad.way.i=bad.way.j=bad.way.k=32767;network_vr_blow_handle(2,&bad,1,TRUE);
  CHECK(blows==1 && magnitude3d(&thrown)<=VR_FIST_MOST*1.001f,"no faster than an arm: %f",magnitude3d(&thrown));
  world();sword=TRUE;blow=blade(1.0f);bad=told(&blow);bad.share=255;network_vr_blow_handle(2,&bad,1,TRUE);
  CHECK(hurt==2.0f,"no more than the lunge: %f",hurt);
  world();network_vr_blow_handle(2,&entry,1,TRUE);CHECK(blows==1,"and a good one is dealt");
 }
 return 0;
}
