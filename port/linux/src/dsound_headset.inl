/* ---------- the headset's ears

In a headset (display.vr) the listener is the player's own head, which turns
at up to 300 degrees a second and more, and most of what the player does is
heard from his hands, closer than anything on a screen. Three things follow,
none of which runs without a headset.

The head between the frames. A voice's place is kept in the room, not from
the head: the game gives it from the head once a frame (SetPosition,
dsound_sdl_headset's pose), and the room is what stands still as the head
turns. The mix then goes HEADSET_BLOCK frames at a time, each with the ears
where the head will be as the block plays: the frame's pose carried on at the
speed the head had between the last two (headset_listen), no further than
HEADSET_AHEAD_MOST. The gains, the filters and the delays ramp over the whole
of each block, so they move in one line through the blocks: at the mix's
own rhythm a turn at 300 degrees a second went by steps of 3.2 degrees. What
moves itself goes from place to place in the time between two of the game's
frames (headset_glide).

Near sources. The table (dsound_xbox_hrtf.inl) is of sounds 2 m away, and
closer than 76 cm the mixer faded it to the middle of the head: a weapon in
the hands had no side. Here each ear's level in each band is the table's
times the distance variation function of a rigid sphere (Kan, Jin and van
Schaik, "A psychophysical evaluation of near-field head-related transfer
functions synthesized using a distance variation function", J. Acoust. Soc.
Am. 125(4), 2009): the pressure on the sphere at the ear from a point source
that near over that from one as far as the table's, by Duda and Martens's
series ("Range dependence of the response of a spherical head model", J.
Acoust. Soc. Am. 104(5), 1998, equation 3 and its appendix's recursion). The
time between the ears is the table's times what the way round the same sphere
(Woodworth's) gains by the distance. The two ears together keep the power
they had: how loud a sound is stays the game's (its minimum distance), what
the distance changes is the difference between the ears.

The delays go by fractions of a frame (hrtf_read): the Xbox's whole ones are
2.7 degrees a step ahead. A stereo voice of a sound in the world (the bullets'
impacts) goes through the same ears, its two channels' middle: panned, it had
neither height nor back. */

#define HEADSET_BLOCK 128
/* (metres; a head's radius, Duda and Martens's) */
#define HEADSET_RADIUS 0.0875f
/* closer than this many radii is inside the head, or as good: from there the
ears grow alike towards its middle */
#define HEADSET_NEAREST 1.15f
/* how far the table's sounds were, in radii (2 m) */
#define HEADSET_TABLE_DISTANCE 23.0f
#define HEADSET_NEAR_ROWS 11
#define HEADSET_NEAR_ANGLES 19
#define HEADSET_NEAR_TERMS 90
/* a block's sound leaves the headphones this much later than the pose's
picture leaves the display, both counted from when each was given (seconds):
the device's buffers, 10 ms and the driver's, and the limiter, less the two or
so frames the runtime predicts its pose for */
#define HEADSET_LATER 0.005
/* the pose is carried on no further than this (seconds): a game that stops
for longer leaves the ears where they were going */
#define HEADSET_AHEAD_MOST 0.045
/* faster than this is no head but tracking that jumped (radians and metres a
second) */
#define HEADSET_TURN_MOST 25.0f
#define HEADSET_MOVE_MOST 6.0f
/* how much of the newest speed counts, the rest the last ones' */
#define HEADSET_SPEED_NEW 0.6f

#ifndef HEADSET_SECONDS
static double headset_seconds(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (double)now.tv_sec + (double)now.tv_nsec * 1.0e-9;
}
#define HEADSET_SECONDS() headset_seconds()
#endif

static struct
{
	/* the last frame's pose, in the mixer's axes (right, up, ahead; the
	game's units), how fast it turns (radians a second about each axis) and
	moves, when it was given and how long after the one before */
	float position[3], front[3], top[3];
	float turn[3], move[3];
	double at;
	/* the game's own listener, which its voices are placed from (it stands
	still, looking along the game's x: sound_manager.c gives every place from
	the listener), kept to be put back */
	float game_position[3], game_front[3], game_top[3];
	float period;
	/* when the next block begins, by a clock that goes as the device does */
	double clock;
	BOOL clock_valid;
	/* the sphere's (headset_near_initialize): dB by the distance (one over
	it in radii: headset_near_rows, the first the table's own), the angle from
	the ear's axis (every 10 degrees) and the band */
	BOOL near_valid;
	float near_field[HEADSET_NEAR_ROWS][HEADSET_NEAR_ANGLES][HRTF_BANDS];
} headset;

