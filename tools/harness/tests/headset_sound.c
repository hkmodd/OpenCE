/*
HEADSET_SOUND.C (test)

The mixer's listener in a headset (port/linux/src/dsound_headset.inl in the
real mixer, which test_headset_sound.py takes as under_test.inc as
test_mixer.py does), by what comes out at each ear:
	- "sphere": the pressure on the rigid sphere against its closed limit at
	  low frequencies, and what it gives an ear by the distance;
	- "sweep": round the head 2 m away, the time and the level between the ears
	  against the table's, the signs of right, up and ahead;
	- "near": a sound from 2 m to 12 cm to the side: the level between the ears
	  grows, the two together keep their power, the time between them keeps its
	  whole length (before, all of it faded within 76 cm);
	- "cues": in the hands (40 cm), what tells behind from ahead and below from
	  above is still there;
	- "turn": the head turns at 300 degrees a second past a sound that stands
	  still in the room: where the ears are against where the head is as each
	  block plays, and the mix against one made with the head's true place
	  every 16 frames, beside the same turn by the game's frames alone;
	- "hand": a sound held in a hand that swings goes in one line, not by the
	  frame's steps;
	- "jump": a recentre, a stop of the game and the headset's end;
	- "axes": the game's listener, which looks along x, and its return;
	- "stereo": a stereo sound of the world goes through the same ears.
"metrics" prints the figures, "bench" times a game's worth of voices with the
headset and without.
*/

static double test_seconds;
#define HEADSET_SECONDS() test_seconds

#include "mixer_fixture.h"

#define PI 3.14159265358979323846
#define CHUNK 512
#define METRE 0.32808399f
#define EXPECT(condition) CHECK(condition, "case %s", argv[1])

static struct sdl_stream *voice_new(const short *samples, unsigned long frames, unsigned long channels,
	unsigned long rate)
{
	struct sdl_stream *stream = calloc(1, sizeof(*stream));

	stream->cut_played = CUT_FADE_FRAMES;
	stream->reference_count = 1;
	stream->channels = channels;
	stream->sample_rate = rate;
	stream->volume = 1.0f;
	stream->mix_left = stream->mix_right = 1.0f;
	stream->room = stream->room_hf = DSBVOLUME_MIN;
	stream->has_3d = channels == 1;
	stream->mode = DS3DMODE_NORMAL;
	stream->minimum_distance = 1.0f;
	stream->maximum_distance = 100.0f;
	stream->packets[0].samples = malloc(frames * channels * sizeof(short));
	memcpy(stream->packets[0].samples, samples, frames * channels * sizeof(short));
	stream->packets[0].frames = frames;
	stream->packet_count = 1;
	resampler_reset(stream);
	return stream;
}

#include "mixer_signals.h"

/* the head at x, y, z metres in the room, turned `yaw` degrees to the right */
static void head(double x, double y, double z, double yaw, double seconds)
{
	float position[3], front[3], top[3] = { 0, 1, 0 };

	position[0] = (float)x * METRE;
	position[1] = (float)y * METRE;
	position[2] = (float)z * METRE;
	front[0] = (float)sin(yaw * PI / 180);
	front[1] = 0;
	front[2] = (float)cos(yaw * PI / 180);
	dsound_sdl_headset(position, front, top, (float)seconds);
}

static void place_of(double azimuth, double elevation, double metres, float place[3])
{
	azimuth *= PI / 180;
	elevation *= PI / 180;
	place[0] = (float)(metres * METRE * sin(azimuth) * cos(elevation));
	place[1] = (float)(metres * METRE * sin(elevation));
	place[2] = (float)(metres * METRE * cos(azimuth) * cos(elevation));
}

#define LENGTH 16384
static short hiss[2 * LENGTH];

static void hiss_make(void)
{
	unsigned long n;

	random_state = 3;
	for (n = 0; n < 2 * LENGTH; n++)
		hiss[n] = (short)(6000 * random_uniform());
}

