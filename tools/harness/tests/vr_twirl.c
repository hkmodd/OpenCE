#include <math.h>
#include <string.h>
#include "harness.h"
/* The twirl of a weapon after its blow (port/linux/game/vr_twirl.c, whole).
A weapon's nodes: the wrist, the weapon in it, its slide. A melee is, by
frame, where the wrist has the weapon: how far ahead, and its pitch. */
#define VR_UNITS_PER_METRE 0.32808399f
#define MAXIMUM_NODES_PER_ANIMATION 64
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef PIN
#define PIN(n, low, high) ((n) < (low) ? (low) : (n) > (high) ? (high) : (n))
#endif
enum { _animation_base = 0 };
typedef union { struct { real x, y, z; }; real n[3]; } test_point3d;
typedef union { struct { real i, j, k; }; real n[3]; } test_vector3d;
#define real_point3d test_point3d
#define real_vector3d test_vector3d
typedef struct { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
struct model { int unused; };
struct animation_graph { int unused; };
struct animation { short type, frame_count, node_count, private_key_frame_index; real ahead[40], pitch[40]; };
#include "arms.inc"
static void pitched(real_matrix4x3 *matrix, real degrees)
{
	real angle = degrees * 0.0174532925f;

	memset(matrix, 0, sizeof(*matrix));
	matrix->scale = 1.0f;
	matrix->forward.i = cosf(angle); matrix->forward.k = sinf(angle);
	matrix->left.j = 1.0f;
	matrix->up.i = -sinf(angle); matrix->up.k = cosf(angle);
}
static short vr_arms_weapon_hand(struct animation_graph *graph, struct model *hands, short count, short *parents)
{ (void)graph; (void)hands; (void)count; parents[0] = NONE; parents[1] = 0; parents[2] = 1; return 0; }
static char const *vr_arms_graph_node_name(struct animation_graph *graph, short index)
{ (void)graph; return index == 1 ? "frame gun" : index ? "frame slide" : "frame r wriste"; }
/* (the wrist itself goes about in the animation: no part of the twirl) */
static void vr_arms_animated(struct animation *animation, short frame, short const *parents, short count,
	real_matrix4x3 *matrices)
{
	real_matrix4x3 held, slide;

	(void)parents; (void)count;
	pitched(&matrices[0], frame * 7.0f);
	matrices[0].position.x = frame * 0.05f;
	pitched(&held, animation->pitch[frame]);
	held.position.x = animation->ahead[frame] * VR_UNITS_PER_METRE;
	vr_arms_attach(&matrices[0], &held, &matrices[1]);
	pitched(&slide, 0.0f);
	vr_arms_attach(&matrices[1], &slide, &matrices[2]);
}
#include "under_test.inc"

static struct animation_graph graph;
static struct model hands;
static real_matrix4x3 pose[3], rest[3];
/* the weapon at rest in a hand somewhere, its slide drawn back 3 cm */
static void posed(void)
{
	real_matrix4x3 held, slide;

	pitched(&pose[0], 20.0f);
	pose[0].position.x = 4.0f; pose[0].position.y = 5.0f; pose[0].position.z = 6.0f;
	pitched(&held, 0.0f);
	held.position.x = 0.1f * VR_UNITS_PER_METRE;
	vr_arms_attach(&pose[0], &held, &pose[1]);
	pitched(&slide, 0.0f);
	slide.position.x = -0.03f * VR_UNITS_PER_METRE;
	vr_arms_attach(&pose[1], &slide, &pose[2]);
	memcpy(rest, pose, sizeof(rest));
}
/* the pistol's: held turned by 76 degrees for the blow (frame 4) till frame 16, right round to 26 and as it was */
static void pistol(struct animation *melee)
{
	short frame;

	memset(melee, 0, sizeof(*melee));
	melee->type = _animation_base; melee->frame_count = 37; melee->node_count = 3; melee->private_key_frame_index = 4;
	for (frame = 0; frame < 37; frame++)
	{
		melee->pitch[frame] = frame <= 16 ? 76.0f : frame <= 26 ? 76.0f + (frame - 16) * 28.4f : 0.0f;
		melee->ahead[frame] = frame > 16 && frame < 26 ? 0.25f : 0.1f;
	}
}
/* frames of a twirl at 90 a second, and how far round the weapon went */
static int twirled(struct animation *melee, int busy_at, real *round)
{
	real last = 0.0f;
	int frames = 0;

	*round = 0.0f;
	vr_twirl_begin(0);
	for (;;)
	{
		real_matrix4x3 held, slide;
		real pitch;

		posed();
		if (!vr_twirl(0, &graph, &hands, melee, (boolean)(frames == busy_at), 1.0f / 90.0f, pose, 3))
			break;
		CHECK(!memcmp(&pose[0], &rest[0], sizeof(pose[0])), "the hand stays the player's");
		vr_arms_detach(&pose[0], &pose[1], &held);
		vr_arms_detach(&pose[1], &pose[2], &slide);
		CHECK(fabsf(slide.position.x + 0.03f * VR_UNITS_PER_METRE) < 0.0001f && fabsf(slide.position.z) < 0.0001f,
			"its parts go with it");
		pitch = atan2f(held.forward.k, held.forward.i) * 57.29578f;
		last = pitch - last;
		last += last < -180.0f ? 360.0f : last > 180.0f ? -360.0f : 0.0f;
		CHECK(fabsf(last) < 20.0f, "no jump (%.1f at %d)", last, frames);
		*round += last;
		last = pitch;
		if (++frames > 1000)
			break;
	}
	CHECK(!memcmp(pose, rest, sizeof(pose)), "then as it is held");
	return frames;
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	struct animation melee;
	real round;
	int frames;

	pistol(&melee);
	posed();
	CHECK(!vr_twirl(0, &graph, &hands, &melee, FALSE, 0.01f, pose, 3), "nothing before a blow");
	CASE("round") {
		frames = twirled(&melee, -1, &round);
		CHECK(frames >= 40 && frames <= 44, "14 frames of the animation's (%d)", frames);
		CHECK(round > 330.0f && round < 361.0f, "right round (%.0f)", round);
		CHECK(!vr_twirl(1, &graph, &hands, &melee, FALSE, 0.01f, pose, 3), "the other hand's not");
	}
	else CASE("two") {
		/* two pistols, the second's blow while the first still turns, and that one fired: each hand's own */
		short frame, first = 0, second = 0;

		vr_twirl_begin(0);
		for (frame = 0; frame < 80; frame++)
		{
			if (frame == 10) vr_twirl_begin(1);
			posed();
			first += vr_twirl(0, &graph, &hands, &melee, (boolean)(frame == 20), 1.0f / 90.0f, pose, 3);
			posed();
			second += vr_twirl(1, &graph, &hands, &melee, FALSE, 1.0f / 90.0f, pose, 3);
		}
		CHECK(first == 20 && second >= 40 && second <= 44, "the first %d frames, the second %d", first, second);
	}
	else CASE("busy") {
		frames = twirled(&melee, 9, &round);
		CHECK(frames == 9, "ended by a shot (%d)", frames);
		CHECK(!vr_twirl(0, &graph, &hands, &melee, FALSE, 0.01f, pose, 3), "for good");
	}
	else CASE("none") {
		short frame;

		/* the plasma pistol's: to the other hand; the plasma rifle's: never moves in it; the rifle's: turned
		for the blow alone; one that ends turned; none at all */
		for (frame = 0; frame < 12; frame++)
			melee.ahead[frame] = 0.75f;
		CHECK(!twirled(&melee, -1, &round), "one passed to the other hand");
		memset(melee.pitch, 0, sizeof(melee.pitch));
		for (frame = 0; frame < 37; frame++)
			melee.ahead[frame] = 0.1f;
		vr_twirl_reset();
		CHECK(!twirled(&melee, -1, &round), "one that lies still");
		for (frame = 0; frame < 12; frame++)
			melee.pitch[frame] = 88.0f - frame * 8.0f;
		vr_twirl_reset();
		CHECK(!twirled(&melee, -1, &round), "one turned for the blow");
		pistol(&melee);
		melee.frame_count = 27;
		vr_twirl_reset();
		CHECK(twirled(&melee, -1, &round) < 44, "one cut short");
		vr_twirl_reset();
		CHECK(!twirled(NULL, -1, &round), "no melee");
	}
	else return 2;
	return 0;
}
