/*
VR_MATH.H

The headset's poses and fields of view in the game's terms (vr_math.c).
*/

#ifndef VR_MATH_H
#define VR_MATH_H

/* a pose in OpenXR's LOCAL space: metres, +x right, +y up, -z forward;
its orientation a unit quaternion (x, y, z, w) */
struct vr_pose
{
	float position[3];
	float orientation[4];
};

/* an eye's field as OpenXR gives it (XrFovf): radians, left and down
negative */
struct vr_fov
{
	float left, right, up, down;
};

/* the game's world units in a metre (one unit is 10 feet): the models'
lengths */
#define VR_UNITS_PER_METRE 0.32808399f
/* how large the world looks to the player (vr.world_scale; 1: as it is), and
the world units in one of the player's metres, the runtime's: what the head,
the hands and the room measure. At 1 exactly the models' */
#define VR_WORLD_SCALE_LEAST 0.75f
#define VR_WORLD_SCALE_MOST 1.5f
extern float vr_world_scale;
extern float vr_player_metre;
/* sets both, `scale` held to its limits (1 for what is no number); returns
whether they changed */
int vr_world_scale_set(float scale);

/* q turning v */
void vr_rotate(const float q[4], const float v[3], float out[3]);
/* a turned by b (b first, then a) */
void vr_quaternion_multiply(const float a[4], const float b[4], float out[4]);
/* the turn whose matrix's columns are the axes x, y and z (orthonormal,
right-handed) */
void vr_quaternion_from_axes(const float x[3], const float y[3], const float z[3], float orientation[4]);
/* the shortest turn from one direction to another (each of length 1); half
a turn about an axis across `from` when they are opposite */
void vr_quaternion_between(const float from[3], const float to[3], float out[4]);
/* `t` of the way from turn a to turn b (0 to 1), the shorter way round,
of length 1 (normalised: close to the true arc for the small turns it is
given) */
void vr_quaternion_toward(const float a[4], const float b[4], float t, float out[4]);
/* the angle (radians, 0 to pi) between two turns */
float vr_quaternion_angle(const float a[4], const float b[4]);

/* a turn steadied against a hand's tremor (vr_steady): low-passed, at rest
below VR_STEADY_CUTOFF hertz, the cutoff rising with the turn's speed so
that a quick swing lags little (a "1 euro" filter's rule). `valid` 0
starts it over at the next turn given */
struct vr_steady
{
	float raw[4];
	float steady[4];
	float speed;
	int valid;
};

/* the turn `raw` of this frame, `seconds` after the last, steadied into
`out` (raw itself as it starts over, or when either is not finite) */
void vr_steady(struct vr_steady *state, const float raw[4], float seconds, float out[4]);

/* a LOCAL direction or offset in the game's axes (+x forward, +y left, +z
up) for a viewer whose heading is `yaw` (radians, growing to the left from
the world's +x) */
void vr_local_to_world(const float local[3], float yaw, float out[3]);
/* the inverse: a direction or offset in the game's axes as a LOCAL one */
void vr_world_to_local(const float world[3], float yaw, float out[3]);

/* where a pose looks from in the game's world: `anchor` (world units) moved
by the pose's offset from `origin` (LOCAL metres), and its forward and up,
turned by the heading `yaw` */
void vr_pose_view(const struct vr_pose *pose, const float origin[3], const float anchor[3], float yaw,
	float out_position[3], float out_forward[3], float out_up[3]);

/* an eye's field as render_camera_build_frustum's bounds (x0, x1, y0, y1)
for a camera of a 90-degree vertical field of view whose viewport is
`aspect` (width over height): it spans x as bounds times aspect times the
field's tangent (1), and y as bounds times the tangent */
void vr_fov_bounds(const struct vr_fov *fov, float aspect, float bounds[4]);
/* the bounds covering both eyes' (x0, x1, y0, y1), widened by `margin` */
void vr_bounds_union(const float a[4], const float b[4], float margin, float out[4]);

/* the yaw (radians, from the world's +x toward +y) of a direction in the
game's axes, or `otherwise` when it is (nearly) straight up or down */
float vr_yaw_of(const float direction[3], float otherwise);
/* an angle wrapped to -pi..pi */
float vr_wrap_angle(float angle);

/* the right and up of a picture at `at` that faces the eye (at the origin)
and stands along `world_up`, a unit vector; straight above the eye or below
it, where nothing stands, along the view's own up. In a view's space, +x its
right and +y its up */
void vr_upright_axes(const float at[3], const float world_up[3], float right[3], float up[3]);

/* the offset held to `reach` metres, its direction kept; returns whether it
was shortened */
int vr_limit_reach(float offset[3], float reach);

/* whether every value is finite */
int vr_finite(const float *values, int count);

/* a driver's steering by the stick (vr.vehicle_steering "drive"): the
facing's turn from the vehicle's forward (radians, to the left) for the
stick's sideways push `x` (-1 to 1, right positive), in proportion up to the
wheels' limits as the vehicle's definition has them (degrees, left positive
and right negative); mirrored while the vehicle backs, as the game turns the
wheels against the facing then, so that they turn as the stick does */
float vr_drive_steer(float x, float left_limit, float right_limit, int backing);

/* the heading (radians, in the world) of a facing pitched `pitch` that a
vehicle takes as `steer` from its own forward: the game measures that angle
about the vehicle's up, from its left (vehicles.c), so that on a hull that
leans a facing up or down is off to a side too, and the vehicle would turn
for as long as its driver aims or looks there */
float vr_drive_heading(const float forward[3], const float up[3], float steer, float pitch);
/* a two-bone arm (in any one frame of axes): the elbow of an arm from
`shoulder` to `wrist`, its bones `upper` and `lower` long, bent toward
`bend` (a direction off the line between them). A wrist beyond the arm's
reach, or nearer than its folded length, moves the shoulder along that
line until it is reached. 1 when the shoulder moved, 0 when not, -1 for
what makes no arm (nothing changed) */
int vr_arm_elbow(float shoulder[3], const float wrist[3], float upper, float lower, const float bend[3],
	float elbow[3]);
/* a throw's velocity (LOCAL's axes, y up) as the thrower meant it: an arm
lets go after its hand has begun to come down, so the way is raised by about
10 degrees, less the steeper it is, none straight up or down; as fast */
void vr_throw_lift(float velocity[3]);
/* a facing (the game's axes) no steeper than the game's own, 85.5 degrees */
void vr_facing_limit(float facing[3]);
/* the angle (radians, -pi to pi) the rotation `q` turns about the unit
`axis`: its twist, the part of it about that axis */
float vr_twist_about(const float q[4], const float axis[3]);

#endif