/* the noise from there, both ears */
static void heard(double azimuth, double elevation, double metres, BOOL worn, float *output)
{
	struct sdl_stream *stream = voice_new(hiss, LENGTH, 1, 48000);
	float place[3];

	test_seconds += 10;
	if (worn)
		head(0.3, 1.7, -0.2, 0, 0);
	else
		dsound_sdl_headset(NULL, NULL, NULL, 0);
	place_of(azimuth, elevation, metres, place);
	if (worn)
		headset_stream_moved(stream, place);
	else
		memcpy(stream->position, place, sizeof(place));
	if (worn)
		headset_listen(0);
	render(stream, output, LENGTH, TRUE);
	voice_delete(stream);
}

/* a band of an ear's power (dB; the goertzels of every 50 Hz in it) */
static double band_level(const float *output, int ear, double low, double high)
{
	double hertz, total = 0;
	int count = 0;

	for (hertz = low; hertz < high; hertz += 50, count++)
	{
		double re = 0, im = 0, w = 2 * PI * hertz / OUTPUT_RATE;
		double c = cos(w), s = sin(w), pr = 1, pi = 0;
		unsigned long n;

		for (n = 2048; n < LENGTH - 2048; n++)
		{
			double next = pr * c - pi * s;

			re += output[2 * n + ear] * pr;
			im += output[2 * n + ear] * pi;
			pi = pr * s + pi * c;
			pr = next;
		}
		total += re * re + im * im;
	}
	return 10 * log10(total / count + 1e-30);
}

static double power_of(const float *output, int ear)
{
	double total = 0;
	unsigned long n;

	for (n = 2048; n < LENGTH - 2048; n++)
		total += output[2 * n + ear] * (double)output[2 * n + ear];
	return total;
}

/* how many frames later the left ear hears it (below 1.5 kHz, to an eighth) */
static double lag_of(const float *output)
{
	static double low[2][LENGTH];
	double state[2][2] = { { 0 } }, best = -1e30, best_lag = 0, lag;
	int ear, pass;
	unsigned long n;

	for (ear = 0; ear < 2; ear++)
	{
		for (n = 0; n < LENGTH; n++)
		{
			double x = output[2 * n + ear];

			for (pass = 0; pass < 2; pass++)
				x = state[ear][pass] += (x - state[ear][pass]) * 0.18;
			low[ear][n] = x;
		}
	}
	for (lag = -50; lag <= 50; lag += 0.125)
	{
		long whole = (long)floor(lag);
		double part = lag - whole, sum = 0;

		for (n = 2048; n < LENGTH - 2048; n++)
			sum += low[1][n] * (low[0][n + whole] * (1 - part) + low[0][n + whole + 1] * part);
		/* (the straight line between two frames loses power at the half) */
		sum /= sqrt((1 - part) * (1 - part) + part * part + 2 * part * (1 - part) * 0.985);
		if (sum > best)
		{
			best = sum;
			best_lag = lag;
		}
	}
	return best_lag;
}

/* ---------- the turn */

#define TURN 300.0 /* degrees a second */
#define TURN_FRAMES 38400
#define PICTURES 90

