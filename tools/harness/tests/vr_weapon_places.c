/* where a weapon's barrel, grip and fore-end are (port/linux/src/vr_weapon_places.c), from what the first-person models
   of a survey's maps have: the game's own by their markers, and a map's own that has none, or one astray, by what is
   drawn of it */
#include "harness.h"
#include <math.h>
#include <string.h>

#include "under_test.inc"

#define EXPECT(condition) CHECK(condition, "%s", #condition)

static float const usual[3] = {0.10f, -0.12f, -0.20f};
static struct vr_weapon_found found;
static struct vr_weapon_places places;

static int near(float const *a, float x, float y, float z)
{
    return fabsf(a[0] - x) < 1e-4f && fabsf(a[1] - y) < 1e-4f && fabsf(a[2] - z) < 1e-4f;
}

static void set(float *a, float x, float y, float z)
{
    a[0] = x;
    a[1] = y;
    a[2] = z;
}

/* the game's pistol */
static void pistol(void)
{
    memset(&found, 0, sizeof(found));
    found.marked = found.palmed = found.drawn = 1;
    set(found.marker, 0.05f, -0.12f, -0.66f);
    set(found.along, 0.0f, 0.02f, -2.0f);
    set(found.palm, 0.05f, -0.24f, -0.42f);
    set(found.off, 0.04f, -0.26f, -0.48f);
    set(found.front, 0.05f, -0.12f, -0.625f);
    set(found.end, 0.05f, -0.30f, -0.38f);
    found.marker_away = 0.041f;
    found.palm_away = 0.024f;
    found.off_away = 0.014f;
}

/* one that floats before the player, its model's arms where they were made */
static void bow(void)
{
    memset(&found, 0, sizeof(found));
    found.marked = found.palmed = found.drawn = 1;
    set(found.marker, 0.505f, -0.221f, -1.482f);
    set(found.along, 0.999f, -0.023f, -0.032f);
    set(found.palm, 0.264f, -0.984f, 0.323f);
    set(found.off, -0.264f, -0.981f, 0.321f);
    set(found.front, 0.497f, -0.244f, -1.71f);
    set(found.end, 0.48f, -0.55f, -0.86f);
    found.marker_away = 0.032f;
    found.palm_away = 1.2f;
    found.off_away = 1.386f;
}

static int by(void)
{
    return vr_weapon_places_of(&found, usual, &places);
}

static void test_marker(void)
{
    pistol();
    EXPECT(by() == VR_WEAPON_BY_MARKER);
    EXPECT(near(places.muzzle, 0.05f, -0.12f, -0.66f) && near(places.grip, 0.05f, -0.24f, -0.42f) && places.held);
    /* (of length 1, and the way the marker has it) */
    EXPECT(near(places.forward, 0.0f, 0.01f, -0.99995f));
    EXPECT(places.off_valid && near(places.off, -0.01f, -0.02f, -0.06f));
}

/* a rocket launcher of a map's own, with no marker; a pistol whose marker faces its player */
static void test_no_marker(void)
{
    pistol();
    found.marked = 0;
    EXPECT(by() == VR_WEAPON_BY_SURFACE);
    EXPECT(near(places.muzzle, 0.05f, -0.12f, -0.625f) && near(places.forward, 0.0f, 0.0f, -1.0f));
    EXPECT(near(places.grip, 0.05f, -0.24f, -0.42f) && places.held && places.off_valid);
    pistol();
    set(found.along, 0.0f, 0.02f, 1.0f);
    EXPECT(by() == VR_WEAPON_BY_SURFACE && near(places.forward, 0.0f, 0.0f, -1.0f));
    /* (nor is one across the view a barrel) */
    set(found.along, 1.0f, 0.0f, -0.9f);
    EXPECT(by() == VR_WEAPON_BY_SURFACE);
    set(found.along, 0.0f, 0.0f, 0.0f);
    EXPECT(by() == VR_WEAPON_BY_SURFACE);
}

/* a marker with nothing drawn about it, or behind the hand */
static void test_astray(void)
{
    pistol();
    found.marker_away = 0.4f;
    EXPECT(by() == VR_WEAPON_BY_SURFACE);
    pistol();
    set(found.marker, 0.05f, -0.24f, -0.30f);
    EXPECT(by() == VR_WEAPON_BY_SURFACE);
    pistol();
    set(found.marker, 0.0f, 0.0f, -2.5f);
    EXPECT(by() == VR_WEAPON_BY_SURFACE);
}

