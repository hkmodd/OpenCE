#include "harness.h"
/* What each hand touches while the player's last melee still runs (port/linux/game/vr_view.c's vr_melee_update): a slap
waits for the end of it, and so has nothing to touch; a closed fist waits for none, and once met nothing for the half
second after any slap. */
enum { VR_HAND_LEFT = 0, VR_HAND_RIGHT, VR_HAND_COUNT };
enum { VR_TOUCH_NONE, VR_TOUCH_ANY, VR_TOUCH_FOE };
enum { _object_type_biped = 0, _object_dead_bit = 2, FIRST_PERSON_WEAPON_OTHER_HAND = 4 };
struct vr_melee_touch { short kind; };
struct vr_melee_hand { real_point3d grip, muzzle; real_vector3d barrel, thrust; boolean armed; };
struct placed { real_point3d position; };
struct object_marker { struct placed matrix; };
struct unit_datum
{
	struct { short type; long parent_object_index; unsigned long damage_flags; } object;
	struct { short current_zoom_level; } unit;
};
struct biped_datum { struct unit_datum base; struct { char player_melee_ticks; } biped; };
static struct
{
	long unit_index;
	int main_hand;
	boolean cinematic, gestures, grip_valid[VR_HAND_COUNT], other_valid, weapon_in_hand, bare;
	struct placed grips[VR_HAND_COUNT], head_camera;
	real_point3d muzzle, other_muzzle;
	real_vector3d barrel, other_barrel, strike_way[VR_HAND_COUNT];
	struct vr_melee_touch touch[VR_HAND_COUNT];
	real frame_heading;
} vr_view;
static struct biped_datum player;
static int fist[VR_HAND_COUNT], stirs[VR_HAND_COUNT], sword;
static real vr_player_metre = 0.328f;
#define unit_try_and_get(index) ((index) == NONE ? NULL : &player.base)
#define vr_held_weapon() 7
#define weapon_prevents_melee_attack(index) ((void)(index), 0)
#define object_get_marker_by_name(index, name, marker, count) (memset(marker, 0, sizeof(*(marker))), 1)
#define vr_melee_latch() ((void)0)
#define vr_input_stirring(hand) stirs[hand]
#define vr_input_fist(hand) fist[hand]
#define vr_sword_held(hand) sword
#define vr_input_fist_way(hand, way) memset(way, 0, sizeof(way))
#define vr_local_to_world(way, heading, out) ((void)(heading), memcpy(&(out), way, sizeof(way)))
/* (the harness's vector has no array beside its members) */
#define n i
#define vr_solid_undone(hand, muzzle, barrel) ((void)0)
#define vr_melee_way(other, graph, model, animation, left, way) ((void)(way))
#define vr_melee_touch(unit, eyes, head, held, metre, met) ((met)->kind = VR_TOUCH_FOE)
#include "under_test.inc"

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	int hand, melee, closed, moves;

	CASE("touches") {
		vr_view.gestures = TRUE;
		vr_view.main_hand = VR_HAND_RIGHT;
		vr_view.grip_valid[0] = vr_view.grip_valid[1] = TRUE;
		player.base.object.parent_object_index = NONE;
		player.base.unit.current_zoom_level = NONE;
		for (hand = 0; hand < VR_HAND_COUNT; hand++)
		{
			for (melee = 0; melee < 2; melee++)
			{
				for (closed = 0; closed < 2; closed++)
				{
					for (moves = 0; moves < 2; moves++)
					{
						player.biped.player_melee_ticks = (char)(melee * 9);
						fist[0] = fist[1] = stirs[0] = stirs[1] = 0;
						fist[hand] = closed;
						stirs[hand] = moves;
						vr_melee_update(0);
						CHECK(vr_view.touch[hand].kind == (moves && (closed || !melee) ? VR_TOUCH_FOE : VR_TOUCH_NONE),
							"hand %d, a melee %d, a fist %d, moving %d: %d", hand, melee, closed, moves, vr_view.touch[hand].kind);
						CHECK(vr_view.touch[!hand].kind == VR_TOUCH_NONE, "the other hand is still");
					}
				}
			}
		}
		/* dead, in a seat or in a film neither does */
		player.biped.player_melee_ticks = 0;
		player.base.object.parent_object_index = 3;
		vr_melee_update(0);
		CHECK(vr_view.touch[1].kind == VR_TOUCH_NONE, "seated");
		return 0;
	}
	return 2;
}
