#include <math.h>
#include <string.h>
#include "harness.h"
/* The sight of a weapon with no screen, its lens and the steadied aim
(port/linux/game/vr_sight.c, whole). */
#include "under_test.inc"

#define FRAME (1.0f / 90.0f)
#define DEGREES 0.0174533f
static struct vr_sight sight;
static struct vr_scope_look look;
static int in;

/* the sight this far before the right eye, that eye this far off the barrel's
line (centimetres: right, up), the head turned this far from the barrel */
static void held(float ahead, float right, float up, float faces)
{
	memset(&look, 0, sizeof(look));
	look.eyes[0][0] = -0.0727f;
	look.along[2] = -1.0f;
	look.middle[0] = -right * 0.01f;
	look.middle[1] = -up * 0.01f;
	look.middle[2] = -ahead;
	look.gaze[1] = -(float)sin(faces * DEGREES);
	look.gaze[2] = -(float)cos(faces * DEGREES);
}

static int after(float seconds)
{
	float gone;

	for (gone = 0.0f; gone < seconds; gone += FRAME)
	{
		vr_sight_away(&sight, &look, FRAME);
		in = vr_sight_seen(&sight, &look, in, FRAME);
	}
	return in;
}

/* a small turn about the up axis, as a quaternion */
static void turned(float degrees, float aim[4])
{
	aim[0] = aim[2] = 0.0f;
	aim[1] = (float)sin(degrees * DEGREES * 0.5f);
	aim[3] = (float)cos(degrees * DEGREES * 0.5f);
}

