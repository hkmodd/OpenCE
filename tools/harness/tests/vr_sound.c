/* Where a headset's player hears his own things from (port/linux/game/vr_sound.c, whole): a unit that stands along x
with two weapons in it, its hands and head as vr_view.c would have them. A metre is METRE world units. */
#include "harness.h"
#include <math.h>

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(value, low, high) MIN(MAX(value, low), high)
#define METRE 0.32808399f
#define VR_UNITS_PER_METRE METRE
#define TICKS_PER_SECOND 30
#define MAXIMUM_NODES_PER_ANIMATION 64
#define VR_HAND_LEFT 0
#define VR_HAND_RIGHT 1
#define csmemset memset
typedef union { real n[3]; struct { real x, y, z; }; } test_point3d;
typedef union { real n[3]; struct { real i, j, k; }; } test_vector3d;
#define real_point3d test_point3d
#define real_vector3d test_vector3d
typedef struct
{
	real scale;
	union { real n[4][3]; struct { real_vector3d forward, left, up; real_point3d position; }; };
} real_matrix4x3;
struct object_marker { short node_index; real_matrix4x3 node_matrix, matrix; };
struct sound_location { real_point3d position; real_vector3d forward, translational_velocity; };
struct vr_pose { float position[3], orientation[4]; };
struct vr_frame { float display_period; struct vr_pose head; unsigned long recentres; };
static float vr_player_metre = METRE;

static real dot_product3d(real_vector3d const *a, real_vector3d const *b) { return a->i * b->i + a->j * b->j + a->k * b->k; }
static real magnitude3d(real_vector3d const *v) { return (real)sqrt(dot_product3d(v, v)); }
static void vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *v)
{ v->i = b->x - a->x; v->j = b->y - a->y; v->k = b->z - a->z; }
static real distance3d(real_point3d const *a, real_point3d const *b)
{ real_vector3d v; vector_from_points3d(a, b, &v); return magnitude3d(&v); }
static void point_from_line3d(real_point3d const *p, real_vector3d const *v, real t, real_point3d *out)
{ out->x = p->x + v->i * t; out->y = p->y + v->j * t; out->z = p->z + v->k * t; }
static real normalize3d(real_vector3d *v)
{
	real length = magnitude3d(v);

	if (length < 0.0001f)
		return 0.0f;
	v->i /= length; v->j /= length; v->k /= length;
	return length;
}
static void cross_product3d(real_vector3d const *a, real_vector3d const *b, real_vector3d *out)
{
	real_vector3d r;

	r.i = a->j * b->k - a->k * b->j; r.j = a->k * b->i - a->i * b->k; r.k = a->i * b->j - a->j * b->i;
	*out = r;
}
static void set_real_point3d(real_point3d *p, real x, real y, real z) { p->x = x; p->y = y; p->z = z; }
static void set_real_vector3d(real_vector3d *v, real x, real y, real z) { v->i = x; v->j = y; v->k = z; }
static void matrix4x3_transform_point(real_matrix4x3 const *m, real_point3d const *p, real_point3d *out)
{
	real_point3d r;
	int k;

	for (k = 0; k < 3; k++)
		r.n[k] = m->position.n[k] + p->x * m->forward.n[k] + p->y * m->left.n[k] + p->z * m->up.n[k];
	*out = r;
}
static void matrix4x3_inverse_transform_normal(real_matrix4x3 const *m, real_vector3d const *v, real_vector3d *out)
{
	real_vector3d r;

	r.i = dot_product3d(v, &m->forward); r.j = dot_product3d(v, &m->left); r.k = dot_product3d(v, &m->up);
	*out = r;
}
static void matrix4x3_inverse_transform_point(real_matrix4x3 const *m, real_point3d const *p, real_point3d *out)
{
	real_vector3d v;

	vector_from_points3d(&m->position, p, &v);
	matrix4x3_inverse_transform_normal(m, &v, &v);
	out->x = v.i; out->y = v.j; out->z = v.k;
}
static void vr_rotate(const float q[4], const float v[3], float out[3])
{
	float t[3], r[3];
	int k;

	for (k = 0; k < 3; k++)
		t[k] = 2.0f * (q[(k + 1) % 3] * v[(k + 2) % 3] - q[(k + 2) % 3] * v[(k + 1) % 3]);
	for (k = 0; k < 3; k++)
		r[k] = v[k] + q[3] * t[k] + q[(k + 1) % 3] * t[(k + 2) % 3] - q[(k + 2) % 3] * t[(k + 1) % 3];
	memcpy(out, r, sizeof(r));
}
/* what vr_sound.c asks of the others */
static struct vr_frame frame;
static int active = 1;
static float pulses[2][2];
static int pulse_count, told;
static float told_position[3], told_front[3], told_top[3], told_seconds;
static real_matrix4x3 nodes[8][4], first_person_nodes[2][4];
static int gone; /* the player's unit, with its map */
static void *object_try_and_get(long object_index) { return object_index == 1 && !gone ? &frame : NULL; }
static struct vr_frame const *vr_frame_get(void) { return &frame; }
static int vr_active(void) { return active; }
static int vr_frame_seconds(double *seconds) { *seconds = 0.0111; return 1; }
static void vr_haptic(int hand, float amplitude, float seconds)
{ pulses[hand][0] = amplitude; pulses[hand][1] = seconds; pulse_count++; }
static real_matrix4x3 *object_get_node_matrix(long object_index, short node_index)
{ CHECK(node_index >= 0 && node_index < 4, "node %d", node_index); return &nodes[object_index][node_index]; }
static void object_get_point_velocity(long object_index, real_point3d const *point, real_vector3d *velocity)
{ (void)point; CHECK(object_index == 1, "the velocity of %ld", object_index); set_real_vector3d(velocity, 0.1f, 0, 0); }
static short object_get_marker_by_name(long object_index, char const *name, struct object_marker *marker, short most);
static void object_get_origin(long object_index, real_point3d *origin) { *origin = nodes[object_index][0].position; }
static long played_on = -1, played;
static short played_node;
static long object_impulse_sound_new(long object_index, long definition_index, short node_index, real_point3d const *position,
	real_vector3d const *forward, real scale)
{
	CHECK(position->x == 0 && position->y == 0 && position->z == 0 && forward->i == 1 && scale == 0.5f, "how it is played");
	played_on = object_index; played_node = node_index; played = definition_index;
	return 0;
}
static void *first_person_weapon_get_animation_graph(short index) { (void)index; return &frame; }
static real_matrix4x3 *first_person_weapon_get_node_matrix(short index, short node)
{ return &first_person_nodes[index ? 1 : 0][node]; }

