#include <math.h>
#include <string.h>
#include "harness.h"
/* A shot's kick with the eye at the scope (port/linux/game/vr_scope_kick.c, whole). A weapon's nodes: the wrist, the
gun, its bolt; the plate is on the gun as the sniper rifle's is, and the shot's animation moves it as that one's does. */
#define VR_UNITS_PER_METRE 0.32808399f
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
typedef union { struct { real x, y, z; }; real n[3]; } test_point3d;
typedef union { struct { real i, j, k; }; real n[3]; } test_vector3d;
#define real_point3d test_point3d
#define real_vector3d test_vector3d
typedef struct { real scale; real_vector3d forward, left, up; real_point3d position; } real_matrix4x3;
#include "arms.inc"
#include "under_test.inc"

static float const screen[3] = { 0.1367f, -0.066f, -0.2735f };
/* the animation's: the plate ahead and up (mm), the barrel up (degrees), measured in the game's maps, every third frame */
static float const shot[7][3] = { { 0, 0, 0 }, { -45, 35, 6.8f }, { -2, 23, 8.1f }, { 59, -14, 4.2f }, { 116, -74, -5.1f },
	{ 132, -55, -4.7f }, { 137, -25, -3.1f } };
static real_matrix4x3 camera, nodes[3];
static float plate[3];

static void pitched(real_matrix4x3 *matrix, real degrees)
{
	real angle = degrees * 0.0174532925f;

	memset(matrix, 0, sizeof(*matrix));
	matrix->scale = 1.0f;
	matrix->forward.i = cosf(angle); matrix->forward.k = sinf(angle);
	matrix->left.j = 1.0f;
	matrix->up.i = -sinf(angle); matrix->up.k = cosf(angle);
}

/* the nodes with the plate `ahead` and `up` (mm) of its rest, turned `degrees` up */
static void posed(float ahead, float up, float degrees)
{
	real_matrix4x3 gun, local, plate_on_gun, turned;
	float metre = VR_UNITS_PER_METRE;

	pitched(&camera, 12.0f);
	camera.position.x = 40.0f; camera.position.y = -7.0f; camera.position.z = 2.0f;
	pitched(&gun, degrees);
	pitched(&plate_on_gun, 0.0f);
	plate_on_gun.position.x = 0.15f * metre; plate_on_gun.position.y = -0.03f * metre; plate_on_gun.position.z = 0.19f * metre;
	vr_arms_attach(&gun, &plate_on_gun, &turned);
	gun.position.x = (-screen[2] + ahead * 0.001f) * metre - turned.position.x;
	gun.position.y = -screen[0] * metre - turned.position.y;
	gun.position.z = (screen[1] + up * 0.001f) * metre - turned.position.z;
	vr_arms_attach(&camera, &gun, &nodes[1]);
	pitched(&local, 30.0f);
	local.position.x = -0.1f * metre;
	vr_arms_attach(&nodes[1], &local, &nodes[0]);
	pitched(&local, 0.0f);
	local.position.x = 0.07f * metre;
	vr_arms_attach(&nodes[1], &local, &nodes[2]);
	memcpy(plate, plate_on_gun.position.n, sizeof(plate));
}

/* how far the plate is from its rest now (mm), and the gun turned (degrees) */
static void off(float *far_, float *turned)
{
	real_matrix4x3 gun, on, at;
	float metre = VR_UNITS_PER_METRE, x, y, z;

	vr_arms_detach(&camera, &nodes[1], &gun);
	pitched(&on, 0.0f);
	memcpy(on.position.n, plate, sizeof(plate));
	vr_arms_attach(&gun, &on, &at);
	x = at.position.x + screen[2] * metre; y = at.position.y + screen[0] * metre; z = at.position.z - screen[1] * metre;
	*far_ = sqrtf(x * x + y * y + z * z) / metre * 1000.0f;
	*turned = fabsf(asinf(gun.forward.k)) * 57.29578f;
}

int main(int argc, char **argv)
{
	const char *case_name = argc > 1 ? argv[1] : "";
	real_matrix4x3 before[3], bolt;
	float far_, turned, most = 0.0f, kicked = 0.0f, last = 0.0f;
	int frame;

	posed(0.0f, 0.0f, 0.0f);
	memcpy(before, nodes, sizeof(before));
	vr_scope_kick(5, TRUE, &camera, screen, 1, 1.0f, nodes, 3);
	CHECK(!memcmp(before, nodes, sizeof(nodes)), "at rest it is as it is");
	CASE("kicks") {
		/* the whole shot at 90 frames a second: seen to kick, never off the eye (half the plate is 21 mm), no jump */
		for (frame = 0; frame <= 54; frame++)
		{
			int at = frame / 9 < 6 ? frame / 9 : 5;
			float part = frame / 9.0f - at;

			posed(shot[at][0] + (shot[at + 1][0] - shot[at][0]) * part, shot[at][1] + (shot[at + 1][1] - shot[at][1]) * part,
				shot[at][2] + (shot[at + 1][2] - shot[at][2]) * part);
			vr_scope_kick(5, FALSE, &camera, screen, 1, 1.0f, nodes, 3);
			off(&far_, &turned);
			most = fmaxf(most, far_);
			kicked = fmaxf(kicked, turned);
			CHECK(fabsf(far_ - last) < 6.0f, "no jump (%.1f mm at %d)", far_ - last, frame);
			last = far_;
			vr_arms_detach(&nodes[1], &nodes[2], &bolt);
			CHECK(fabsf(bolt.position.x - 0.07f * VR_UNITS_PER_METRE) < 0.0005f && fabsf(bolt.position.z) < 0.0005f,
				"what is on it goes with it");
		}
		CHECK(most > 9.0f && most < 12.1f, "a kick (%.1f mm at the most)", most);
		CHECK(kicked > 1.0f && kicked < 1.6f, "turned a little (%.2f degrees)", kicked);
	}
	else CASE("away") {
		/* the eye not at it: the animation's own; and half of it as the picture closes */
		posed(116.0f, -74.0f, -5.1f);
		memcpy(before, nodes, sizeof(before));
		vr_scope_kick(5, FALSE, &camera, screen, 1, 0.0f, nodes, 3);
		CHECK(!memcmp(before, nodes, sizeof(nodes)), "the animation's own");
		vr_scope_kick(5, FALSE, &camera, screen, 1, 0.5f, nodes, 3);
		off(&far_, &turned);
		CHECK(far_ > 60.0f && far_ < 90.0f, "half way there (%.1f mm)", far_);
	}
	else CASE("another") {
		/* a weapon never seen at rest; no such node */
		posed(116.0f, -74.0f, -5.1f);
		memcpy(before, nodes, sizeof(before));
		vr_scope_kick(6, FALSE, &camera, screen, 1, 1.0f, nodes, 3);
		vr_scope_kick(5, FALSE, &camera, screen, 3, 1.0f, nodes, 3);
		CHECK(!memcmp(before, nodes, sizeof(nodes)), "left as it is");
	}
	return 0;
}