static float degrees_of(float const aim[4])
{
	return 2.0f * (float)atan2(aim[1], aim[3]) / DEGREES;
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";

	CASE("played") {
		/* how he held them: ahead (m), right, up (cm), the head's turn */
		static float const poses[][4] = {
			{ 0.25f, -1.7f, -1.4f, 6.0f }, { 0.16f, -0.5f, -2.7f, 5.0f }, { 0.17f, -0.8f, -2.8f, 4.0f },
			{ 0.28f, 1.1f, -3.8f, 6.0f }, { 0.23f, -0.1f, -4.1f, 25.0f }, { 0.51f, -1.7f, 4.2f, 10.0f },
			{ 0.50f, -1.6f, 4.7f, 10.0f },
		};
		static float const others[][4] = {
			/* across the chest, at the hip, a glance along a weapon aside */
			{ 0.41f, -17.6f, -2.2f, 10.0f }, { 0.55f, -20.0f, 30.0f, 5.0f }, { 0.44f, -11.1f, 0.4f, 12.0f },
			{ 0.50f, 0.0f, 0.0f, 45.0f }, { 1.20f, 0.0f, 0.0f, 0.0f }, { -0.20f, 0.0f, 0.0f, 0.0f },
		};
		int index;

		for (index = 0; index < 7; index++)
		{
			memset(&sight, 0, sizeof(sight));
			in = 0;
			held(poses[index][0], poses[index][1], poses[index][2], poses[index][3]);
			CHECK(after(0.5f), "pose %d is an aim", index);
		}
		for (index = 0; index < 6; index++)
		{
			memset(&sight, 0, sizeof(sight));
			in = 0;
			held(others[index][0], others[index][1], others[index][2], others[index][3]);
			CHECK(!after(0.5f), "pose %d is none", index);
		}
	}
	CASE("faces") {
		held(0.25f, 0.0f, 0.0f, 0.0f);
		CHECK(after(0.1f), "at it");
		held(0.25f, 0.0f, 0.0f, 35.0f);
		CHECK(after(0.1f), "a look aside");
		held(0.25f, 0.0f, 0.0f, 45.0f);
		CHECK(!after(0.1f), "the head turned away");
	}
	CASE("trembles") {
		int frame, seen = 0;

		/* (a hand's: a frame in three over the limit) */
		held(0.5f, 0.0f, 2.0f, 3.0f);
		for (frame = 0; frame < 90; frame++)
		{
			look.turning = frame % 3 ? 0.2f : 1.0f;
			seen += vr_sight_seen(&sight, &look, 0, FRAME);
		}
		CHECK(seen > 80, "a tremor is no turn (%d of 90)", seen);
	}
	CASE("light") {
		float far_, near_;

		held(0.5f, -20.0f, 0.0f, 3.0f);
		after(0.5f);
		CHECK(sight.glow == 0.0f, "none from afar");
		held(0.5f, -10.0f, 0.0f, 3.0f);
		after(0.5f);
		far_ = sight.glow;
		held(0.5f, -7.0f, 0.0f, 3.0f);
		CHECK(!after(0.5f), "not there yet");
		near_ = sight.glow;
		CHECK(far_ > 0.0f && near_ > far_ + 0.1f && near_ < 0.7f, "it grows (%f, %f)", far_, near_);
		held(0.5f, 0.0f, 0.0f, 3.0f);
		after(0.5f);
		CHECK(sight.glow == 1.0f, "whole at the sight (%f)", sight.glow);
		vr_sight_rest(&sight, FRAME);
		CHECK(sight.glow > 0.8f && sight.glow < 1.0f, "it does not go out in a frame (%f)", sight.glow);
	}
	CASE("lens") {
		static float const at[] = { 0.10f, 0.24f, 0.35f, 0.50f };
		int index;

		for (index = 0; index < 4; index++)
		{
			float width, slide, half;

			memset(&sight, 0, sizeof(sight));
			held(at[index], 0.0f, 0.0f, 0.0f);
			after(0.1f);
			half = vr_sight_lens(&sight, &width, &slide);
			CHECK(fabsf(width * 0.5f / (at[index] + slide) - half) < 1e-4f,
				"at %.2f m it covers what it shows (%f, %f)", at[index], width * 0.5f / (at[index] + slide), half);
			CHECK(at[index] + slide > 0.2399f, "never nearer than two eyes can look at (%f)", at[index] + slide);
		}
		/* (a weapon at the hip, which the button zooms) */
		{
			float width, slide;

			memset(&sight, 0, sizeof(sight));
			held(0.40f, 15.0f, 35.0f, 5.0f);
			CHECK(!after(0.1f), "no aim");
			vr_sight_lens(&sight, &width, &slide);
			CHECK(slide == 0.0f && fabsf(width - 0.28f * 0.537f) < 0.003f, "on the weapon there (%f, %f)", slide, width);
		}
		/* (an arm that shakes to and fro does not make it breathe) */
		{
			float width, slide, least = 1.0f, most = 0.0f;
			int frame;

			for (frame = 0; frame < 180; frame++)
			{
				held(0.5f + (frame % 18 < 9 ? 0.01f : -0.01f), 0.0f, 0.0f, 0.0f);
				after(FRAME * 0.5f);
				vr_sight_lens(&sight, &width, &slide);
				if (frame > 90)
				{
					least = width < least ? width : least;
					most = width > most ? width : most;
				}
			}
			CHECK(most - least < 0.0025f, "steady (%f to %f)", least, most);
		}
	}
	CASE("steady") {
		struct vr_sight_steady steady;
		float aim[4], last = 0.0f, raw = 0.0f, out = 0.0f, worst = 0.0f;
		int frame;

		/* away from a scope the hand's aim is the aim */
		memset(&steady, 0, sizeof(steady));
		for (frame = 0; frame < 90; frame++)
		{
			float angle = 5.0f * (float)sin(frame * 0.3f);

			turned(angle, aim);
			vr_sight_steady(&steady, 0, aim, FRAME);
			CHECK(fabsf(degrees_of(aim) - angle) < 1e-3f, "untouched");
		}
		/* at one, a tremor of 7 hertz is smaller */
		for (frame = 0; frame < 270; frame++)
		{
			float angle = 0.2f * (float)sin(frame * FRAME * 7.0f * 6.2832f);

			turned(angle, aim);
			vr_sight_steady(&steady, 1, aim, FRAME);
			if (frame > 90)
			{
				raw = fmaxf(raw, fabsf(angle));
				out = fmaxf(out, fabsf(degrees_of(aim)));
			}
		}
		CHECK(out < raw * 0.6f, "a tremor of %f is %f", raw, out);
		/* a turn that is meant is a third of a degree late at most */
		for (frame = 0; frame < 180; frame++)
		{
			turned(frame * FRAME * 20.0f, aim);
			vr_sight_steady(&steady, 1, aim, FRAME);
			if (frame > 45)
				worst = fmaxf(worst, frame * FRAME * 20.0f - degrees_of(aim));
		}
		CHECK(worst < 0.34f, "a turn %f degrees late", worst);
		/* and it lets go with no jump */
		last = degrees_of(aim);
		for (frame = 0; frame < 30; frame++)
		{
			turned(179 * FRAME * 20.0f, aim);
			vr_sight_steady(&steady, 0, aim, FRAME);
			CHECK(fabsf(degrees_of(aim) - last) < 0.15f, "a jump of %f", degrees_of(aim) - last);
			last = degrees_of(aim);
		}
		CHECK(!steady.valid && fabsf(last - 179 * FRAME * 20.0f) < 1e-3f, "the hand's again");
	}
	return 0;
}