static void test_no_hands(void)
{
    bow();
    EXPECT(by() == VR_WEAPON_BY_SURFACE);
    EXPECT(!places.held && !places.off_valid);
    /* (by its near end, which is where a sword's or an axe's handle is) */
    EXPECT(near(places.grip, 0.48f, -0.55f, -0.86f) && near(places.muzzle, 0.497f, -0.244f, -1.71f));
    /* (within an arm of the eyes, but not on the weapon) */
    set(found.palm, 0.2f, -0.6f, -0.2f);
    found.palm_away = 0.6f;
    EXPECT(by() == VR_WEAPON_BY_SURFACE && !places.held && near(places.grip, 0.48f, -0.55f, -0.86f));
}

/* the game's arms alone, waving: nothing of the weapon drawn, a marker by the player's hip */
static void test_nothing_drawn(void)
{
    bow();
    found.drawn = 0;
    set(found.marker, 0.153f, -0.514f, -0.086f);
    set(found.along, 0.0f, 0.0f, -1.0f);
    EXPECT(by() == VR_WEAPON_BY_HAND);
    EXPECT(near(places.grip, 0.10f, -0.12f, -0.20f) && near(places.muzzle, 0.10f, -0.08f, -0.45f));
    EXPECT(near(places.forward, 0.0f, 0.0f, -1.0f) && !places.off_valid && !places.held);
    /* (fists: a hand, and no more) */
    pistol();
    found.drawn = found.marked = 0;
    EXPECT(by() == VR_WEAPON_BY_HAND && places.held && !places.off_valid);
    EXPECT(near(places.grip, 0.05f, -0.24f, -0.42f) && near(places.muzzle, 0.05f, -0.20f, -0.67f));
    /* (a barrel well ahead is one, whatever could be read of the rest) */
    pistol();
    found.drawn = found.palmed = 0;
    EXPECT(by() == VR_WEAPON_BY_MARKER && near(places.grip, 0.10f, -0.12f, -0.20f));
}

/* the other hand beside the weapon, in the air */
static void test_other_hand(void)
{
    pistol();
    set(found.off, -0.48f, -0.24f, -0.42f);
    found.off_away = 0.45f;
    EXPECT(by() == VR_WEAPON_BY_MARKER && places.held && !places.off_valid);
    /* (on it, however wide: two pistols that are one weapon) */
    set(found.off, -0.25f, -0.24f, -0.42f);
    found.off_away = 0.022f;
    EXPECT(by() == VR_WEAPON_BY_MARKER && places.off_valid);
    set(found.off, 0.05f, -0.24f, -1.30f);
    EXPECT(by() == VR_WEAPON_BY_MARKER && !places.off_valid);
}

/* whatever a map's model has */
static void test_not_finite(void)
{
    float const nan = sqrtf(-1.0f);
    int each, axis;

    for (each = 0; each < 6; each++)
    {
        float *of[6];

        pistol();
        of[0] = found.marker;
        of[1] = found.along;
        of[2] = found.palm;
        of[3] = found.off;
        of[4] = found.front;
        of[5] = found.end;
        of[each][1] = nan;
        found.marked = each != 4;
        found.palm_away = each == 5 ? nan : 0.0f;
        by();
        for (axis = 0; axis < 3; axis++)
        {
            EXPECT(places.muzzle[axis] == places.muzzle[axis] && places.forward[axis] == places.forward[axis]);
            EXPECT(places.grip[axis] == places.grip[axis]);
            EXPECT(!places.off_valid || places.off[axis] == places.off[axis]);
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    if (!strcmp(argv[1], "marker"))
        test_marker();
    else if (!strcmp(argv[1], "no-marker"))
        test_no_marker();
    else if (!strcmp(argv[1], "astray"))
        test_astray();
    else if (!strcmp(argv[1], "no-hands"))
        test_no_hands();
    else if (!strcmp(argv[1], "nothing-drawn"))
        test_nothing_drawn();
    else if (!strcmp(argv[1], "other-hand"))
        test_other_hand();
    else if (!strcmp(argv[1], "not-finite"))
        test_not_finite();
    else
        return 2;
    return 0;
}