#include "under_test.inc"

#define UNIT 1
#define RIFLE 2
#define PISTOL 3
#define OTHER 4

/* the night vision going on or off (units.c) */
static long current_weapon = PISTOL, effect_on = NONE, effect_owner = NONE;
static long unit_get_current_weapon_index(long unit_index) { (void)unit_index; return current_weapon; }
static void effect_new_from_object(long definition_index, long owner, long object_index, short player, real a, real b,
	void const *color, void const *field)
{
	CHECK(definition_index == 55 && player == NONE && a == 0 && b == 0 && !color && !field, "another effect");
	effect_owner = owner;
	effect_on = object_index;
}
static void night_vision(long unit_index, long effect_index)
{
#include "night_vision.inc"
}
static struct vr_sound_view now;

/* the unit's head is its node 1; a weapon's muzzle 0.5 m ahead of its root, its coil its node 1 */
static short object_get_marker_by_name(long object_index, char const *name, struct object_marker *marker, short most)
{
	(void)most;
	memset(marker, 0, sizeof(*marker));
	if (object_index == UNIT)
	{
		CHECK(!strcmp(name, "head"), "%s", name);
		marker->node_index = 1;
		marker->matrix = nodes[UNIT][1];
		return 1;
	}
	CHECK(!strcmp(name, "primary trigger"), "%s", name);
	marker->matrix = nodes[object_index][0];
	point_from_line3d(&marker->matrix.position, &marker->matrix.forward, 0.5f * METRE, &marker->matrix.position);
	return 1;
}

void vr_view_sound(struct vr_sound_view *view) { *view = now; }
void dsound_sdl_headset(float const position[3], float const front[3], float const top[3], float seconds)
{
	told = position ? 1 : -1;
	if (position)
	{
		memcpy(told_position, position, sizeof(told_position));
		memcpy(told_front, front, sizeof(told_front));
		memcpy(told_top, top, sizeof(told_top));
		told_seconds = seconds;
	}
}

/* turned `yaw` degrees to the left, at metres */
static void matrix(real_matrix4x3 *m, double yaw, real x, real y, real z)
{
	double angle = yaw * 0.0174532925;

	memset(m, 0, sizeof(*m));
	m->scale = 1.0f;
	set_real_vector3d(&m->forward, (real)cos(angle), (real)sin(angle), 0);
	set_real_vector3d(&m->left, -(real)sin(angle), (real)cos(angle), 0);
	set_real_vector3d(&m->up, 0, 0, 1);
	set_real_point3d(&m->position, x * METRE, y * METRE, z * METRE);
}