/* the noise 1.5 m away in the room as the head turns past it: by what the
game does every picture and the mixer between, or (`exact`) the head's true
place each 16 frames. The largest angle between the ears and the head as a
block plays (degrees) */
static double turned(BOOL worn, BOOL exact, float *output)
{
	static short tone[TURN_FRAMES];
	struct sdl_stream *stream;
	double begin = 1000 + test_seconds, worst = 0;
	unsigned long done, n;
	long picture = -1;
	float room[3];

	for (n = 0; n < TURN_FRAMES; n++)
		tone[n] = hiss[n % LENGTH] / 2 + (short)(8000 * sin(2 * PI * 700 * n / OUTPUT_RATE));
	stream = voice_new(tone, TURN_FRAMES, 1, 48000);
	place_of(100, 0, 1.5, room);
	dsound_sdl_headset(NULL, NULL, NULL, 0);
	memset(output, 0, 2 * TURN_FRAMES * sizeof(float));
	for (done = 0; done < TURN_FRAMES; done += CHUNK)
	{
		/* (the device asks up to 3 ms off its time) */
		double now = begin + (double)done / OUTPUT_RATE + (exact ? 0 : 0.0015 * sin((double)done)), later = HEADSET_LATER;
		static float send[CHUNK];
		unsigned long block, part;

		if (exact)
		{
			for (block = 0; block < CHUNK; block += 16)
			{
				double yaw = ((double)(done + block + 16) / OUTPUT_RATE + later) * TURN * PI / 180;
				float place[3] = { 0 };

				place[0] = (float)(room[0] * cos(yaw) - room[2] * sin(yaw));
				place[2] = (float)(room[0] * sin(yaw) + room[2] * cos(yaw));
				test_seconds += 1;
				head(0, 0, 0, 0, 0);
				memcpy(stream->position, place, sizeof(place));
				memcpy(stream->heard, place, sizeof(place));
				headset_clock();
				headset.at = headset.clock + 1;
				headset_listen(16);
				mix_voice(stream, output + (done + block) * 2, send, 16);
			}
			continue;
		}
		/* the game's pictures up to now: each has the head where it will be as
		its picture is seen, which is `later` before what is mixed now sounds */
		while (begin + (picture + 1) / (double)PICTURES <= now)
		{
			double yaw = (picture + 1) / (double)PICTURES * TURN, angle = yaw * PI / 180;
			float place[3] = { 0 };

			picture++;
			test_seconds = begin + picture / (double)PICTURES;
			place[0] = (float)(room[0] * cos(angle) - room[2] * sin(angle));
			place[2] = (float)(room[0] * sin(angle) + room[2] * cos(angle));
			if (worn)
			{
				head(0, 0, 0, yaw, picture ? 1.0 / PICTURES : 0);
				headset_stream_moved(stream, place);
			}
			else
			{
				memcpy(stream->position, place, sizeof(place));
			}
		}
		test_seconds = now;
		if (worn)
			headset_clock();
		for (block = 0; block < CHUNK; block += part)
		{
			double yaw = ((double)(done + block) / OUTPUT_RATE + later) * TURN, error;

			part = worn ? HEADSET_BLOCK : CHUNK;
			if (worn)
			{
				yaw += (double)part / OUTPUT_RATE * TURN;
				headset_listen(part);
				headset_glide(stream, part);
				error = yaw - atan2(listener.front[0], listener.front[2]) * 180 / PI;
			}
			else
			{
				/* (the last picture's head, held to the mix's end) */
				yaw += (double)part / OUTPUT_RATE * TURN;
				error = yaw - picture / (double)PICTURES * TURN;
			}
			mix_voice(stream, output + (done + block) * 2, send, part);
			error = fabs(fmod(error + 540, 360) - 180);
			if (done > 4800 && error > worst)
				worst = error;
		}
	}
	voice_delete(stream);
	return worst;
}

/* how far a mix is from another, against its power (dB) */
static double difference(const float *a, const float *b, unsigned long frames)
{
	double error = 0, power = 0;
	unsigned long n;

	for (n = 9600; n < 2 * frames - 2 * CHUNK; n++)
	{
		error += (a[n] - b[n]) * (double)(a[n] - b[n]);
		power += b[n] * (double)b[n];
	}
	return 10 * log10(error / power);
}

static struct
{
	double side_level[6], side_power[6], side_lag[6];
} sides[2];
static const double side_metres[6] = { 2.0, 0.76, 0.4, 0.25, 0.16, 0.12 };

