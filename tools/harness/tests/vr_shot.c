#include <math.h>
#include <string.h>
#include "harness.h"
/* Where a shot of a weapon in the hand starts (port/linux/game/vr_shot.c,
whole), in a world of boxes; and that the game leaves it there (the part of
trigger_create_projectiles that places the projectile). */
#include "under_test.inc"

static int from_hand, moved;
static long ignored;
static int vr_render_shot_from_hand(long unit_index)
{
	return from_hand && unit_index == 7;
}
static void unit_get_camera_position(long unit_index, real_point3d *position)
{
	(void)unit_index;
	memset(position, 0, sizeof(*position));
}
static int object_force_inside_bsp_ignoring(long object_index, real_point3d const *point, long ignore)
{
	(void)object_index;
	(void)point;
	ignored = ignore;
	return ++moved;
}
enum { _weapon_trigger_projectiles_cannot_be_aimed_bit = 3 };
static struct { unsigned long flags; } trigger, *trigger_definition = &trigger;
static void placed(long owner_object_index, int inside_bsp, int mcc_ray, int other_hand)
{
	long projectile_object_index = 1;

#include "placed.inc"
}

/* (x ahead, y left, z up, world units) */
struct box { float low[3], high[3]; };
struct world { struct box boxes[4]; int count; };

static int meets(void const *data, float const from[3], float const step[3], float *part)
{
	struct world const *world = data;
	int index, axis, met = 0;

	*part = 1.0f;
	for (index = 0; index < world->count; index++)
	{
		struct box const *box = &world->boxes[index];
		float in = 0.0f, out = *part;

		for (axis = 0; axis < 3; axis++)
		{
			float a = box->low[axis] - from[axis], b = box->high[axis] - from[axis];

			if (fabsf(step[axis]) < 1e-7f)
			{
				if (a > 0.0f || b < 0.0f)
					break;
				continue;
			}
			a /= step[axis];
			b /= step[axis];
			in = fmaxf(in, fminf(a, b));
			out = fminf(out, fmaxf(a, b));
		}
		if (axis == 3 && in <= out && in < *part)
		{
			*part = in;
			met = 1;
		}
	}
	return met;
}

static struct world world;
/* a rifle at the hip: the hand 40 cm under the eyes, 15 to their right, 10
ahead; the barrel 4 cm over it, its end 70 cm on (a metre: 0.328) */
static float const eyes[3] = { 0.0f, 0.0f, 0.0f };
static float const hand[3] = { 0.033f, -0.049f, -0.131f };
static float const muzzle[3] = { 0.262f, -0.049f, -0.118f };
static float const forward[3] = { 1.0f, 0.0f, 0.0f };
static float origin[3];

static float off_line(void)
{
	float along = 0.0f, square = 0.0f;
	int axis;

	for (axis = 0; axis < 3; axis++)
		along += (origin[axis] - muzzle[axis]) * forward[axis];
	for (axis = 0; axis < 3; axis++)
	{
		float away = origin[axis] - muzzle[axis] - forward[axis] * along;

		square += away * away;
	}
	return sqrtf(square);
}

static int seen(void)
{
	float step[3], part;
	int axis;

	for (axis = 0; axis < 3; axis++)
		step[axis] = origin[axis] - eyes[axis];
	return !meets(&world, eyes, step, &part);
}

static void box(float x0, float y0, float z0, float x1, float y1, float z1)
{
	struct box *box = &world.boxes[world.count++];

	box->low[0] = x0; box->low[1] = y0; box->low[2] = z0;
	box->high[0] = x1; box->high[1] = y1; box->high[2] = z1;
}

static void start(void)
{
	vr_shot_start(meets, &world, eyes, hand, muzzle, forward, origin);
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";

	CASE("free") {
		start();
		CHECK(fabsf(origin[0] - muzzle[0]) < 1e-5f && off_line() < 1e-5f, "at the muzzle (%f %f %f)", origin[0], origin[1],
			origin[2]);
		/* (something past the muzzle is the shot's to meet) */
		box(0.3f, -9.0f, -9.0f, 9.0f, 9.0f, 9.0f);
		start();
		CHECK(fabsf(origin[0] - muzzle[0]) < 1e-5f, "... whatever is before it (%f)", origin[0]);
	}
	CASE("wall") {
		int step;

		/* (nearer and nearer, to the hand's own place) */
		for (step = 0; step < 20; step++)
		{
			float wall = 0.255f - step * 0.01f;

			world.count = 0;
			box(wall, -9.0f, -9.0f, wall + 0.5f, 9.0f, 9.0f);
			start();
			CHECK(off_line() < 1e-4f, "on the barrel's line with the wall at %f (%f off it)", wall, off_line());
			CHECK(fabsf(origin[0] - (wall - VR_SHOT_SHORT)) < 1e-4f, "short of the wall at %f (%f)", wall, origin[0]);
		}
	}
	CASE("pillar") {
		/* the muzzle is out past a pillar that hides it from the eyes, nothing
		on the barrel's own way */
		box(0.12f, -0.04f, -9.0f, 0.16f, 0.2f, 9.0f);
		start();
		CHECK(off_line() < 1e-4f, "on the barrel's line (%f off it)", off_line());
		CHECK(seen(), "where the eyes see it (%f)", origin[0]);
		CHECK(origin[0] > 0.12f, "as far on as they do (%f)", origin[0]);
	}
	CASE("hidden") {
		/* the hand itself is through the wall */
		box(0.02f, -9.0f, -9.0f, 0.025f, 9.0f, 9.0f);
		start();
		CHECK(origin[0] < 0.02f && origin[0] >= 0.0f, "on the eyes' side of the wall (%f)", origin[0]);
	}
	CASE("game") {
		placed(7, 1, 0, 0);
		CHECK(moved == 1, "any other shot is kept where the camera sees it, as ever");
		CHECK(ignored == NONE, "whoever is between, its own body too");
		from_hand = 1;
		placed(7, 1, 0, 0);
		CHECK(moved == 1, "a hand's stays on its barrel's line");
		placed(8, 1, 0, 0);
		CHECK(moved == 2 && ignored == NONE, "another's does not");
		placed(8, 1, 0, 1);
		CHECK(moved == 3 && ignored == 8, "another's second weapon's, but for their own body");
		trigger.flags = FLAG(_weapon_trigger_projectiles_cannot_be_aimed_bit);
		placed(7, 1, 0, 0);
		CHECK(moved == 4, "one that no hand aims leaves from the weapon's marker, kept in the map");
		placed(7, 1, 1, 0);
		CHECK(moved == 4, "nor a map's own ray");
	}
	return 0;
}