static void hold(int hand, long weapon_index, double yaw, real x, real y, real z)
{
	struct vr_sound_weapon *weapon = &now.weapons[hand];

	weapon->weapon_index = weapon_index;
	weapon->first_person = (short)(hand * 4);
	matrix(&weapon->camera, yaw, x, y, z);
	weapon->grip = weapon->camera.position;
	weapon->barrel = weapon->camera.forward;
	point_from_line3d(&weapon->grip, &weapon->barrel, 0.4f * METRE, &weapon->muzzle);
}

static void next_frame(void)
{
	real_matrix4x3 listener;

	matrix(&listener, 77, 5, 5, 5);
	vr_sound_listener(0, &listener);
	if (now.stereo)
	{
		real_point3d ears = now.head.position;

		point_from_line3d(&ears, &now.head.forward, -0.085f * METRE, &ears);
		ears.z -= 0.02f * METRE;
		CHECK(distance3d(&ears, &listener.position) < 1e-5f, "the ears at %g %g %g", listener.position.x,
			listener.position.y, listener.position.z);
		CHECK(listener.forward.i == now.head.forward.i, "the ears face another way");
	}
	else
	{
		CHECK(fabsf(listener.position.x - 5 * METRE) < 1e-6f, "the game's listener moved");
	}
}

static void world(void)
{
	memset(&now, 0, sizeof(now));
	now.stereo = now.first_person = TRUE;
	now.unit_index = UNIT;
	matrix(&now.head, 0, 0, 0, 1.7f);
	set_real_vector3d(&now.body, 1, 0, 0);
	frame.head.orientation[3] = 1.0f;
	frame.display_period = 0.0111f;
	/* the copy others see: turned 90 degrees, a metre off */
	matrix(&nodes[UNIT][0], 90, 1, 0, 1);
	matrix(&nodes[UNIT][1], 90, 1, 0, 1.8f);
	matrix(&nodes[UNIT][2], 90, 1, 0.3f, 1.4f);
	matrix(&nodes[RIFLE][0], 90, 1, 0.3f, 1.3f);
	matrix(&nodes[RIFLE][1], 90, 1, 0.6f, 1.35f);
	matrix(&nodes[PISTOL][0], 90, 1.2f, 0.3f, 1.3f);
	hold(0, RIFLE, 0, 0.3f, -0.4f, 1.2f);
	hold(1, PISTOL, 0, 0.3f, 0.4f, 1.2f);
	next_frame();
	next_frame();
}

static void at(real_point3d const *place, real x, real y, real z, char const *what)
{
	real_point3d wanted;

	set_real_point3d(&wanted, x * METRE, y * METRE, z * METRE);
	CHECK(distance3d(place, &wanted) < 0.002f * METRE, "%s at %.3f %.3f %.3f m, not %.3f %.3f %.3f", what,
		place->x / METRE, place->y / METRE, place->z / METRE, x, y, z);
}