static void sides_measure(BOOL worn)
{
	static float output[2 * LENGTH];
	int index;

	for (index = 0; index < 6; index++)
	{
		heard(90, 0, side_metres[index], worn, output);
		sides[worn].side_level[index] = band_level(output, 1, 200, 600) - band_level(output, 0, 200, 600);
		sides[worn].side_power[index] = 10 * log10(power_of(output, 0) + power_of(output, 1));
		sides[worn].side_lag[index] = lag_of(output);
	}
}

int main(int argc, char **argv)
{
	static float output[2 * LENGTH], other[2 * TURN_FRAMES], best[2 * TURN_FRAMES];
	BOOL metrics;

	if (argc < 2)
		return 2;
	metrics = !strcmp(argv[1], "metrics");
	hrtf_initialize();
	resampler_mode = RESAMPLER_LINEAR;
	resampler_initialize();
	resampler_phases_initialize();
	reverb_enabled = FALSE;
	listener.distance_factor = 3.048f;
	hiss_make();

	if (metrics || !strcmp(argv[1], "sphere"))
	{
		/* as the frequency falls the pressure goes to a sum with no wave in it:
		p / p0 = distance sum (2 m + 1) / (m + 1) P_m(cos) distance^-(m + 1) */
		double distance, power[HEADSET_NEAR_ANGLES];

		for (distance = 1.25; distance < 30; distance *= 2)
		{
			int angle;

			headset_sphere(0.05, distance, power);
			for (angle = 0; angle < HEADSET_NEAR_ANGLES; angle += 3)
			{
				double cosine = cos(angle * PI / 18), before = 0, legendre = 1, sum = 0, scale = 1;
				int m;

				for (m = 0; m < 90; m++)
				{
					double next = ((2 * m + 1) * cosine * legendre - m * before) / (m + 1);

					sum += (2.0 * m + 1) / (m + 1) * legendre * scale;
					scale /= distance;
					before = legendre;
					legendre = next;
				}
				EXPECT(fabs(10 * log10(power[angle]) - 20 * log10(fabs(sum))) < 0.1);
			}
		}
		/* and far away at a high one the ear facing it has twice the pressure
		(Duda and Martens, figure 2) */
		headset_sphere(20, 100, power);
		EXPECT(fabs(10 * log10(power[0]) - 6) < 0.5);
	}
	if (metrics || !strcmp(argv[1], "sweep"))
	{
		int azimuth, elevation;

		if (metrics)
			printf("2 m away: degrees round, up: the left ear's lag (table's) in frames, the right's level over the left's\n");
		for (elevation = -30; elevation <= 30; elevation += 30)
		{
			for (azimuth = -180; azimuth < 180; azimuth += 30)
			{
				struct hrtf_parameters table;
				double lag, table_lag, level, table_level;
				float place[3];

				heard(azimuth, elevation, 2.0, TRUE, output);
				lag = lag_of(output);
				level = band_level(output, 1, 2000, 6000) - band_level(output, 0, 2000, 6000);
				heard(azimuth, elevation, 2.0, FALSE, output);
				table_lag = lag_of(output);
				table_level = band_level(output, 1, 2000, 6000) - band_level(output, 0, 2000, 6000);
				place_of(azimuth, elevation, 2, place);
				hrtf_place(place[0], place[1], place[2], 2 * METRE, FALSE, &table);
				if (metrics)
					printf("%5d %4d  %7.2f (%7.2f)  %6.2f (%6.2f)\n", azimuth, elevation, lag, table_lag, level, table_level);
				EXPECT(fabs(lag - table_lag) <= 1.0);
				EXPECT(fabs(level - table_level) < 0.3);
				/* to the right, the left ear later and weaker; and the other way */
				if (azimuth > 0)
					EXPECT(lag > 3 && level > 2);
				if (azimuth < 0 && azimuth > -180)
					EXPECT(lag < -3 && level < -2);
			}
		}
	}
	if (metrics || !strcmp(argv[1], "near"))
	{
		int index;

		sides_measure(FALSE);
		sides_measure(TRUE);
		for (index = 0; index < 6; index++)
		{
			if (metrics)
			{
				printf("%3.0f cm to the right: level between the ears at 200 to 600 Hz %5.2f dB (was %5.2f), lag %5.2f frames (%5.2f), together %5.2f dB (%5.2f)\n",
					100 * side_metres[index], sides[1].side_level[index], sides[0].side_level[index],
					sides[1].side_lag[index], sides[0].side_lag[index],
					sides[1].side_power[index] - sides[1].side_power[0], sides[0].side_power[index] - sides[0].side_power[0]);
			}
			/* the ears' power together is the game's */
			EXPECT(fabs(sides[1].side_power[index] - sides[1].side_power[0]) < 0.8);
			/* the time between them never less than from afar */
			EXPECT(sides[1].side_lag[index] >= sides[1].side_lag[0] - 0.25);
			if (index)
				EXPECT(sides[1].side_level[index] > sides[1].side_level[index - 1] + 0.3);
		}
		/* (Brungart and Rabinowitz, J. Acoust. Soc. Am. 106(3), 1999: 15 to 20 dB
		at 12 cm at low frequencies, a few at 50) */
		EXPECT(sides[1].side_level[5] > 13 && sides[1].side_level[5] < 27);
		EXPECT(sides[1].side_level[2] < 12);
	}
	if (metrics || !strcmp(argv[1], "cues"))
	{
		static const double places[4][2] = { { 30, 0 }, { 150, 0 }, { 30, -40 }, { 30, 40 } };
		static const double bands[5][2] = { { 2000, 3000 }, { 3000, 4500 }, { 4500, 6700 }, { 6700, 10000 }, { 10000, 14000 } };
		double level[2][4][5], apart[2][2] = { { 0 } };
		int near_by, index, band;

		for (near_by = 0; near_by < 2; near_by++)
		{
			for (index = 0; index < 4; index++)
			{
				heard(places[index][0], places[index][1], near_by ? 0.4 : 2.0, TRUE, output);
				for (band = 0; band < 5; band++)
					level[near_by][index][band] = band_level(output, 1, bands[band][0], bands[band][1]);
			}
			for (index = 0; index < 2; index++)
			{
				for (band = 0; band < 5; band++)
				{
					double gap = level[near_by][2 * index][band] - level[near_by][2 * index + 1][band];

					apart[near_by][index] += gap * gap / 5;
				}
				apart[near_by][index] = sqrt(apart[near_by][index]);
			}
		}
		if (metrics)
			printf("the near ear's spectrum, ahead from behind %.1f dB at 2 m, %.1f at 40 cm; below from above %.1f, %.1f\n",
				apart[0][0], apart[1][0], apart[0][1], apart[1][1]);
		for (index = 0; index < 2; index++)
			EXPECT(apart[1][index] > 0.85 * apart[0][index] && apart[1][index] > (index ? 1.5 : 4));
	}
	if (metrics || !strcmp(argv[1], "turn"))
	{
		double ears = 0, before, mix, mix_before;

		turned(TRUE, TRUE, best);
		before = turned(FALSE, FALSE, other);
		mix_before = difference(other, best, TURN_FRAMES);
		ears = turned(TRUE, FALSE, other);
		mix = difference(other, best, TURN_FRAMES);
		if (metrics)
			printf("a turn at 300 degrees a second: the ears %.2f degrees off the head at the most (%.2f by the frames alone), the mix %.1f dB off the true one's (%.1f)\n",
				ears, before, mix, mix_before);
		EXPECT(ears < 1.0);
		EXPECT(mix < -50 && mix < mix_before - 30);
	}
	if (metrics || !strcmp(argv[1], "hand"))
	{
		/* 3 m a second across, 40 cm ahead, a picture each 11 ms */
		struct sdl_stream *stream = voice_new(hiss, LENGTH, 1, 48000);
		static float send[CHUNK];
		float last[3], place[3] = { 0 };
		double longest = 0;
		int block, picture = 0;

		test_seconds += 10;
		head(0, 0, 0, 0, 0);
		head(0, 0, 0, 0, 1.0 / PICTURES);
		place[2] = 0.4f * METRE;
		headset_stream_moved(stream, place);
		headset_listen(HEADSET_BLOCK);
		mix_voice(stream, output, send, HEADSET_BLOCK);
		memcpy(last, stream->heard, sizeof(last));
		for (block = 1; block < 60; block++)
		{
			double now = (double)block * HEADSET_BLOCK / OUTPUT_RATE, moved;

			if (now * PICTURES > picture + 1)
			{
				picture++;
				place[0] = (float)(3.0 * picture / PICTURES) * METRE;
				headset_stream_moved(stream, place);
			}
			headset_glide(stream, HEADSET_BLOCK);
			moved = (stream->heard[0] - last[0]) / METRE;
			longest = moved > longest ? moved : longest;
			memcpy(last, stream->heard, sizeof(last));
		}
		if (metrics)
			printf("a hand at 3 m a second: %.1f mm a block at the most (%.1f a picture)\n", longest * 1000, 3000.0 / PICTURES);
		/* (a block's own part of the way is 8 mm) */
		EXPECT(longest < 0.0125);
		voice_delete(stream);
	}
	if (metrics || !strcmp(argv[1], "jump"))
	{
		static const float position[3] = { 0, 0, 0 };

		test_seconds += 10;
		head(0, 0, 0, 0, 0);
		test_seconds += 0.011;
		head(0, 0, 0, 3, 0.011);
		EXPECT(fabs(headset.turn[1] * 180 / PI) > 100);
		/* the game stops: no further than the most, then still */
		test_seconds += 2;
		headset_clock();
		headset_listen(HEADSET_BLOCK);
		EXPECT(fabs(atan2(listener.front[0], listener.front[2]) * 180 / PI) < 3 + 12.5);
		/* a recentre: no turn at 5000 degrees a second carried on */
		head(0, 0, 0, 60, 0.011);
		EXPECT(headset.turn[1] == 0);
		headset_listen(HEADSET_BLOCK);
		EXPECT(fabs(atan2(listener.front[0], listener.front[2]) * 180 / PI - 60) < 0.01);
		head(0, 0, 0, 62, 0.011);
		head(0, 0, 0, 10, 0);
		EXPECT(headset.turn[1] == 0);
		/* a velocity turns with the head, not moved by its place */
		{
			float ahead[3] = { 0, 0, 1 }, room[3];

			head(5, 5, 5, 90, 0);
			headset_to_room(ahead, 0, room);
			EXPECT(fabsf(room[0] - 1) < 1e-5f && fabsf(room[1]) < 1e-5f && fabsf(room[2]) < 1e-5f);
		}
		/* taken off: the game's listener again */
		dsound_sdl_headset(NULL, position, position, 0);
		EXPECT(!headset_on());
		EXPECT(listener.front[2] == 1 && listener.front[0] == 0 && listener.top[1] == 1 && listener.position[0] == 0);
	}
	if (metrics || !strcmp(argv[1], "axes"))
	{
		/* the game's listener looks along x, its left along z: a voice there,
		the head looking back over its shoulder in the room */
		static const float left_of[3] = { 0, 0, 1 }, ahead_of[3] = { 1, 0, 0 };
		float room[3];

		dsound_sdl_headset(NULL, NULL, NULL, 0);
		listener.front[0] = 1;
		listener.front[2] = 0;
		head(1, 0, 0, 90, 0);
		headset_to_room(ahead_of, 1, room);
		EXPECT(fabsf(room[0] - METRE - 1) < 1e-5f && fabsf(room[2]) < 1e-5f);
		headset_to_room(left_of, 1, room);
		EXPECT(fabsf(room[0] - METRE) < 1e-5f && fabsf(room[2] - 1) < 1e-5f);
		/* ... and it is the game's again without the headset */
		dsound_sdl_headset(NULL, NULL, NULL, 0);
		EXPECT(listener.front[0] == 1 && listener.front[2] == 0);
		listener.front[0] = 0;
		listener.front[2] = 1;
	}
	if (metrics || !strcmp(argv[1], "stereo"))
	{
		/* one channel and the same in both are the same sound */
		static short both[2 * LENGTH];
		double mono[2], stereo[2], lag;
		struct sdl_stream *stream;
		float place[3];
		unsigned long n;

		for (n = 0; n < LENGTH; n++)
			both[2 * n] = both[2 * n + 1] = hiss[n];
		heard(-60, 20, 2, TRUE, output);
		mono[0] = band_level(output, 0, 1000, 4000);
		mono[1] = band_level(output, 1, 1000, 4000);
		stream = voice_new(both, LENGTH, 2, 48000);
		stream->stereo_positioned = TRUE;
		stream->stereo_distance_fade = 1;
		test_seconds += 10;
		head(0, 0, 0, 0, 0);
		place_of(-60, 20, 2, place);
		headset_stream_moved(stream, place);
		headset_listen(0);
		render(stream, output, LENGTH, TRUE);
		stereo[0] = band_level(output, 0, 1000, 4000);
		stereo[1] = band_level(output, 1, 1000, 4000);
		lag = lag_of(output);
		if (metrics)
			printf("a stereo sound 60 degrees to the left: %.2f dB between the ears (one channel's %.2f), %.2f frames\n",
				stereo[1] - stereo[0], mono[1] - mono[0], lag);
		EXPECT(fabs((stereo[1] - stereo[0]) - (mono[1] - mono[0])) < 0.1);
		EXPECT(lag < -15);
		voice_delete(stream);
	}
	if (!strcmp(argv[1], "bench"))
	{
		static float mixed[CHUNK * 2];
		static short sound[22050 * 6];
		struct timespec start, end;
		unsigned long n, chunk, chunks = 4 * OUTPUT_RATE / CHUNK;
		int voice, worn;

		for (n = 0; n < 22050 * 6; n++)
			sound[n] = hiss[n % LENGTH];
		for (worn = 0; worn < 2; worn++)
		{
			double elapsed;

			while (streams)
			{
				struct sdl_stream *next = streams->next;

				voice_delete(streams);
				streams = next;
			}
			dsound_sdl_headset(NULL, NULL, NULL, 0);
			if (worn)
				head(0, 0, 0, 0, 0);
			for (voice = 0; voice < 24; voice++)
			{
				struct sdl_stream *stream = voice_new(sound, 22050 * 6, 1, 22050);

				place_of(voice * 15, 0, 1 + voice, stream->position);
				memcpy(stream->heard, stream->position, sizeof(stream->heard));
				stream->next = streams;
				streams = stream;
			}
			clock_gettime(CLOCK_MONOTONIC, &start);
			for (chunk = 0; chunk < chunks; chunk++)
			{
				test_seconds += (double)CHUNK / OUTPUT_RATE;
				if (worn)
					head(0, 0, 0, chunk * 3.2, (double)CHUNK / OUTPUT_RATE);
				mix(mixed, CHUNK);
			}
			clock_gettime(CLOCK_MONOTONIC, &end);
			elapsed = (double)(end.tv_sec - start.tv_sec) + (double)(end.tv_nsec - start.tv_nsec) * 1e-9;
			printf("24 voices, %s: %.0f us a mix of %d frames, %.2f%% of a core\n", worn ? "the headset" : "no headset",
				elapsed / chunks * 1e6, CHUNK, elapsed / 4 * 100);
		}
		clock_gettime(CLOCK_MONOTONIC, &start);
		headset_near_initialize();
		clock_gettime(CLOCK_MONOTONIC, &end);
		printf("the sphere: %.1f ms, once\n", (double)(end.tv_sec - start.tv_sec) * 1e3 + (double)(end.tv_nsec - start.tv_nsec) * 1e-6);
	}
	return 0;
}
