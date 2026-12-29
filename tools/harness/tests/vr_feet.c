#include "harness.h"
#include <math.h>
/* A headset's player's feet (port/linux/game/vr_feet.c), still on the ground while they bear: a walker whose animation's foot goes
back under the body slower and faster than the body goes on, first on its heel, then on its ball. */
#define PIN(v, a, b) ((v) < (a) ? (a) : (v) > (b) ? (b) : (v))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define csmemset memset
#define csmemcpy memcpy
#define CM 304.8f
#define _pi 3.14159265f
enum { MAXIMUM_TRACKED_PLAYERS = 16 };
#include "vr_feet.h"
#include "under_test.inc"

static real_point3d body, soles[2][2], drawn[2][2], before[2][2];
static real_vector3d shift[2];
static real cycle, now;
/* a cycle in 35 ticks at 1.4 metres a second; a foot bears for 0.6 of it, off the body's pace by a third at most */
static void step(real ticks, real speed, real way, boolean goes)
{
	int foot, end;
	real stride = speed * 35.0f;
	cycle += ticks / 35.0f; now += ticks;
	body.x += speed * ticks * (real)cos(way); body.y += speed * ticks * (real)sin(way);
	memcpy(before, drawn, sizeof(before));
	for (foot = 0; foot < 2; foot++)
	{
		real at = cycle + foot * 0.5f, ahead, high = 0.0f, roll;
		at -= (real)floor(at);
		if (at < 0.6f) ahead = 0.3f * stride - at * stride + 0.02f * (real)sin(at / 0.6f * 2.0f * _pi);
		else { ahead = -0.3f * stride + (at - 0.6f) / 0.4f * 0.6f * stride; high = 0.03f * (real)sin((at - 0.6f) / 0.4f * _pi); }
		/* (the toes up as it comes down, the heel as it leaves) */
		roll = at < 0.12f ? 0.4f * (1 - at / 0.12f) : at > 0.35f && at < 0.6f ? -0.5f * (at - 0.35f) / 0.25f : at >= 0.6f ? -0.5f + 0.9f * (at - 0.6f) / 0.4f : 0.0f;
		for (end = 0; end < 2; end++)
		{
			/* (about the end that is down) */
			real along = roll > 0 ? (end ? 0.084f * (real)cos(roll) : 0.0f) : (end ? 0.084f : 0.084f - 0.084f * (real)cos(roll));
			real up = roll > 0 ? (end ? 0.084f * (real)sin(roll) : 0.0f) : (end ? 0.0f : -0.084f * (real)sin(roll));
			soles[foot][end].x = body.x + (ahead + along) * (real)cos(way); soles[foot][end].y = body.y + (ahead + along) * (real)sin(way) + (foot ? -0.05f : 0.05f);
			soles[foot][end].z = high + up;
		}
	}
	vr_feet_hold(3, 77, (long)floor(now), now - (real)floor(now), &body, soles, goes, shift);
	for (foot = 0; foot < 2; foot++) for (end = 0; end < 2; end++)
	{ drawn[foot][end] = soles[foot][end]; drawn[foot][end].x += shift[foot].i; drawn[foot][end].y += shift[foot].j; }
}
/* how far the end that is down went over the ground, a step (centimetres) */
static real slid(real ticks, real speed, real way, boolean held)
{
	real path = 0.0f; int frames = (int)(350.0f / ticks), i, foot;
	for (i = 0; i < frames; i++)
	{
		real_point3d was[2][2];
		memcpy(was, held ? drawn : soles, sizeof(was));
		step(ticks, speed, way, TRUE);
		for (foot = 0; foot < 2; foot++)
		{
			real at = cycle + foot * 0.5f; int end = soles[foot][1].z <= soles[foot][0].z;
			at -= (real)floor(at);
			if (at < 0.03f || at > 0.57f) continue;
			path += (real)sqrt((was[foot][end].x - (held ? drawn : soles)[foot][end].x) * (was[foot][end].x - (held ? drawn : soles)[foot][end].x) +
				(was[foot][end].y - (held ? drawn : soles)[foot][end].y) * (was[foot][end].y - (held ? drawn : soles)[foot][end].y));
		}
	}
	return path / 20.0f * CM;
}

int main(int count, char **arguments)
{
	char const *case_name = count > 1 ? arguments[1] : "";
	int i, foot;
	now = 50.25f;
	step(0.3333f, 0.0153f, 0.0f, TRUE);
	CASE("walk") {
		static real const frames[3] = { 0.3333f, 0.4167f, 0.74f }, ways[3] = { 0.0f, 0.8f, 2.6f };
		for (i = 0; i < 3; i++)
		{
			real was = slid(frames[i], 0.0153f, ways[i], FALSE), is = slid(frames[i], 0.0153f, ways[i], TRUE);
			CHECK(was > 8.0f && is < 0.8f, "way %d: %.2f cm a step, held %.2f", i, was, is);
		}
	} else CASE("back") {
		/* (the first frame turns the walker) in the air it goes back to its animation's place: it comes down where that has it, and never leaps */
		real most = 0.0f, landing = 0.0f;
		for (i = 0; i < 3000; i++)
		{
			real_vector3d was[2];
			memcpy(was, shift, sizeof(was));
			step(0.3333f, 0.0153f, 0.4f, TRUE);
			for (foot = 0; foot < 2; foot++)
			{
				real at = cycle + foot * 0.5f, far = (real)sqrt(shift[foot].i * shift[foot].i + shift[foot].j * shift[foot].j) * CM;
				real went = (real)sqrt((shift[foot].i - was[foot].i) * (shift[foot].i - was[foot].i) + (shift[foot].j - was[foot].j) * (shift[foot].j - was[foot].j)) * CM;
				at -= (real)floor(at);
				if (far > most) most = far;
				if (at > 0.97f && far > landing) landing = far;
				CHECK(i == 0 || went < 1.6f, "frame %d: a leap of %.2f cm", i, went);
			}
		}
		CHECK(most > 2.0f && most < 15.1f && landing < 0.8f, "held %.2f cm off at most, %.2f as it comes down", most, landing);
	} else CASE("not") {
		real_vector3d was[2];
		for (i = 0; i < 100; i++) step(0.3333f, 0.0153f, 0.0f, TRUE);
		CHECK(fabsf(shift[0].i) + fabsf(shift[1].i) > 0.001f, "held before");
		/* the same frame again */
		memcpy(was, shift, sizeof(was)); step(0.0f, 0.0153f, 0.0f, TRUE); CHECK(!memcmp(was, shift, sizeof(was)), "a frame posed twice");
		/* standing, or on a deck that goes */
		for (i = 0; i < 60; i++) step(0.3333f, 0.0153f, 0.0f, FALSE);
		CHECK(fabsf(shift[0].i) + fabsf(shift[1].i) < 0.0002f, "let go: %f %f", shift[0].i, shift[1].i);
		/* a body not drawn for a while, or another */
		for (i = 0; i < 100; i++) step(0.3333f, 0.0153f, 0.0f, TRUE);
		step(30.0f, 0.0153f, 0.0f, TRUE); CHECK(!shift[0].i && !shift[1].i, "after a while");
		for (i = 0; i < 100; i++) step(0.3333f, 0.0153f, 0.0f, TRUE);
		vr_feet_hold(3, 78, (long)now, 0.9f, &body, soles, TRUE, shift); CHECK(!shift[0].i && !shift[1].i, "another's body");
	} else return 2;
	return 0;
}