int main(int argc, char **argv)
{
	char const *case_name = argc > 1 ? argv[1] : "";
	real_point3d origin = { { 0, 0, 0 } }, place;
	real_vector3d velocity;

#define CASE(name) if (!strcmp(case_name, name))
	world();
	CASE("ears")
	{
		/* the head in the room, half a turn's quarter to the left, 1 m up: the mixer's axes are right, up and ahead */
		double angle = 45 * 0.0174532925;

		frame.head.position[0] = 0.5f;
		frame.head.position[1] = 1.0f;
		frame.head.position[2] = -2.0f;
		frame.head.orientation[1] = (float)sin(angle);
		frame.head.orientation[3] = (float)cos(angle);
		next_frame();
		CHECK(told == 1 && fabsf(told_front[0] + 1) < 1e-5f && fabsf(told_front[2]) < 1e-5f, "a head turned left faces %g %g",
			told_front[0], told_front[2]);
		CHECK(fabsf(told_top[1] - 1) < 1e-5f, "its top %g", told_top[1]);
		CHECK(fabsf(told_position[0] - (0.5f + 0.085f) * METRE) < 1e-5f && fabsf(told_position[1] - 0.98f * METRE) < 1e-5f &&
			fabsf(told_position[2] - 2.0f * METRE) < 1e-5f, "the ears in the room at %g %g %g", told_position[0] / METRE,
			told_position[1] / METRE, told_position[2] / METRE);
		CHECK(fabsf(told_seconds - 0.0111f) < 1e-6f, "after %g s", told_seconds);
		/* a recentre is no turn of his */
		frame.recentres++;
		next_frame();
		CHECK(told_seconds == 0.0f, "a recentre's turn taken for his");
		next_frame();
		CHECK(told_seconds > 0.0f, "nothing after it");
		/* no eyes drawn: the game's listener, the places its own once more */
		now.stereo = FALSE;
		next_frame();
		CHECK(told == -1 && vr_sound_worn(), "not taken off");
		next_frame();
		CHECK(!vr_sound_worn() && !vr_sound_place(RIFLE, NONE, &origin, FALSE, &place, &velocity), "still worn");
		return 0;
	}
	CASE("hands")
	{
		/* the dry click: over the hand that holds it, each its own */
		CHECK(vr_sound_weapon(UNIT, RIFLE) == RIFLE && vr_sound_weapon(UNIT, OTHER) == UNIT, "the click's object");
		CHECK(vr_sound_place(RIFLE, NONE, &origin, FALSE, &place, &velocity), "none");
		at(&place, 0.36f, -0.4f, 1.25f, "the rifle's click");
		CHECK(vr_sound_place(PISTOL, NONE, &origin, FALSE, &place, &velocity), "none");
		at(&place, 0.36f, 0.4f, 1.25f, "the pistol's click");
		CHECK(velocity.i == 0.1f && velocity.j == 0.0f, "it goes as he does");
		/* the hand moves, the click with it, this frame */
		hold(0, RIFLE, 90, -0.2f, -0.6f, 0.9f);
		next_frame();
		vr_sound_place(RIFLE, NONE, &origin, FALSE, &place, &velocity);
		at(&place, -0.2f, -0.54f, 0.95f, "the click at the hip");
		CHECK(!vr_sound_place(OTHER, NONE, &origin, FALSE, &place, &velocity), "another's weapon in his hand");
		gone = 1;
		CHECK(!vr_sound_place(RIFLE, NONE, &origin, TRUE, &place, &velocity), "a unit of the last map's");
		gone = 0;
		/* seen from outside: the game's places */
		now.first_person = FALSE;
		next_frame();
		CHECK(!vr_sound_place(RIFLE, NONE, &origin, FALSE, &place, &velocity), "from a chase view");
		return 0;
	}
	CASE("muzzle")
	{
		real_point3d ahead = origin;

		/* the place of the muzzle on the model others see: at the barrel's end he sees */
		ahead.x = 0.5f * METRE;
		vr_sound_place(RIFLE, 0, &ahead, FALSE, &place, &velocity);
		at(&place, 0.7f, -0.4f, 1.2f, "the shot");
		/* a part 20 cm behind it and 5 up, as the coil: so from the muzzle, wherever it points */
		vr_sound_place(RIFLE, 1, &origin, FALSE, &place, &velocity);
		at(&place, 0.5f, -0.4f, 1.25f, "the coil");
		hold(0, RIFLE, 90, 0.3f, -0.4f, 1.2f);
		next_frame();
		vr_sound_place(RIFLE, 1, &origin, FALSE, &place, &velocity);
		at(&place, 0.3f, -0.2f, 1.25f, "the coil turned");
		/* a weapon tossed far off by its copy's pose is no place of its */
		ahead.x = 9.0f;
		vr_sound_place(RIFLE, 0, &ahead, FALSE, &place, &velocity);
		at(&place, 0.3f, 0.0f, 1.2f, "a marker gone");
		return 0;
	}
	CASE("reload")
	{
		real_point3d well = { { 0.1f * METRE, 0, -0.05f * METRE } };

		/* the first-person gun as it was drawn, 10 cm ahead of its camera; the hand has moved since */
		matrix(&first_person_nodes[0][2], 0, 0.4f, -0.4f, 1.2f);
		hold(0, RIFLE, 90, 0.0f, -0.3f, 1.0f);
		next_frame();
		CHECK(vr_sound_node(VR_SOUND_FIRST_PERSON_NODE | 2) == NONE && vr_sound_node(2) == 2, "the object's node");
		vr_sound_place(RIFLE, VR_SOUND_FIRST_PERSON_NODE | 2, &well, FALSE, &place, &velocity);
		at(&place, 0.0f, -0.1f, 0.95f, "the magazine's well");
		/* let go, it is where the weapon is */
		now.weapons[0].weapon_index = NONE;
		next_frame();
		CHECK(!vr_sound_place(RIFLE, VR_SOUND_FIRST_PERSON_NODE | 2, &well, FALSE, &place, &velocity), "of no hand");
		return 0;
	}
	CASE("body")
	{
		/* the voice at the mouth, a shoulder as far from his head as from the copy's */
		vr_sound_place(UNIT, 1, &origin, FALSE, &place, &velocity);
		at(&place, 0.01f, 0, 1.625f, "the voice");
		vr_sound_place(UNIT, 2, &origin, FALSE, &place, &velocity);
		at(&place, 0, 0.3f, 1.3f, "the shoulder");
		/* a blow where it landed, for as long as it sounds */
		now.strikes = 1;
		now.strike = TRUE;
		set_real_point3d(&now.strike_place, 0.8f * METRE, 0.1f * METRE, 1.4f * METRE);
		next_frame();
		vr_sound_place(UNIT, NONE, &origin, FALSE, &place, &velocity);
		at(&place, 0.8f, 0.1f, 1.4f, "the blow");
		{
			int k;

			for (k = 0; k < 200; k++)
				next_frame();
		}
		vr_sound_place(UNIT, NONE, &origin, FALSE, &place, &velocity);
		at(&place, 0.7f, -0.4f, 1.2f, "a blow by the button");
		/* a loop's place is told before the frame's own: gone on as he has */
		vr_sound_place(UNIT, 1, &origin, TRUE, &place, &velocity);
		at(&place, 0.01f + 0.1f * 0.0111f * 30 / METRE, 0, 1.625f, "a loop");
		return 0;
	}
	CASE("unplaced")
	{
		int k;

		/* a zoom: at the receiver of the weapon that zooms, either hand's; another's: the game's own way */
		CHECK(vr_sound_unplaced(PISTOL, 77, 0.5f) && played_on == PISTOL && played_node == NONE && played == 77, "the pistol's zoom");
		played_on = -1;
		CHECK(!vr_sound_unplaced(OTHER, 77, 0.5f) && played_on == -1, "another's zoom");
		/* what he picks up: at his belt, with his own body's way, whatever the copy's */
		set_real_vector3d(&now.body, 0, 1, 0);
		next_frame();
		CHECK(vr_sound_unplaced(NONE, 78, 0.5f) && played_on == UNIT && played == 78, "a pick-up");
		CHECK(vr_sound_place(UNIT, played_node, &origin, FALSE, &place, &velocity), "no belt");
		at(&place, 0, 0.12f, 1.05f, "the belt");
		CHECK(vr_sound_node(played_node) == NONE, "the belt is no node");
		/* a throw: at the hand that threw, for as long as it sounds; before and after it the hips are the hips */
		set_real_point3d(&now.hands[0], 0.1f * METRE, 0.6f * METRE, 1.9f * METRE);
		set_real_point3d(&now.hands[1], 0.1f * METRE, -0.6f * METRE, 1.8f * METRE);
		vr_sound_place(UNIT, 0, &origin, FALSE, &place, &velocity);
		at(&place, 0, 0, 0.9f, "the hips");
		for (k = 0; k < 2; k++)
		{
			now.throws++;
			now.throw_hand = k;
			next_frame();
			next_frame();
			vr_sound_place(UNIT, 0, &origin, FALSE, &place, &velocity);
			at(&place, 0.1f, k ? -0.6f : 0.6f, k ? 1.8f : 1.9f, "the throw");
		}
		for (k = 0; k < 200; k++)
			next_frame();
		vr_sound_place(UNIT, 0, &origin, FALSE, &place, &velocity);
		at(&place, 0, 0, 0.9f, "the hips again");
		/* thrown before the headset's view: none to hear */
		now.stereo = FALSE;
		next_frame();
		CHECK(!vr_sound_unplaced(NONE, 78, 0.5f) && !vr_sound_unplaced(PISTOL, 77, 0.5f), "with no headset");
		now.stereo = TRUE;
		now.throws++;
		next_frame();
		vr_sound_place(UNIT, 0, &origin, FALSE, &place, &velocity);
		at(&place, 0, 0, 0.9f, "no throw of before");
		/* from a chase view, and with the unit gone with its map */
		now.first_person = FALSE;
		next_frame();
		CHECK(!vr_sound_unplaced(NONE, 78, 0.5f), "from a chase view");
		now.first_person = TRUE;
		next_frame();
		gone = 1;
		CHECK(!vr_sound_unplaced(NONE, 78, 0.5f), "a unit of the last map's");
		return 0;
	}
	CASE("night-vision")
	{
		/* its effect sounds at the root of the object it is on: the weapon in hand; with no headset, a chase view or
		no weapon there, the unit, as the game has it */
		night_vision(UNIT, 55);
		CHECK(effect_on == PISTOL && effect_owner == UNIT, "on %ld", effect_on);
		CHECK(vr_sound_place(PISTOL, 0, &origin, FALSE, &place, &velocity), "nowhere");
		CHECK(distance3d(&place, &now.weapons[1].grip) < 0.3f * METRE, "%f from the grip", distance3d(&place, &now.weapons[1].grip) / METRE);
		current_weapon = NONE;
		night_vision(UNIT, 55);
		CHECK(effect_on == UNIT, "with no weapon, on %ld", effect_on);
		current_weapon = PISTOL;
		now.first_person = FALSE;
		next_frame();
		night_vision(UNIT, 55);
		CHECK(effect_on == UNIT, "in a chase view, on %ld", effect_on);
		now.first_person = TRUE;
		now.stereo = FALSE;
		next_frame();
		night_vision(UNIT, 55);
		CHECK(effect_on == UNIT, "with no headset, on %ld", effect_on);
		return 0;
	}
	CASE("around")
	{
		struct sound_location wind = { { { 3, 0, 1 } }, { { 1, 0, 0 } }, { { 0, 0, 0 } } }, heard;

		/* he turns left: what was ahead is to his right */
		matrix(&now.head, 90, 0, 0, 1.7f);
		next_frame();
		vr_sound_around(&wind, &heard);
		CHECK(fabsf(heard.position.x) < 1e-5f && fabsf(heard.position.y + 3) < 1e-5f && fabsf(heard.position.z - 1) < 1e-5f,
			"the wind at %g %g %g", heard.position.x, heard.position.y, heard.position.z);
		CHECK(vr_sound_at_hand(0.7f * METRE) && !vr_sound_at_hand(1.5f * METRE), "the arms' reach");
		CHECK(vr_sound_from(&origin) != &origin, "the camera's ray");
		now.stereo = FALSE;
		next_frame();
		vr_sound_around(&wind, &heard);
		CHECK(heard.position.x == 3 && !vr_sound_at_hand(0.1f) && vr_sound_from(&origin) == &origin, "with no headset");
		return 0;
	}
	CASE("steps")
	{
		/* under his head, the left to the left as he faces */
		set_real_vector3d(&now.body, 0, 1, 0);
		matrix(&now.head, 0, 2, 3, 1.7f);
		next_frame();
		set_real_point3d(&place, 1, 1, 0.25f);
		vr_sound_foot(UNIT, 0, &place);
		CHECK(fabsf(place.x / METRE - 1.88f) < 1e-4f && fabsf(place.y / METRE - 3) < 1e-4f && place.z == METRE, "the left foot %g %g %g",
			place.x / METRE, place.y / METRE, place.z / METRE);
		vr_sound_foot(UNIT, 1, &place);
		CHECK(fabsf(place.x / METRE - 2.12f) < 1e-4f, "the right foot %g", place.x / METRE);
		set_real_point3d(&place, 1, 1, 0.25f);
		vr_sound_foot(OTHER, 1, &place);
		CHECK(place.x == 1, "another's foot moved");
		return 0;
	}
	CASE("landing")
	{
		float before;

		vr_sound_landed(UNIT, 1.9f, 2, 4, 8);
		vr_sound_landed(OTHER, 5, 2, 4, 8);
		CHECK(!pulse_count, "felt nothing's fall");
		vr_sound_landed(UNIT, 2, 2, 4, 8);
		CHECK(pulse_count == 2 && fabsf(pulses[0][0] - 0.2f) < 1e-5f && pulses[1][0] == pulses[0][0], "the least %g", pulses[0][0]);
		before = pulses[0][1];
		vr_sound_landed(UNIT, 4, 2, 4, 8);
		CHECK(fabsf(pulses[1][0] - 0.6f) < 1e-5f && pulses[1][1] > before, "a hard one %g", pulses[1][0]);
		vr_sound_landed(UNIT, 50, 2, 4, 8);
		CHECK(pulses[1][0] == 1.0f && pulses[1][1] < 0.2f, "the hardest %g, %g s", pulses[1][0], pulses[1][1]);
		return 0;
	}
	fprintf(stderr, "no case %s\n", case_name);
	return 2;
}
