/* the HUD's pieces on the helmet's visor (port/linux/src/vr_visor.c), all of it */
#include "harness.h"
#include <math.h>
#include "under_test.inc"

#define DEGREES 0.0174532925f

static float dot(float const *a, float const *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";
    struct vr_visor visor;
    int index;

    vr_visor_shape(&visor, 34.0f, 1.0f);
    CASE("faces") {
        /* each piece faces the eyes, its right and up at right angles, not mirrored */
        for (index = 0; index < VR_VISOR_PIECES; index++) {
            struct vr_visor_piece const *piece = &visor.pieces[index];

            CHECK(fabsf(dot(piece->ahead, piece->ahead) - 1.0f) < 1e-5f && fabsf(dot(piece->right, piece->right) - 1.0f) < 1e-5f &&
                fabsf(dot(piece->up, piece->up) - 1.0f) < 1e-5f, "of length 1 (%d)", index);
            CHECK(fabsf(dot(piece->ahead, piece->right)) < 1e-5f && fabsf(dot(piece->ahead, piece->up)) < 1e-5f &&
                fabsf(dot(piece->right, piece->up)) < 1e-5f, "at right angles (%d)", index);
            CHECK(piece->right[0] > 0.7f && piece->up[1] > 0.7f && piece->ahead[2] < -0.5f, "the right way round (%d)", index);
        }
        return 0;
    }
    CASE("edges") {
        /* the outer pieces' corners as far to the side as asked, the HUD's own corners; those below further than those above */
        for (index = 0; index < VR_VISOR_PIECES; index++) {
            struct vr_visor_piece const *piece = &visor.pieces[index];
            struct vr_visor_piece const *other = &visor.pieces[index / 3 * 3 + 2 - index % 3];
            float yaw = atan2f(piece->ahead[0], -piece->ahead[2]) / DEGREES;

            CHECK(fabsf(yaw - (float)(index % 3 - 1) * 34.0f) < 0.01f, "to the side (%d: %f)", index, yaw);
            CHECK(fabsf(piece->ahead[0] + other->ahead[0]) < 1e-5f && fabsf(piece->ahead[1] - other->ahead[1]) < 1e-5f &&
                fabsf(piece->right[1] + other->right[1]) < 1e-5f && fabsf(piece->corner[0] + other->corner[0] - 640.0f) < 1e-3f,
                "the sides alike (%d)", index);
            CHECK(index / 3 ? piece->ahead[1] < -0.3f && piece->corner[1] == 444.0f : piece->ahead[1] > 0.3f && piece->corner[1] == 36.0f,
                "above and below (%d)", index);
        }
        CHECK(-visor.pieces[5].ahead[1] > visor.pieces[2].ahead[1], "further down than up");
        CHECK(visor.pieces[1].ahead[1] > visor.pieces[2].ahead[1], "the corners nearer the middle's height");
        for (index = 0; index < VR_VISOR_PIECES; index++) {
            /* a piece's level line as it is seen, in slopes from straight ahead */
            float const *ahead = visor.pieces[index].ahead, *right = visor.pieces[index].right;
            float line = atan2f(ahead[1] * right[2] - right[1] * ahead[2], ahead[0] * right[2] - right[0] * ahead[2]) / DEGREES;
            float wanted = (float)(index % 3 - 1) * (index / 3 ? 7.0f : -7.0f);

            CHECK(fabsf(line - wanted) < 0.01f, "the lines bend about the middle, as a glass's (%d: %f)", index, line);
        }
        return 0;
    }
    CASE("apart") {
        /* at every setting the columns do not meet, and what is drawn is on the image */
        int spread, size;

        for (spread = 18; spread <= 45; spread++)
            for (size = 2; size <= 100; size += 2) {
                float outer = tanf((float)spread * DEGREES), inner, half;

                vr_visor_shape(&visor, (float)spread, (float)size * 0.1f);
                inner = outer - (640.0f / 3.0f - 48.0f) / visor.units;
                half = 320.0f / 3.0f / visor.units;
                CHECK(inner >= half - 1e-4f, "apart (%d %d: %f %f)", spread, size, inner, half);
                CHECK(visor.middle >= half - 1e-4f && visor.middle <= inner + 1e-4f, "cut between them (%d %d)", spread, size);
                for (index = 0; index < VR_VISOR_PIECES; index++) {
                    float const *ahead = visor.pieces[index].ahead;

                    CHECK(fabsf(ahead[0] / ahead[2]) < visor.across && fabsf(ahead[1] / ahead[2]) < visor.along,
                        "on the image (%d %d %d)", spread, size, index);
                }
            }
        return 0;
    }
    CASE("size") {
        /* the HUD's size is the setting's, while there is room */
        float units = visor.units;

        CHECK(fabsf(units - 960.0f / 1.4f) < 0.1f, "larger than on the panel (%f)", units);
        vr_visor_shape(&visor, 34.0f, 0.8f);
        CHECK(fabsf(visor.units * 0.8f - units) < 0.1f, "smaller (%f)", visor.units);
        return 0;
    }
    return 2;
}
