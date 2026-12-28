/* A magazine let fall (port/linux/game/vr_drop.c): a floor, a wall, the hand it leaves. */
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "under_test.inc"

#define CHECK(condition, ...) \
	do { if (!(condition)) { printf("line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); return 1; } } while (0)
#define CASE(name) if (!strcmp(which, name))
#define METRE 0.328084f

/* a floor at z = 0 and, with `wall`, one at x = 1 m that faces back */
static int wall, rays;

static int world(void *data, float const from[3], float const along[3], float point[3], float normal[3])
{
	int axis = 2, k;
	float at = 0.0f, t;

	(void)data;
	rays++;
	if (wall && along[0] > 0.0f && from[0] < METRE && from[0] + along[0] >= METRE)
	{
		axis = 0;
		at = METRE;
	}
	else if (!(along[2] < 0.0f && from[2] >= 0.0f && from[2] + along[2] <= 0.0f))
		return 0;
	t = (at - from[axis]) / along[axis];
	for (k = 0; k < 3; k++)
	{
		point[k] = from[k] + along[k] * t;
		normal[k] = k == axis ? (axis == 0 ? -1.0f : 1.0f) : 0.0f;
	}
	return 1;
}

static float lowest(struct vr_drop const *drop)
{
	return drop->middle[2] - (float)(fabs(drop->axes[0][2]) * drop->shape.half[0] +
		fabs(drop->axes[1][2]) * drop->shape.half[1] + fabs(drop->axes[2][2]) * drop->shape.half[2]);
}

int main(int argc, char **argv)
{
	/* 6 by 2 by 10 cm each way of its middle, 8 cm under its origin */
	struct vr_drop_shape const shape = { { 0.0f, 0.0f, -0.08f * METRE }, { 0.06f * METRE, 0.02f * METRE, 0.10f * METRE } };
	float const upright[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
	float const still[3] = { 0, 0, 0 };
	float origin[3] = { 0, 0, 1.3f * METRE }, velocity[3] = { 0, 0, 0 }, spin[3] = { 0, 4, 1 }, place[3];
	char const *which = argc > 1 ? argv[1] : "";
	struct vr_drop drop;
	float const rates[3] = { 1.0f / 72, 1.0f / 90, 1.0f / 144 };
	int rate, frame, k;

	CASE("falls") {
		/* no faster or slower than things fall, at any rate of frames */
		for (rate = 0; rate < 3; rate++)
		{
			float seconds = 0.0f;

			vr_drop_let(&drop, &shape, origin, upright, still, still);
			vr_drop_origin(&drop, place);
			CHECK(fabs(place[2] - origin[2]) < 1e-5f, "where it was let go");
			CHECK(fabs(drop.middle[2] - 1.22f * METRE) < 1e-4f, "its middle under it");
			while (vr_drop_move(&drop, rates[rate], METRE, world, NULL) == 0.0f && seconds < 2.0f)
				seconds += rates[rate];
			/* 1.12 m: 0.478 s */
			CHECK(fabs(seconds - 0.478f) < 0.03f, "it strikes the floor after %f s", (double)seconds);
		}
		return 0;
	}
	CASE("lies") {
		for (rate = 0; rate < 3; rate++)
		{
			int strikes = 0;
			float hardest = 0.0f, upwards = 0.0f;

			vr_drop_let(&drop, &shape, origin, upright, velocity, spin);
			for (frame = 0; frame < (int)(3.0f / rates[rate]); frame++)
			{
				float struck = vr_drop_move(&drop, rates[rate], METRE, world, NULL);

				strikes += struck > 0.8f;
				hardest = struck > hardest ? struck : hardest;
				if (drop.velocity[2] > upwards)
					upwards = drop.velocity[2];
				CHECK(lowest(&drop) > -0.012f * METRE, "never through the floor (%f)", (double)(lowest(&drop) / METRE));
			}
			CHECK(hardest > 4.0f && hardest < 5.2f, "how hard (%f)", (double)hardest);
			CHECK(strikes >= 1 && strikes <= 5, "it bounces %d times", strikes);
			CHECK(upwards > 0.5f * METRE && upwards < 2.0f * METRE, "a little (%f)", (double)(upwards / METRE));
			CHECK(drop.live && drop.resting, "it lies still");
			CHECK(fabs(drop.axes[1][2]) > 0.999f, "on its flat side (%f)", (double)drop.axes[1][2]);
			CHECK(fabs(lowest(&drop)) < 0.002f * METRE, "on the floor (%f)", (double)(lowest(&drop) / METRE));
			for (k = 0; k < 3; k++)
			{
				float length = (float)sqrt(drop.axes[k][0] * drop.axes[k][0] + drop.axes[k][1] * drop.axes[k][1] +
					drop.axes[k][2] * drop.axes[k][2]);

				CHECK(fabs(length - 1.0f) < 1e-3f, "its size its own (%f)", (double)length);
			}
			/* it costs nothing more */
			rays = 0;
			vr_drop_move(&drop, rates[rate], METRE, world, NULL);
			CHECK(rays == 0, "nothing looked for once it lies");
		}
		return 0;
	}
	CASE("wall") {
		wall = 1;
		velocity[0] = 5.0f * METRE;
		vr_drop_let(&drop, &shape, origin, upright, velocity, spin);
		for (frame = 0; frame < 270; frame++)
		{
			vr_drop_move(&drop, 1.0f / 90, METRE, world, NULL);
			CHECK(drop.middle[0] < METRE, "not through the wall");
		}
		CHECK(drop.resting && drop.middle[0] > 0.1f * METRE, "at its foot (%f)", (double)(drop.middle[0] / METRE));
		return 0;
	}
	CASE("lost") {
		/* out of the world: gone; a stall is no leap */
		origin[2] = -5.0f;
		vr_drop_let(&drop, &shape, origin, upright, still, spin);
		vr_drop_move(&drop, 1.0f, METRE, world, NULL);
		CHECK(drop.velocity[2] > -1.1f * METRE, "a second's stall falls a tenth's (%f)", (double)drop.velocity[2]);
		for (frame = 0; frame < 540; frame++)
			vr_drop_move(&drop, 1.0f / 90, METRE, world, NULL);
		CHECK(!drop.live, "gone");
		return 0;
	}
	CASE("hand") {
		struct vr_drop_hand hand;
		float at[3] = { 0, 0, 0 };

		memset(&hand, 0, sizeof(hand));
		at[0] = 5.0f;
		vr_drop_hand_moves(&hand, at, 1.0f / 90, METRE);
		CHECK(hand.velocity[0] == 0.0f, "no speed from the first place");
		for (frame = 0; frame < 9; frame++)
		{
			at[0] += 3.0f * METRE / 90;
			vr_drop_hand_moves(&hand, at, 1.0f / 90, METRE);
		}
		CHECK(fabs(hand.velocity[0] / METRE - 3.0f) < 0.05f, "3 m/s (%f)", (double)(hand.velocity[0] / METRE));
		/* a dead stop: the hand is still, the fastest is kept a moment */
		for (frame = 0; frame < 6; frame++)
			vr_drop_hand_moves(&hand, at, 1.0f / 90, METRE);
		CHECK(fabs(hand.velocity[0]) < 0.1f * METRE, "still (%f)", (double)(hand.velocity[0] / METRE));
		CHECK(hand.fastest[0] > 2.8f * METRE, "the whip's speed (%f)", (double)(hand.fastest[0] / METRE));
		for (frame = 0; frame < 12; frame++)
			vr_drop_hand_moves(&hand, at, 1.0f / 90, METRE);
		CHECK(fabs(hand.fastest[0]) < 0.1f * METRE, "and no longer (%f)", (double)(hand.fastest[0] / METRE));
		/* turned by the stick: no throw */
		at[1] += 0.3f * METRE;
		vr_drop_hand_moves(&hand, at, 1.0f / 90, METRE);
		CHECK(fabs(hand.velocity[1]) < 0.1f * METRE, "a leap is no speed (%f)", (double)(hand.velocity[1] / METRE));
		/* gone and back elsewhere */
		vr_drop_hand_moves(&hand, NULL, 1.0f / 90, METRE);
		at[2] += 0.05f * METRE;
		vr_drop_hand_moves(&hand, at, 1.0f / 90, METRE);
		CHECK(hand.velocity[2] == 0.0f, "nor what it was elsewhere");
		return 0;
	}
	printf("no such case: %s\n", which);
	return 1;
}
