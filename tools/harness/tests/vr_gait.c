#include "harness.h"
#include <math.h>
#ifndef _WIN32
#include <strings.h>
#define _stricmp strcasecmp
#endif
/* The headsets' players' legs (port/linux/game/vr_gait.c) and the steps heard
of them (source/units/bipeds.c): the foot that bears stays where it is on the
ground at any pace, and each fall of a foot is heard once. A tick here goes as
the game's: the body moved, the steps heard, the state chosen, the animation
gone on, the legs posed. */
typedef unsigned short word;
struct tag_block { long count; void *address; };
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&((type *)(block)->address)[index])
#define DATUM_INDEX_TO_ABSOLUTE_INDEX(index) ((index) & 0xFFFF)
#define PIN(v, a, b) ((v) < (a) ? (a) : (v) > (b) ? (b) : (v))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define csmemset memset
#define csmemcpy memcpy
#define square_root(x) ((real)sqrt(x))
#define _pi 3.14159265f
#include "units.inc"
enum { MAXIMUM_TRACKED_PLAYERS = 16, MAXIMUM_NODES_PER_MODEL = 64, _animation_base = 0, _unit_base_seat_stand = 2, _unit_base_seat_crouch = 3 };
enum { _material_effect_biped_shuffle = 9, biped_state_idle = 0, biped_state_moving, biped_state_airborne };
enum { LEFT, RIGHT, PELVIS = 0, L_FOOT, R_FOOT, SPINE, HEAD, NODES };
typedef struct real_vector2d { real i, j; } real_vector2d;
struct real_orientation { real x, y; };
struct model { struct { long count; } nodes; };
static struct model cyborg = { { NODES } };
struct animation { short frame_count, frame_info_type; byte private_left_foot_frame_index, private_right_foot_frame_index;
	/* (the test's: what it is, how far a cycle goes, which way, and the part a foot bears) */
	int kind; real stride; int way; real bears; };
struct animation_graph { struct tag_block animations, unit_seats; };
struct animation_graph_unit_seat { char label[32]; struct tag_block weapon_classes; };
struct animation_graph_weapon_class { struct animation *moving[4]; };
struct unit_definition { struct { struct { long index; } animation_graph, model; } object; };
struct unit_datum
{
	long definition_index;
	struct { struct { long animation_graph_index; struct { short index, frame_index; } state; } animation; real_vector3d translational_velocity; } object;
	struct { long player_index; real_vector3d throttle; struct { short state, base_seat_index, seat_index, weapon_index; } animation; } unit;
	struct { short state; char stop_ticks; } biped;
};
#define biped_datum unit_datum
static struct unit_datum player;
static struct unit_definition definition_of = { { { 0 }, { 0 } } };
#define unit_get(index) (&player)
#define biped_get(index) (&player)
#define unit_definition_get(index) (&definition_of)
#define biped_definition_get(index) ((void)0)
#define model_definition_get(index) (&cyborg)
static struct animation animations[] = {
	{ 20, 1, 0, 10, 0, 1.5f, 0, 0.25f }, { 20, 1, 9, 19, 1, 1.34f, 2, 0.25f }, { 20, 1, 17, 8, 2, 1.34f, 1, 0.25f }, { 20, 0, 8, 17, 3, 1.34f, -1, 0.25f },
	{ 35, 1, 1, 14, 4, 0.56f, 0, 0.6f }, { 30, 1, 29, 14, 5, 0.9f, 0, 0.4f } };
static struct animation_graph_weapon_class rifle = { { &animations[0], &animations[1], &animations[2], &animations[3] } },
	at_ease = { { &animations[4] } }, crouched = { { &animations[5], &animations[5], &animations[5], &animations[5] } };