/* (IDirectSound's setters: the game's listener, while the player's own is heard by) */
#define HEADSET_GAME(part) headset.game_##part

static const float headset_near_rows[HEADSET_NEAR_ROWS] =
	{ 1.0f / HEADSET_TABLE_DISTANCE, 0.08f, 0.16f, 0.24f, 0.32f, 0.42f, 0.52f, 0.62f, 0.72f, 0.80f, 1.0f / HEADSET_NEAREST };

/* the power on a rigid sphere at each angle of the table from the ear's
axis, of a point source `distance` radii from its middle, over what it would
be there with no sphere; `wave` is the frequency (its wave number times the
radius) */
static void headset_sphere(double wave, double distance, double power[HEADSET_NEAR_ANGLES])
{
	double real[HEADSET_NEAR_ANGLES] = { 0 }, imaginary[HEADSET_NEAR_ANGLES] = { 0 };
	double before[HEADSET_NEAR_ANGLES], legendre[HEADSET_NEAR_ANGLES], cosine[HEADSET_NEAR_ANGLES];
	/* the spherical Hankel functions of the last order and this one, at the
	source and at the surface */
	double far_wave = wave * distance;
	double source[2][2], surface[2][2];
	int angle, order, part;

	for (angle = 0; angle < HEADSET_NEAR_ANGLES; angle++)
	{
		cosine[angle] = cos(angle * (3.14159265358979 / (HEADSET_NEAR_ANGLES - 1)));
		before[angle] = 0.0;
		legendre[angle] = 1.0;
	}
	/* (order -1 is cos x / x and sin x / x) */
	source[0][0] = cos(far_wave) / far_wave;
	source[0][1] = sin(far_wave) / far_wave;
	source[1][0] = sin(far_wave) / far_wave;
	source[1][1] = -cos(far_wave) / far_wave;
	surface[0][0] = cos(wave) / wave;
	surface[0][1] = sin(wave) / wave;
	surface[1][0] = sin(wave) / wave;
	surface[1][1] = -cos(wave) / wave;
	for (order = 0; order < HEADSET_NEAR_TERMS; order++)
	{
		double slope[2], size, ratio[2], most;

		/* (the high orders' squares are past a double: over the larger part) */
		for (part = 0; part < 2; part++)
			slope[part] = surface[0][part] - (order + 1) / wave * surface[1][part];
		most = fabs(slope[0]) > fabs(slope[1]) ? fabs(slope[0]) : fabs(slope[1]);
		slope[0] /= most;
		slope[1] /= most;
		size = slope[0] * slope[0] + slope[1] * slope[1];
		ratio[0] = (source[1][0] / most * slope[0] + source[1][1] / most * slope[1]) / size;
		ratio[1] = (source[1][1] / most * slope[0] - source[1][0] / most * slope[1]) / size;
		for (angle = 0; angle < HEADSET_NEAR_ANGLES; angle++)
		{
			double next;

			real[angle] += (2 * order + 1) * legendre[angle] * ratio[0];
			imaginary[angle] += (2 * order + 1) * legendre[angle] * ratio[1];
			next = ((2 * order + 1) * cosine[angle] * legendre[angle] - order * before[angle]) / (order + 1);
			before[angle] = legendre[angle];
			legendre[angle] = next;
		}
		for (part = 0; part < 2; part++)
		{
			double next = (2 * order + 1) / far_wave * source[1][part] - source[0][part];

			source[0][part] = source[1][part];
			source[1][part] = next;
			next = (2 * order + 1) / wave * surface[1][part] - surface[0][part];
			surface[0][part] = surface[1][part];
			surface[1][part] = next;
		}
	}
	for (angle = 0; angle < HEADSET_NEAR_ANGLES; angle++)
	{
		power[angle] = (real[angle] * real[angle] + imaginary[angle] * imaginary[angle]) *
			(distance / wave) * (distance / wave);
	}
}

