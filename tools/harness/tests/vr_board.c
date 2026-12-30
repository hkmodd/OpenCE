#include <math.h>
#include "harness.h"
/* A vehicle got in by hand: how far a headset's player's hand is from taking
hold of a seat's wheel, gun or middle (port/linux/game/vr_view.c's
vr_board_miss), and the seat that it chooses where this machine decides
(vr_board_distance). A metre is a world unit here; the eyes are at the
origin, looking along x. */
enum { VR_HAND_LEFT = 0, VR_HAND_RIGHT, VR_HAND_COUNT };
typedef struct { real_point3d position; } vr_place;
static struct
{
	int stereo, hand_aiming, main_hand;
	long unit_index;
	int grip_valid[VR_HAND_COUNT];
	vr_place grips[VR_HAND_COUNT];
	vr_place head_camera;
} vr_view;
static real vr_player_metre = 1.0f;
/* the world: the setting, whether a host decides, the hands' weapons, the
seats' handholds (seat 9: none) */
static boolean gestures, client;
static int physical, holding, off_holding;
static int in_hand[VR_HAND_COUNT], magazine, on_weapon;
static struct { int held[VR_HAND_COUNT]; } helmet;
static int vr_input_grenade_held(int hand){return in_hand[hand] == 1;}
static int vr_input_catch_held(int hand){return in_hand[hand] == 2;}
#define vr_input_helmet() (&helmet)
static int vr_input_magazine_held(int *hand){(void)hand;return magazine;}
static int vr_weapon_hands(void){return on_weapon;}
static real_point3d handholds[3];
static boolean config_boolean(char const *name){(void)name;return gestures;}
static boolean network_game_distributed_client(void){return client;}
static int vr_input_physical(void){return physical;}
static int vr_input_holding(void){return holding;}
static int vr_input_off_holding(int *side, float *trigger, unsigned long *transfers)
{(void)side;(void)trigger;(void)transfers;return off_holding;}
static boolean vr_seat_handhold(long vehicle_index, short seat_index, real_point3d *place)
{
	(void)vehicle_index;
	if (seat_index == 9)
		return FALSE;
	*place = handholds[seat_index];
	return TRUE;
}
/* the engine's vector maths, in short */
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
static void vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *vector)
{
	vector->i = b->x - a->x;
	vector->j = b->y - a->y;
	vector->k = b->z - a->z;
}
static real dot_product3d(real_vector3d const *a, real_vector3d const *b){return a->i * b->i + a->j * b->j + a->k * b->k;}
static real normalize3d(real_vector3d *vector)
{
	real length = (real)sqrt(dot_product3d(vector, vector));

	vector->i /= length;
	vector->j /= length;
	vector->k /= length;
	return length;
}
static real distance3d(real_point3d const *a, real_point3d const *b)
{
	real_vector3d apart;

	vector_from_points3d(a, b, &apart);
	return (real)sqrt(dot_product3d(&apart, &apart));
}
#include "under_test.inc"

static real_point3d at(real x, real y, real z)
{
	real_point3d point;

	point.x = x;
	point.y = y;
	point.z = z;
	return point;
}