static struct animation_graph_unit_seat seats[] = { { "asleep", { 0, NULL } }, { "alert", { 1, &at_ease } }, { "stand", { 1, &rifle } }, { "crouch", { 1, &crouched } } };
static struct animation_graph graph_of = { { 6, animations }, { 4, seats } };
#define animation_graph_definition_get(index) (&graph_of)
static struct animation *unit_weapon_class_base_animation(struct model *model, struct animation_graph *g, struct animation_graph_weapon_class *c, short slot)
{ return c->moving[slot - _unit_weapon_class_animation_moving_front]; }
static void animation_frame_get_xy_translation(struct animation const *a, short frame, real_vector2d *moved)
{ real step = a->stride / a->frame_count; moved->i = a->way == 0 ? step : a->way == 2 ? -step : 0; moved->j = a->way == 1 ? step : a->way == -1 ? -step : 0; }
/* where a foot is along the way the animation goes, from the body's place: it bears from so far ahead to so far behind, and comes back */
static real foot_at(struct animation const *a, real cycle)
{
	real half = a->stride * a->bears * 0.5f;
	cycle -= (real)floor(cycle);
	return cycle < a->bears ? half - cycle * a->stride : -half + (cycle - a->bears) / (1 - a->bears) * 2 * half;
}
static void animation_get_node_orientations(struct model const *model, struct animation const *a, short frame, struct real_orientation *o)
{
	real cycle = (real)(frame - a->private_left_foot_frame_index) / a->frame_count;
	real other = (real)(frame - a->private_right_foot_frame_index) / a->frame_count;
	int k;
	CHECK(frame >= 0 && frame < a->frame_count, "frame %d of %d", frame, a->frame_count);
	for (k = 0; k < NODES; k++) o[k].x = o[k].y = 7;
	/* (which animation it is, for the pose) */
	o[PELVIS].x = (real)a->kind;
	o[L_FOOT].x = foot_at(a, cycle); o[R_FOOT].x = foot_at(a, other);
}
static void unit_node_orientations_blend(short count, struct real_orientation const *from, struct real_orientation const *to, real f, struct real_orientation *result)
{ int k; for (k = 0; k < count; k++) { result[k].x = from[k].x + (to[k].x - from[k].x) * f; result[k].y = from[k].y + (to[k].y - from[k].y) * f; } }
static boolean unit_node_is_at_or_below(struct model *model, short node, short under) { return node >= under; }
static short model_find_node(long model_index, char const *name) { return strcmp(name, "bip01 spine") ? NONE : SPINE; }
static long now = 50;
static long game_time_get(void) { return now; }
static real fraction = 1.0f;
static real render_interpolation_fraction(void) { return fraction; }
static real magnitude_squared3d(real_vector3d const *v) { return v->i*v->i + v->j*v->j + v->k*v->k; }
static real normalize3d(real_vector3d *v)
{ real length = (real)sqrt(magnitude_squared3d(v)); if (length < 1e-4f) return 0.0f; v->i /= length; v->j /= length; v->k /= length; return length; }
static real vr_body_angle(real angle) { return (real)atan2(sin(angle), cos(angle)); }
static boolean headset = TRUE;
static real_vector3d facing = { 1, 0, 0 };
static real size_of = 1.0f;
static boolean network_vr_bodies(void) { return headset; }
static boolean network_vr_body_way(long unit_index, real_vector3d *forward, real *size) { *forward = facing; *size = size_of; return headset; }
static void biped_riding_relative_velocity(long unit_index, real_vector3d *velocity) { *velocity = player.object.translational_velocity; }
static int heard[2], twice, last_foot = NONE;
/* where each foot is, the way it goes; and the least one is ahead as it is heard to fall */
static real was_foot[2], ahead_least;
static void biped_make_footstep(long unit_index, short effect, short foot)
{
	if (effect == _material_effect_biped_shuffle) return;
	if (ahead_least > 0) CHECK(was_foot[foot] > ahead_least, "foot %d heard at %g, not %g ahead", foot, was_foot[foot], ahead_least);
	heard[foot]++; twice += foot == last_foot; last_foot = foot;
}
#include "vr_gait.h"
#include "under_test.inc"