/* (once, as the headset is first worn: 9 ms) */
static void headset_near_initialize(void)
{
	/* each band's ends, and frequencies in it */
	static const float ends[HRTF_BANDS + 1] = { 150, 500, 1000, 2000, 3000, 4500, 6700, 10000, 14000, 18000 };
	int band, row, angle, part;

	for (band = 0; band < HRTF_BANDS; band++)
	{
		double far_power[HEADSET_NEAR_ANGLES] = { 0 }, power[HEADSET_NEAR_ANGLES], total[HEADSET_NEAR_ANGLES];

		for (row = 0; row < HEADSET_NEAR_ROWS; row++)
		{
			memset(total, 0, sizeof(total));
			for (part = 0; part < 4; part++)
			{
				double hertz = ends[band] * pow(ends[band + 1] / ends[band], (part + 0.5) / 4.0);

				headset_sphere(2.0 * 3.14159265358979 * hertz * HEADSET_RADIUS / 343.0,
					1.0 / headset_near_rows[row], power);
				for (angle = 0; angle < HEADSET_NEAR_ANGLES; angle++)
					total[angle] += power[angle];
			}
			for (angle = 0; angle < HEADSET_NEAR_ANGLES; angle++)
			{
				if (!row)
					far_power[angle] = total[angle];
				headset.near_field[row][angle][band] = (float)(10.0 * log10(total[angle] / far_power[angle]));
			}
		}
	}
	headset.near_valid = TRUE;
}

/* what the nearness of a source `distance` radii away adds to an ear's
bands (dB), `cosine` that of its angle from the ear's axis */
static void headset_near(float distance, float cosine, float decibels[HRTF_BANDS])
{
	float reach = 1.0f / (distance < HEADSET_NEAREST ? HEADSET_NEAREST : distance);
	float angle, blend, turn;
	int row, step, band;

	for (row = 0; row < HEADSET_NEAR_ROWS - 2 && reach > headset_near_rows[row + 1]; row++)
		;
	blend = (reach - headset_near_rows[row]) / (headset_near_rows[row + 1] - headset_near_rows[row]);
	blend = blend < 0.0f ? 0.0f : blend > 1.0f ? 1.0f : blend;
	cosine = cosine < -1.0f ? -1.0f : cosine > 1.0f ? 1.0f : cosine;
	angle = acosf(cosine) * ((HEADSET_NEAR_ANGLES - 1) / 3.14159265f);
	step = angle < HEADSET_NEAR_ANGLES - 1 ? (int)angle : HEADSET_NEAR_ANGLES - 2;
	turn = angle - (float)step;
	for (band = 0; band < HRTF_BANDS; band++)
	{
		float near_side = headset.near_field[row][step][band] +
			(headset.near_field[row][step + 1][band] - headset.near_field[row][step][band]) * turn;
		float far_side = headset.near_field[row + 1][step][band] +
			(headset.near_field[row + 1][step + 1][band] - headset.near_field[row + 1][step][band]) * turn;

		decibels[band] = near_side + (far_side - near_side) * blend;
	}
}

/* how far a sound goes to an ear, in radii, round the sphere where it
cannot see it */
static float headset_way(float distance, float cosine)
{
	float horizon;

	if (cosine * distance >= 1.0f)
		return sqrtf(distance * distance + 1.0f - 2.0f * distance * cosine);
	horizon = acosf(1.0f / distance);
	return sqrtf(distance * distance - 1.0f) + acosf(cosine < -1.0f ? -1.0f : cosine) - horizon;
}

/* hrtf_place for the headset: from the middle between the ears, in the
game's units */
static void headset_place(float right, float up, float ahead, float distance, struct hrtf_parameters *parameters)
{
	float radii = distance * listener.distance_factor / HEADSET_RADIUS, strength = 1.0f, delay_scale = 1.0f, side;
	float azimuth = 0.0f, elevation = 0.0f, far_power = 0.0f, power = 0.0f, scale;
	struct hrtf_direction direction;
	int mirrored = 0, ear, band;

	if (radii < HEADSET_NEAREST)
	{
		strength = radii / HEADSET_NEAREST;
		radii = HEADSET_NEAREST;
	}
	side = distance > 1.0e-5f ? right / distance : 0.0f;
	if (distance > 1.0e-5f)
	{
		azimuth = (180.0f / 3.14159265f) * atan2f(fabsf(right), ahead);
		elevation = (180.0f / 3.14159265f) * atan2f(up, sqrtf(right * right + ahead * ahead));
		mirrored = right < 0.0f;
	}
	hrtf_lookup(azimuth, elevation, &direction);
	for (ear = 0; ear < 2; ear++)
	{
		const float *decibels = ear == mirrored ? direction.left : direction.right;
		float near_field[HRTF_BANDS], gain[HRTF_BANDS];

		headset_near(radii, ear ? side : -side, near_field);
		for (band = 0; band < HRTF_BANDS; band++)
		{
			float table = powf(10.0f, strength * decibels[band] / 20.0f);

			parameters->decibels[ear][band] = strength * (decibels[band] + near_field[band]);
			gain[band] = powf(10.0f, parameters->decibels[ear][band] / 20.0f);
			far_power += table * table;
			power += gain[band] * gain[band];
		}
		for (band = 0; band < HRTF_BANDS - 1; band++)
			parameters->weights[ear][band] = gain[band] - gain[band + 1];
		parameters->weights[ear][HRTF_BANDS - 1] = gain[HRTF_BANDS - 1];
	}
	scale = sqrtf(far_power / power);
	for (ear = 0; ear < 2; ear++)
	{
		for (band = 0; band < HRTF_BANDS; band++)
			parameters->weights[ear][band] *= scale;
	}
	/* (straight ahead neither ear is later, near or far) */
	if (fabsf(side) > 1.0e-3f)
	{
		delay_scale = (headset_way(radii, -fabsf(side)) - headset_way(radii, fabsf(side))) /
			(headset_way(HEADSET_TABLE_DISTANCE, -fabsf(side)) - headset_way(HEADSET_TABLE_DISTANCE, fabsf(side)));
	}
	parameters->delay[mirrored] = strength * delay_scale * direction.delay;
	parameters->delay[!mirrored] = 0.0f;
}

