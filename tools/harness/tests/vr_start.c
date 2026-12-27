/* the headset asked for that does not start (port/linux/src/sdl_platform.c's box, vr_openxr.c's reason and new try) */
#include "harness.h"
#include <stdio.h>

typedef int BOOL;
#define TRUE 1
#define FALSE 0

static int fails, asked, answer_retry, hidden, fullscreen, starts, fullscreen_at_box, chosen_default;
static double exit_after;
static char shown[600];

static int vr_failed;
static const char *vr_failed_why;

void vr_initialize(void)
{
    /* (as vr_openxr.c's: one that failed is not tried again by itself) */
    if (vr_failed)
        return;
    starts++;
    vr_failed = fails > 0;
    vr_failed_why = vr_failed ? "No headset was found." : NULL;
    fails--;
}
static int config_boolean(const char *name) { return !strcmp(name, "debug.hidden_window") && hidden; }
static double config_real(const char *name) { return !strcmp(name, "debug.exit_after") ? exit_after : 0.0; }
static BOOL platform_window_fullscreen(void) { return fullscreen; }
static void platform_window_set_fullscreen(BOOL on) { fullscreen = on; }
static int platform_ask(const char *title, const char *text, const char *const *labels, int count, int default_index)
{
    CHECK(count == 2 && labels[0] && labels[1] && title, "two answers");
    snprintf(shown, sizeof(shown), "%s", text);
    fullscreen_at_box = fullscreen;
    chosen_default = default_index;
    asked++;
    return answer_retry-- > 0 ? 0 : -1;
}
#include "under_test.inc"

int main(int argc, char **argv)
{
    char const *case_name = argc > 1 ? argv[1] : "";

    fullscreen = TRUE;
    CASE("starts") {
        vr_initialize();
        platform_vr_failed();
        CHECK(!asked && vr_failure() == NULL && fullscreen, "nothing to say");
        return 0;
    }
    CASE("retry") {
        /* plugged in at the second try */
        fails = 2;
        answer_retry = 5;
        vr_initialize();
        platform_vr_failed();
        CHECK(asked == 2 && starts == 3, "asked at each failure (%d, %d)", asked, starts);
        CHECK(vr_failure() == NULL, "started");
        CHECK(strstr(shown, "No headset was found."), "the reason is shown");
        CHECK(!fullscreen_at_box && fullscreen, "no box behind a fullscreen game, which comes back");
        return 0;
    }
    CASE("without") {
        /* the box closed, or the second answer: the game goes on */
        fails = 9;
        vr_initialize();
        platform_vr_failed();
        CHECK(asked == 1 && starts == 1 && chosen_default == 1, "asked once (%d, %d)", asked, starts);
        CHECK(fullscreen, "fullscreen again");
        return 0;
    }
    CASE("nobody") {
        fails = 9;
        vr_initialize();
        hidden = 1;
        platform_vr_failed();
        hidden = 0;
        exit_after = 5.0;
        platform_vr_failed();
        CHECK(!asked && fullscreen, "a run nobody watches waits for no answer");
        return 0;
    }
    return 2;
}
