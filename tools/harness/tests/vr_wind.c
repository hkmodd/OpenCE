/* the wind of the player's own speed (port/linux/src/vr_wind.c) */
#include "harness.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "under_test.inc"

static int made, plays[2], set;
static float loud[2], high[2];
static short sound[2 * VR_WIND_FRAMES];

void *vr_wind_sound_new(short const *samples, int frames, int rate)
{
    CHECK(frames == VR_WIND_FRAMES && rate == VR_WIND_RATE && samples, "a whole sound");
    return &plays[made++];
}

void vr_wind_sound_set(void *of, int playing, float loudness, float times)
{
    int layer = (int)((int *)of - plays);

    plays[layer] = playing;
    loud[layer] = loudness;
    high[layer] = times;
    set++;
}

/* how loud the sound is (of a short's most) and its steepest step from one value to the next, over [from, to) */
static float level(int from, int to, float *steepest)
{
    double sum = 0;
    int index;

    *steepest = 0;
    for (index = from; index < to; index++)
    {
        float value = sound[2 * (index % VR_WIND_FRAMES)], next = sound[2 * ((index + 1) % VR_WIND_FRAMES)];

        sum += value * value;
        *steepest = fabsf(next - value) > *steepest ? fabsf(next - value) : *steepest;
    }
    return (float)sqrt(sum / (to - from)) / 32768.0f;
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    int layer, index;

    CASE("sound") for (layer = 0; layer < VR_WIND_LAYERS; layer++)
    {
        float all, seam, steep, seam_steep, same = 0, power = 0, other = 0;

        vr_wind_fill(layer, sound, VR_WIND_FRAMES);
        all = level(0, VR_WIND_FRAMES, &steep);
        seam = level(VR_WIND_FRAMES - VR_WIND_RATE / 4, VR_WIND_FRAMES + VR_WIND_RATE / 4, &seam_steep);
        CHECK(all > 0.06f && all < 0.25f, "layer %d is heard, and is no roar (%f)", layer, all);
        CHECK(seam > 0.5f * all && seam < 1.7f * all, "as loud where it begins again (%f of %f)", seam, all);
        CHECK(level(VR_WIND_FRAMES - 3, VR_WIND_FRAMES + 3, &seam_steep) >= 0 && seam_steep < steep, "with no click (%f, %f)",
            seam_steep, steep);
        for (index = 0; index < 2 * VR_WIND_FRAMES; index += 2)
        {
            CHECK(sound[index] > -32000 && sound[index] < 32000, "not clipped");
            same += (float)sound[index] * sound[index + 1];
            power += (float)sound[index] * sound[index];
            other += (float)sound[index + 1] * sound[index + 1];
        }
        same /= sqrtf(power * other);
        CHECK(same > 0.05f && same < 0.6f, "about the head: the ears share a little (%f)", same);
    }
    CASE("speed")
    {
        CHECK(vr_wind_loudness(VR_WIND_RUMBLE, 8.3f) == 0 && vr_wind_loudness(VR_WIND_HISS, 8.3f) == 0, "none at the game's run");
        CHECK(vr_wind_loudness(VR_WIND_RUMBLE, 15.3f) > 0.35f, "the sprint's is heard (%f)", vr_wind_loudness(VR_WIND_RUMBLE, 15.3f));
        CHECK(vr_wind_loudness(VR_WIND_RUMBLE, 30.0f) > 2.0f * vr_wind_loudness(VR_WIND_RUMBLE, 15.3f), "the hook's is far more");
        for (index = 0; index < 60; index++)
        {
            CHECK(vr_wind_loudness(0, index + 1.0f) >= vr_wind_loudness(0, (float)index) && vr_wind_loudness(0, (float)index) <= 1 &&
                vr_wind_pitch(index + 1.0f) >= vr_wind_pitch((float)index), "more and more");
        }
    }
    CASE("plays")
    {
        for (index = 0; index < 90; index++)
            vr_wind_update(8.0f, 1.0f / 90);
        CHECK(!made && !set, "who only walks has none made");
        vr_wind_make();
        CHECK(made == 2 && !set, "made as a level loads, and silent");
        vr_wind_update(28.0f, 1.0f / 90);
        for (index = 0; index < 4; index++)
            vr_wind_update(28.0f, 1.0f / 90);
        CHECK(loud[0] < 0.4f, "it comes up (%f)", loud[0]);
        for (index = 0; index < 90; index++)
            vr_wind_update(28.0f, 1.0f / 90);
        CHECK(made == 2 && plays[0] && plays[1] && loud[0] > 0.5f && high[0] > 1.2f, "and is all there (%f, %f)", loud[0], high[0]);
        for (index = 0; index < 90; index++)
            vr_wind_update(0.0f, 1.0f / 90);
        CHECK(!plays[0] && !plays[1], "and ends");
        set = 0;
        vr_wind_update(0.0f, 1.0f / 90);
        CHECK(!set && made == 2, "with nothing more to do, and made once");
        for (index = 0; index < 90; index++)
            vr_wind_update(28.0f, 1.0f / 90);
        vr_wind_reset();
        CHECK(!plays[0] && !plays[1], "a new map is silent at once");
    }
    if (!strcmp(case_name, "write"))
    {
        FILE *file = fopen(argv[2], "wb");

        for (layer = 0; layer < VR_WIND_LAYERS; layer++)
        {
            vr_wind_fill(layer, sound, VR_WIND_FRAMES);
            fwrite(sound, sizeof(sound), 1, file);
        }
        fclose(file);
    }
    return 0;
}
