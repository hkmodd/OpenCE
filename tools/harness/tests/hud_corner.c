#include <math.h>
#include "harness.h"
/* A weapon's HUD moved to the screen's bottom right (port/linux/game/hud_corner.c, whole). */
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
typedef struct { real x, y; } real_point2d;
typedef struct { real x0, x1, y0, y1; } real_rectangle2d;
#include "under_test.inc"

/* a HUD of two pieces, from (10, 4) to (130, 64), in a frame of 544 by 408: where they come out */
static real_point2d mark;

static void draw(long hud_index, real_point2d *first, real_point2d *second)
{
	first->x = 10.0f; first->y = 4.0f;
	second->x = 90.0f; second->y = 34.0f;
	hud_corner_begin(hud_index);
	hud_corner_point(10.0f, 4.0f, 544.0f, 408.0f, first);
	hud_corner_piece(100.0f, 20.0f);
	hud_corner_point(90.0f, 34.0f, 544.0f, 408.0f, second);
	hud_corner_piece(40.0f, 30.0f);
	/* the scope's mark, of the same corner */
	mark.x = 445.0f;
	mark.y = 85.0f;
	hud_corner_point(445.0f, 85.0f, 544.0f, 408.0f, &mark);
	hud_corner_piece(8.0f, 256.0f);
	hud_corner_end();
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	real_point2d first, second;

	CASE("corner") {
		first.x = 3.0f; first.y = 5.0f;
		hud_corner_point(3.0f, 5.0f, 544.0f, 408.0f, &first);
		hud_corner_piece(900.0f, 900.0f);
		CHECK(first.x == 3.0f && first.y == 5.0f, "any other HUD stays");
		draw(7, &first, &second);
		CHECK(first.x > 272.0f && first.y > 204.0f && second.x + 40.0f <= 544.0f && second.y + 30.0f <= 408.0f,
			"the first frame: at the bottom right already");
		draw(7, &first, &second);
		CHECK(fabsf(second.x + 40.0f - 534.0f) < 0.01f && fabsf(second.y + 30.0f - 404.0f) < 0.01f,
			"then as far from its edges as from the top left's (%f, %f)", second.x, second.y);
		CHECK(fabsf(second.x - first.x - 80.0f) < 0.01f && fabsf(second.y - first.y - 30.0f) < 0.01f, "in its own shape");
		hud_corner_begin(7);
		hud_corner_end();
		CHECK(hud_corner.reach.x1 == 130.0f, "a frame with nothing drawn: its reach kept (%f)", hud_corner.reach.x1);
		draw(7, &first, &second);
		CHECK(fabsf(second.x + 40.0f - 534.0f) < 0.01f, "a frame with nothing drawn forgets nothing");
		first.x = 3.0f;
		hud_corner_point(3.0f, 5.0f, 544.0f, 408.0f, &first);
		hud_corner_piece(900.0f, 50.0f);
		CHECK(mark.x == 445.0f && mark.y == 85.0f, "a scope's mark stays (%f %f)", mark.x, mark.y);
		CHECK(first.x == 3.0f, "after it, others stay again");
		draw(7, &first, &second);
		CHECK(fabsf(second.x + 40.0f - 534.0f) < 0.01f, "nor does another HUD's piece count");
		draw(8, &first, &second);
		CHECK(first.x == 10.0f + 544.0f - HUD_CORNER_ACROSS, "another weapon's: its own reach, unknown yet");
	}
	else return 2;
	return 0;
}