/* `place` from the head, as the game gives it, to the room's: `position` 1
for a place, 0 for a velocity */
static void headset_to_room(const float place[3], float position, float room[3])
{
	float offset[3], game_right[3], right[3], along[3];
	int axis;

	for (axis = 0; axis < 3; axis++)
	{
		int next = (axis + 1) % 3, last = (axis + 2) % 3;

		offset[axis] = place[axis] - position * headset.game_position[axis];
		game_right[axis] = headset.game_top[next] * headset.game_front[last] -
			headset.game_top[last] * headset.game_front[next];
		right[axis] = headset.top[next] * headset.front[last] - headset.top[last] * headset.front[next];
	}
	along[0] = dot3(offset, game_right);
	along[1] = dot3(offset, headset.game_top);
	along[2] = dot3(offset, headset.game_front);
	for (axis = 0; axis < 3; axis++)
	{
		room[axis] = position * headset.position[axis] + along[0] * right[axis] + along[1] * headset.top[axis] +
			along[2] * headset.front[axis];
	}
}

/* a voice's new place: heard there at once if it is not heard yet, else
gone to by the game's next frame */
static void headset_stream_moved(struct sdl_stream *stream, const float place[3])
{
	headset_to_room(place, 1.0f, stream->position);
	stream->glide_frames = stream->gains_valid ? (unsigned long)(headset.period * OUTPUT_RATE) : 0;
	if (!stream->glide_frames)
		memcpy(stream->heard, stream->position, sizeof(stream->heard));
}

static void headset_glide(struct sdl_stream *stream, unsigned long frames)
{
	float share = frames < stream->glide_frames ? (float)frames / (float)stream->glide_frames : 1.0f;
	int axis;

	for (axis = 0; axis < 3; axis++)
		stream->heard[axis] += (stream->position[axis] - stream->heard[axis]) * share;
	stream->glide_frames -= frames < stream->glide_frames ? frames : stream->glide_frames;
}

/* v turned by `turn` (radians about each axis) */
static void headset_turned(const float v[3], const float turn[3], float out[3])
{
	float angle = sqrtf(dot3(turn, turn)), axis[3], along, cosine = cosf(angle), sine = sinf(angle);
	int index;

	if (angle < 1.0e-6f)
	{
		memcpy(out, v, 3 * sizeof(float));
		return;
	}
	for (index = 0; index < 3; index++)
		axis[index] = turn[index] / angle;
	along = dot3(axis, v) * (1.0f - cosine);
	for (index = 0; index < 3; index++)
	{
		int next = (index + 1) % 3, last = (index + 2) % 3;

		out[index] = v[index] * cosine + (axis[next] * v[last] - axis[last] * v[next]) * sine + axis[index] * along;
	}
}

/* the mix begins: its clock follows the time, past the callbacks' own
unevenness */
static void headset_clock(void)
{
	double now = HEADSET_SECONDS(), late = now - headset.clock;

	if (!headset.clock_valid || late > 0.04 || late < -0.04)
		headset.clock = now;
	else
		headset.clock += late * 0.1;
	headset.clock_valid = TRUE;
}