static real_point3d body;
static struct real_orientation posed[NODES];
static struct vr_gait_steps steps;
/* the falls of the cycle, in turn, and those of a unit that still moves as the steps are heard */
static int falls, falls_twice, falls_moving, last_fall = NONE; static boolean last_fell;
/* the most a bearing foot went over the ground in a tick, of the way gone; and the falls seen in the pose */
static boolean was_posed;
static real slid_most;
static void moving(real speed, real way)
{
	player.object.translational_velocity.i = speed * (real)cos(way); player.object.translational_velocity.j = speed * (real)sin(way);
	player.unit.throttle.i = speed > 0 ? 1.0f : 0.0f;
}
static void tick(short desired)
{
	int foot; short state, fell;
	now++;
	if (last_fell && player.unit.throttle.i > 0 && player.unit.animation.state >= _unit_state_move_front && player.unit.animation.state <= _unit_state_move_right)
		falls_moving++;
	last_fell = FALSE;
	body.x += player.object.translational_velocity.i; body.y += player.object.translational_velocity.j;
	biped_try_to_make_footsteps(1);
	if (!vr_gait_update(1)) player.object.animation.state.frame_index = (player.object.animation.state.frame_index + 1) % 20;
	state = vr_gait_state(1, desired);
	if (state != player.unit.animation.state) { player.unit.animation.state = state; player.object.animation.state.frame_index = 0; }
	fell = headset ? vr_gait_footfall(1) : NONE;
	if (fell == LEFT || fell == RIGHT)
	{
		falls++; falls_twice += fell == last_fall; last_fall = fell; last_fell = TRUE;
	}
	for (foot = 0; foot < NODES; foot++) posed[foot].x = posed[foot].y = 0;
	vr_gait_legs(1, posed); vr_gait_drawn(1, &steps);
	if (state < _unit_state_move_front || state > _unit_state_move_right) { was_posed = FALSE; return; }
	for (foot = 0; foot < 2; foot++)
	{
		/* (along the way it goes, on the ground) */
		real speed = (real)sqrt(magnitude_squared3d(&player.object.translational_velocity));
		real at = posed[L_FOOT + foot].x * (state == _unit_state_move_back && posed[PELVIS].x > 3.5f ? -1.0f : 1.0f) * (1.0f - steps.less) * size_of;
		real went = at - was_foot[foot];
		if (was_posed && went < 0.0f && speed > 0.0f && fabsf(went + speed) / speed > slid_most) slid_most = fabsf(went + speed) / speed;
		was_foot[foot] = at;
	}
	was_posed = TRUE;
}
static void go(short desired, int ticks) { while (ticks--) tick(desired); }
/* (settled first: then every tick a foot bears through is measured) */
static void steady(short desired, real speed, real way)
{
	moving(speed, way); go(desired, 60); slid_most = 0; heard[0] = heard[1] = twice = 0;
}

