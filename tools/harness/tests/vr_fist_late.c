#include "harness.h"
/* A fist's blow waits for its player's next tick (port/linux/game/vr_punch.c), and for no later one: who died or sat down
with one waiting does not strike as they next stand. */
enum { VR_HAND_LEFT, VR_HAND_RIGHT, VR_HAND_COUNT };
enum { VR_TOUCH_NONE, VR_TOUCH_FOE };
struct vr_melee_touch { short kind; long object_index; };
static long now = 100;
static int dealt, cuts;
static long game_time_get(void) { return now; }
static float magnitude3d(real_vector3d const *v) { return v->i; }
#define vr_fist_strength(speed) (speed)
#define vr_render_punching_unit(unit) ((unit) == 3)
#define vr_render_fists() 1
#define vr_sword_tick(unit) ((void)(unit), cuts++)
static void unit_cause_player_melee_damage(long unit) { (void)unit; dealt++; }
#include "under_test.inc"

int main(int argc, char **argv)
{
	char const *case_name = argc > 1 ? argv[1] : "";
	struct vr_melee_touch touch = { VR_TOUCH_FOE, 9 };
	real_vector3d velocity = { 7, 0, 0 };

	CASE("late") {
		vr_punch_strikes(VR_HAND_LEFT, &touch, &velocity); vr_player_punches(4);
		CHECK(!dealt, "another's tick");
		vr_player_punches(3); CHECK(dealt == 1 && cuts == 1, "dealt");
		vr_player_punches(3); CHECK(dealt == 1, "once");
		vr_punch_strikes(VR_HAND_LEFT, &touch, &velocity); vr_punch_strikes(VR_HAND_RIGHT, &touch, &velocity);
		now += 2; vr_player_punches(3); CHECK(dealt == 3, "both, a slow frame on");
		vr_punch_strikes(VR_HAND_LEFT, &touch, &velocity);
		now += 90; vr_player_punches(3); CHECK(dealt == 3, "not when they stand again");
		vr_player_punches(3); CHECK(dealt == 3, "nor after");
		vr_punch_strikes(VR_HAND_LEFT, &touch, &velocity);
		now -= 50; vr_player_punches(3); CHECK(dealt == 3, "nor back at a checkpoint");
	}
	return 0;
}