/* the ears where the head will be as the block of `frames` ends */
static void headset_listen(unsigned long frames)
{
	double ahead;
	float turn[3];
	int axis;

	headset.clock += (double)frames / OUTPUT_RATE;
	ahead = headset.clock - headset.at + HEADSET_LATER;
	ahead = ahead < 0.0 ? 0.0 : ahead > HEADSET_AHEAD_MOST ? HEADSET_AHEAD_MOST : ahead;
	for (axis = 0; axis < 3; axis++)
	{
		turn[axis] = headset.turn[axis] * (float)ahead;
		listener.position[axis] = headset.position[axis] + headset.move[axis] * (float)ahead;
	}
	headset_turned(headset.front, turn, listener.front);
	headset_turned(headset.top, turn, listener.top);
}

/* (the game's thread, once a frame, before it places its sounds:
vr_sound.c) the middle between the player's ears in the room, right, up and
ahead in the game's units, and the ways they face; `seconds` since the pose
before, 0 for one it does not go on from (a recentre). NULL: no headset, the
listener the game's again */
void dsound_sdl_headset(const float position[3], const float front[3], const float top[3], float seconds)
{
	int axis;

	/* (the table is this thread's until the headset is on) */
	if (position && !headset.near_valid)
		headset_near_initialize();
	pthread_mutex_lock(&mixer_lock);
	if (!position)
	{
		if (headset_worn)
		{
			memcpy(listener.position, headset.game_position, sizeof(listener.position));
			memcpy(listener.front, headset.game_front, sizeof(listener.front));
			memcpy(listener.top, headset.game_top, sizeof(listener.top));
		}
		headset_worn = headset.clock_valid = FALSE;
		pthread_mutex_unlock(&mixer_lock);
		return;
	}
	if (!headset_worn)
	{
		memcpy(headset.game_position, listener.position, sizeof(listener.position));
		memcpy(headset.game_front, listener.front, sizeof(listener.front));
		memcpy(headset.game_top, listener.top, sizeof(listener.top));
	}
	if (!headset_worn || seconds <= 0.0f || seconds > 0.1f)
	{
		memset(headset.turn, 0, sizeof(headset.turn));
		memset(headset.move, 0, sizeof(headset.move));
		headset.period = 0.0f;
	}
	else
	{
		/* the turn from the last pose to this: its axis times its sine is half
		the sum of each axis's cross with where it went */
		float turn[3] = { 0, 0, 0 }, move[3], sine, cosine = -1.0f, speed;
		const float *from[3], *to[3];
		float right_from[3], right_to[3];
		int index;

		for (axis = 0; axis < 3; axis++)
		{
			int next = (axis + 1) % 3, last = (axis + 2) % 3;

			right_from[axis] = headset.top[next] * headset.front[last] - headset.top[last] * headset.front[next];
			right_to[axis] = top[next] * front[last] - top[last] * front[next];
			move[axis] = (position[axis] - headset.position[axis]) / seconds;
		}
		from[0] = right_from;
		from[1] = headset.top;
		from[2] = headset.front;
		to[0] = right_to;
		to[1] = top;
		to[2] = front;
		for (index = 0; index < 3; index++)
		{
			cosine += dot3(from[index], to[index]);
			for (axis = 0; axis < 3; axis++)
			{
				int next = (axis + 1) % 3, last = (axis + 2) % 3;

				turn[axis] += 0.5f * (from[index][next] * to[index][last] - from[index][last] * to[index][next]);
			}
		}
		sine = sqrtf(dot3(turn, turn));
		speed = sine > 1.0e-6f ? atan2f(sine, 0.5f * cosine) / (sine * seconds) : 1.0f / seconds;
		if (sine * speed > HEADSET_TURN_MOST ||
			sqrtf(dot3(move, move)) * listener.distance_factor > HEADSET_MOVE_MOST)
		{
			memset(headset.turn, 0, sizeof(headset.turn));
			memset(headset.move, 0, sizeof(headset.move));
		}
		else
		{
			for (axis = 0; axis < 3; axis++)
			{
				headset.turn[axis] += (turn[axis] * speed - headset.turn[axis]) * HEADSET_SPEED_NEW;
				headset.move[axis] += (move[axis] - headset.move[axis]) * HEADSET_SPEED_NEW;
			}
		}
		headset.period = seconds;
	}
	memcpy(headset.position, position, sizeof(headset.position));
	memcpy(headset.front, front, sizeof(headset.front));
	memcpy(headset.top, top, sizeof(headset.top));
	headset.at = HEADSET_SECONDS();
	headset_worn = TRUE;
	pthread_mutex_unlock(&mixer_lock);
}