int main(int count, char **arguments)
{
	char const *case_name = count > 1 ? arguments[1] : "";
	int k;

	player.unit.player_index = 0; player.unit.animation.seat_index = player.unit.animation.base_seat_index = _unit_base_seat_stand;
	CASE("pace") {
		/* the game's own, the arms' run's, and half a stick: as many steps as the ground asks, left and right in turn */
		static real const runs[] = { 1.0f, 1.12f, 1.32f, 0.55f };
		for (k = 0; k < 4; k++)
		{
			real speed = 0.075f * runs[k], cycles;
			steady(_unit_state_move_front, speed, 0);
			ahead_least = 0.1875f * (1.0f - steps.less) - speed * 1.05f; go(_unit_state_move_front, 1500); ahead_least = 0;
			cycles = 1500 * speed / (1.5f * (1.0f - steps.less));
			CHECK(fabsf(heard[LEFT] - cycles) <= 1.0f && fabsf(heard[RIGHT] - cycles) <= 1.0f && !twice, "at x%g: %d and %d steps, %d twice, in %g cycles",
				runs[k], heard[LEFT], heard[RIGHT], twice, cycles);
			CHECK(runs[k] < 1 ? steps.less > 0.2f : steps.less < 1e-4f, "x%g: steps %g shorter", runs[k], steps.less);
		}
	} else CASE("planted") {
		static struct { short state; real speed, way; } const ways[] = { { _unit_state_move_front, 0.0375f, 0 }, { _unit_state_move_front, 0.0156f, 0 },
			{ _unit_state_move_front, 0.008f, 0 }, { _unit_state_move_back, 0.05f, _pi }, { _unit_state_move_back, 0.012f, _pi },
			{ _unit_state_move_left, 0.03f, _pi / 2 }, { _unit_state_move_right, 0.06f, -_pi / 2 }, { _unit_state_move_front, 0.07f, 0.7f } };
		for (k = 0; k < 8; k++)
		{
			int bore = 0, i;
			steady(ways[k].state, ways[k].speed, ways[k].way);
			/* (a foot between two poses of which one is in the air is not whole there: the ticks it bears all through) */
			for (i = 0; i < 400; i++)
			{
				real before[2] = { was_foot[0], was_foot[1] }; int foot;
				tick(ways[k].state);
				for (foot = 0; foot < 2; foot++)
					bore += fabsf(was_foot[foot] - before[foot] + ways[k].speed) < 0.02f * ways[k].speed;
			}
			CHECK(bore > 400 * 2 * 0.15f, "way %d: a foot kept its place %d ticks of 400", k, bore);
		}
		/* and a player of 1.6 metres */
		size_of = 0.85f; { int bore = 0, i;
		steady(_unit_state_move_front, 0.05f, 0);
		for (i = 0; i < 400; i++) { real before = was_foot[0]; tick(_unit_state_move_front); bore += fabsf(was_foot[0] - before + 0.05f) < 0.001f; }
		CHECK(bore > 60, "a smaller player's: %d", bore); }
	} else CASE("starts") {
		/* starting, stopping and jumping at every pace: no fall lost nor heard twice. The cycle only goes on as the legs do */
		static real const runs[] = { 1.0f, 1.12f, 1.32f }; int round, ran;
		for (k = 0; k < 3; k++) for (round = 0; round < 40; round++)
		{
			moving(0.075f * runs[k], 0);
			for (ran = 5 + (round * 7) % 37; ran > 0; ran--) tick(_unit_state_move_front);
			if (round % 3 == 0) { moving(0, 0); go(_unit_state_idle, 3 + round % 5); }
			else if (round % 3 == 1) go(_unit_state_airborne, 9 + round % 11);
			else { moving(0.075f * runs[k], _pi / 2); go(_unit_state_move_left, 10 + round % 9); }
			CHECK(!falls_twice, "x%g, round %d: a foot fell twice", runs[k], round);
			/* (one that falls as he leaves the ground or stops is not a step, as for any player) */
			CHECK(falls_moving == heard[LEFT] + heard[RIGHT], "x%g, round %d: %d fell, %d heard", runs[k], round, falls_moving, heard[LEFT] + heard[RIGHT]);
		}
		CHECK(heard[LEFT] + heard[RIGHT] > 200 && falls - falls_moving < 15, "%d and %d of %d", heard[LEFT], heard[RIGHT], falls);
		/* standing, none */
		heard[0] = heard[1] = 0; moving(0, 0); go(_unit_state_idle, 50);
		CHECK(!heard[LEFT] && !heard[RIGHT], "steps of one who stands");
	} else CASE("ways") {
		/* the animation nearest the way gone, kept a little past the middle; the legs turned the rest */
		steady(_unit_state_move_front, 0.07f, 0.6f);
		CHECK(player.unit.animation.state == _unit_state_move_front && fabsf(steps.turn - 0.6f) < 0.01f, "34 degrees left: %d, %g", player.unit.animation.state, steps.turn);
		steady(_unit_state_move_front, 0.07f, 0.9f);
		CHECK(player.unit.animation.state == _unit_state_move_front && fabsf(steps.turn - 0.9f) < 0.01f, "52: kept");
		steady(_unit_state_move_front, 0.07f, 1.1f);
		CHECK(player.unit.animation.state == _unit_state_move_left && fabsf(steps.turn - 1.1f + _pi / 2) < 0.01f, "63: %d, %g", player.unit.animation.state, steps.turn);
		CHECK(fabsf(steps.way.i - cosf(1.1f)) < 1e-3f && fabsf(steps.way.j - sinf(1.1f)) < 1e-3f, "along the way gone");
		steady(_unit_state_move_front, 0.07f, 2.7f);
		CHECK(player.unit.animation.state == _unit_state_move_back && fabsf(steps.turn - 2.7f + _pi) < 0.01f, "back: %g", steps.turn);
		/* between two ticks, between their turns */
		moving(0.07f, _pi); tick(_unit_state_move_front); { real to = steps.turn, from; fraction = 0.0f; vr_gait_drawn(1, &steps); from = steps.turn;
		fraction = 0.5f; vr_gait_drawn(1, &steps); CHECK(fabsf(from - to) > 0.01f && fabsf(steps.turn - (from + to) / 2) < 1e-4f, "between %g and %g: %g", from, to, steps.turn); }
		CHECK(vr_gait_state(1, _unit_state_stunned_move_front) == _unit_state_stunned_move_front && vr_gait_state(1, _unit_state_idle) == _unit_state_idle, "the others the game's");
	} else CASE("walks") {
		steady(_unit_state_move_front, 0.0156f, 0);
		CHECK(posed[PELVIS].x == 4 && posed[SPINE].x == 0 && posed[HEAD].x == 0, "at 1.4 m/s a walk, by the legs alone: %g", posed[PELVIS].x);
		steady(_unit_state_move_front, 0.0245f, 0); CHECK(posed[PELVIS].x == 4, "a brisk one: %g", posed[PELVIS].x);
		steady(_unit_state_move_front, 0.03f, 0); CHECK(fabsf(posed[PELVIS].x) < 0.05f, "2.7 m/s: a run: %g", posed[PELVIS].x);
		steady(_unit_state_move_front, 0.0245f, 0); CHECK(fabsf(posed[PELVIS].x) < 0.05f, "still one a little slower");
		steady(_unit_state_move_front, 0.0156f, 0); CHECK(posed[PELVIS].x == 4, "and a walk again");
		steady(_unit_state_move_back, 0.0156f, _pi);
		ahead_least = 0.168f - 0.02f; go(_unit_state_move_back, 700); ahead_least = 0;
		CHECK(posed[PELVIS].x == 4 && !twice && abs(heard[LEFT] - heard[RIGHT]) <= 1 && heard[LEFT] >= 18, "back: %d and %d", heard[LEFT], heard[RIGHT]);
		player.unit.animation.base_seat_index = player.unit.animation.seat_index = _unit_base_seat_crouch;
		steady(_unit_state_move_front, 0.0156f, 0); CHECK(fabsf(posed[PELVIS].x - 5) < 0.01f, "crouched the crouch's: %g", posed[PELVIS].x);
	} else CASE("others") {
		headset = FALSE; moving(0.02f, 0.7f); player.unit.animation.state = _unit_state_move_left; player.object.animation.state.index = 0;
		go(_unit_state_move_left, 200);
		CHECK(heard[LEFT] == 10 && heard[RIGHT] == 10, "a pad's player's steps by the frames: %d %d", heard[LEFT], heard[RIGHT]);
		CHECK(posed[PELVIS].x == 0 && posed[L_FOOT].x == 0 && steps.less == 0 && steps.turn == 0 && player.unit.animation.state == _unit_state_move_left, "and nothing else of his");
	} else return 2;
	return 0;
}