static void world(void)
{
	vr_view.stereo = vr_view.hand_aiming = 1;
	vr_view.main_hand = VR_HAND_RIGHT;
	vr_view.unit_index = 5;
	vr_view.grip_valid[VR_HAND_LEFT] = vr_view.grip_valid[VR_HAND_RIGHT] = 1;
	vr_view.head_camera.position = at(0.0f, 0.0f, 0.0f);
	vr_view.grips[VR_HAND_LEFT].position = at(0.3f, 0.2f, -0.4f);
	vr_view.grips[VR_HAND_RIGHT].position = at(0.3f, -0.2f, -0.4f);
	gestures = TRUE;
	client = FALSE;
	physical = holding = 1;
	off_holding = 0;
	/* the wheel, the passenger's middle nearly behind it, the gun above */
	handholds[0] = at(1.4f, 0.0f, 0.0f);
	handholds[1] = at(2.0f, 0.1f, 0.0f);
	handholds[2] = at(1.5f, 0.0f, 1.2f);
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	real_point3d wheel = at(1.4f, 0.0f, 0.0f);

	world();
	CASE("near") {
		wheel = at(0.3f, 0.2f, 0.0f);
		CHECK(vr_board_miss(VR_HAND_LEFT, &wheel) >= 0.0f, "a hand 40 cm under it");
		wheel = at(0.3f, 0.2f, 0.1f);
		CHECK(vr_board_miss(VR_HAND_LEFT, &wheel) < 0.0f, "one 50 cm under it, by the body");
		vr_view.grip_valid[VR_HAND_LEFT] = 0;
		wheel = at(0.3f, 0.2f, -0.4f);
		CHECK(vr_board_miss(VR_HAND_LEFT, &wheel) < 0.0f, "one not seen");
	}
	CASE("stretched") {
		CHECK(vr_board_miss(VR_HAND_LEFT, &wheel) < 0.0f, "a hand at rest");
		vr_view.grips[VR_HAND_LEFT].position = at(0.6f, 0.1f, 0.1f);
		CHECK(vr_board_miss(VR_HAND_LEFT, &wheel) >= 0.0f, "one stretched out over it");
		vr_view.grips[VR_HAND_LEFT].position = at(0.6f, 0.25f, 0.0f);
		CHECK(vr_board_miss(VR_HAND_LEFT, &wheel) < 0.0f, "one stretched out beside it");
		vr_view.grips[VR_HAND_LEFT].position = at(0.3f, 0.0f, 0.0f);
		CHECK(vr_board_miss(VR_HAND_LEFT, &wheel) < 0.0f, "one before the face, the arm bent");
		vr_view.grips[VR_HAND_LEFT].position = at(-0.6f, 0.0f, 0.0f);
		CHECK(vr_board_miss(VR_HAND_LEFT, &wheel) < 0.0f, "one stretched out away from it");
		vr_view.grips[VR_HAND_LEFT].position = at(0.6f, 0.0f, 0.0f);
		wheel = at(2.7f, 0.0f, 0.0f);
		CHECK(vr_board_miss(VR_HAND_LEFT, &wheel) < 0.0f, "a wheel too far");
	}
	CASE("seat") {
		CHECK(vr_board_distance(5, 7, 0, 0.8f) == 0.8f, "the hands at rest: the game's distance");
		vr_view.grips[VR_HAND_LEFT].position = at(0.6f, 0.02f, 0.0f);
		CHECK(vr_board_distance(5, 7, 0, 0.8f) < 0.01f, "the wheel reached for comes first");
		CHECK(vr_board_distance(5, 7, 0, 0.8f) < vr_board_distance(5, 7, 1, 0.1f),
			"before the seat behind it, on the same line");
		CHECK(vr_board_distance(5, 7, 2, 0.5f) == 0.5f, "the gun, not reached for");
		vr_view.grips[VR_HAND_LEFT].position = at(0.45f, 0.0f, 0.36f);
		CHECK(vr_board_distance(5, 7, 2, 0.5f) < 0.01f, "the gun reached for");
		CHECK(vr_board_distance(5, 7, 0, 0.5f) == 0.5f, "the wheel no more");
		CHECK(vr_board_distance(5, 7, 9, 0.5f) == 0.5f, "a seat with no handhold");
	}
	CASE("whose") {
		vr_view.grips[VR_HAND_LEFT].position = at(0.6f, 0.0f, 0.0f);
		CHECK(vr_board_distance(6, 7, 0, 0.8f) == 0.8f, "another's body");
		client = TRUE;
		CHECK(vr_board_distance(5, 7, 0, 0.8f) == 0.8f, "a server's client, whose host chooses");
		client = FALSE;
		gestures = FALSE;
		CHECK(vr_board_distance(5, 7, 0, 0.8f) == 0.8f, "no gestures");
		gestures = TRUE;
		off_holding = 1;
		CHECK(vr_board_distance(5, 7, 0, 0.8f) == 0.8f, "a hand with a weapon");
		vr_view.grips[VR_HAND_LEFT].position = at(0.3f, 0.2f, -0.4f);
		vr_view.grips[VR_HAND_RIGHT].position = at(0.6f, 0.0f, 0.0f);
		CHECK(vr_board_distance(5, 7, 0, 0.8f) == 0.8f, "the main hand with its weapon");
		holding = 0;
		CHECK(vr_board_distance(5, 7, 0, 0.8f) < 0.01f, "the main hand empty");
		for (in_hand[VR_HAND_RIGHT] = 1; in_hand[VR_HAND_RIGHT] <= 2; in_hand[VR_HAND_RIGHT]++)
			CHECK(vr_board_distance(5, 7, 0, 0.8f) == 0.8f, "a grenade in it: %d", in_hand[VR_HAND_RIGHT]);
		in_hand[VR_HAND_RIGHT] = 0;
		helmet.held[VR_HAND_RIGHT] = 1;
		CHECK(vr_board_distance(5, 7, 0, 0.8f) == 0.8f, "the helmet in it");
		helmet.held[VR_HAND_RIGHT] = 0;
		/* the other hand with no weapon of its own */
		holding = 1;
		off_holding = 0;
		vr_view.grips[VR_HAND_LEFT].position = at(0.6f, 0.0f, 0.0f);
		vr_view.grips[VR_HAND_RIGHT].position = at(0.3f, 0.2f, -0.4f);
		CHECK(vr_board_distance(5, 7, 0, 0.8f) < 0.01f, "the other hand empty");
		magazine = 1;
		CHECK(vr_board_distance(5, 7, 0, 0.8f) == 0.8f, "a magazine in it");
		magazine = 0;
		on_weapon = 1;
		CHECK(vr_board_distance(5, 7, 0, 0.8f) == 0.8f, "it holds the main hand's weapon");
		on_weapon = 0;
	}
	return 0;
}
