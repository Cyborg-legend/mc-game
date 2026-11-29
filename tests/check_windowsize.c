/* Headless check: the windowed resolution table cycles both ways, wraps,
 * clamps bad slots and can find its own entries. */
#include "windowsize.h"

#include <stdio.h>

static int checks = 0;
static int failures = 0;

static void expect(int ok, const char *what) {
    ++checks;
    if (!ok) {
        ++failures;
        printf("FAIL: %s\n", what);
    }
}

int main(void) {
    expect(BG_WINDOWSIZE_COUNT == 4, "the table has four sizes");
    expect(bg_windowsize_width(0) == 1280 && bg_windowsize_height(0) == 720,
           "the first size is 1280x720");
    expect(bg_windowsize_width(3) == 2560 && bg_windowsize_height(3) == 1440,
           "the last size is 2560x1440");
    expect(bg_windowsize_label(0)[0] == '1', "the label names the size");

    expect(bg_windowsize_next(0, 1) == 1, "forward steps to the next size");
    expect(bg_windowsize_next(0, -1) == BG_WINDOWSIZE_COUNT - 1, "backwards wraps");
    expect(bg_windowsize_next(BG_WINDOWSIZE_COUNT - 1, 1) == 0, "forwards wraps");
    expect(bg_windowsize_next(2, -1) == 1, "backwards steps down");

    expect(bg_windowsize_clamp(-4) == 0, "negative slots clamp to the first");
    expect(bg_windowsize_clamp(99) == BG_WINDOWSIZE_COUNT - 1, "huge slots clamp to the last");
    expect(bg_windowsize_width(99) == 2560, "a clamped slot reports its own width");

    expect(bg_windowsize_find(1920, 1080) == 2, "an exact size finds its slot");
    expect(bg_windowsize_find(1280, 720) == 0, "the default size finds slot 0");
    expect(bg_windowsize_find(1366, 768) == -1, "an unlisted size is not in the table");

    /* The picker stops at the largest size the monitor can show. */
    expect(bg_windowsize_largest_fitting(1920, 1080) == 2,
           "a 1080p screen offers 1920x1080 and smaller");
    expect(bg_windowsize_largest_fitting(1366, 768) == 0,
           "a 1366x768 laptop only fits 1280x720");
    expect(bg_windowsize_largest_fitting(2560, 1440) == 3, "a large screen fits the last size");
    expect(bg_windowsize_largest_fitting(3840, 2160) == 3, "a bigger screen does not invent sizes");
    expect(bg_windowsize_largest_fitting(1024, 600) == -1,
           "a display smaller than every entry fits none");
    expect(bg_windowsize_largest_fitting(1920, 1000) == 1,
           "a short screen drops the sizes that are too tall");

    expect(bg_windowsize_fitting(3, 1920, 1080) == 2,
           "a stored too-large slot opens on the largest that fits");
    expect(bg_windowsize_fitting(1, 1920, 1080) == 1, "a fitting slot is kept");
    expect(bg_windowsize_fitting(3, 1024, 600) == 0,
           "a tiny display still falls back to the smallest entry");
    expect(bg_windowsize_fitting(99, 1366, 768) == 0, "an out-of-range slot fits too");

    expect(bg_windowsize_next_fitting(0, 1, 1920, 1080) == 1, "forward within the fit");
    expect(bg_windowsize_next_fitting(2, 1, 1920, 1080) == 0,
           "forward wraps at the largest that fits, never the too-big size");
    expect(bg_windowsize_next_fitting(0, -1, 1920, 1080) == 2,
           "backwards wraps at the largest that fits");
    expect(bg_windowsize_next_fitting(1, 1, 1366, 768) == 0,
           "a laptop only cycles the sizes it can show");
    expect(bg_windowsize_next_fitting(0, 1, 1920, 1000) == 1, "short screens step within the fit");
    expect(bg_windowsize_next_fitting(0, 1, 1024, 600) == 0,
           "with nothing fitting the stepper stays put");
    expect(bg_windowsize_next_fitting(2, -1, 1024, 600) == 0,
           "with nothing fitting the stepper reports the fallback");

    /* No offered size may exceed the monitor it is offered for. */
    int offered = 1;
    for (int slot = 0; slot < BG_WINDOWSIZE_COUNT; ++slot) {
        if (slot <= bg_windowsize_largest_fitting(1920, 1080) &&
            (bg_windowsize_width(slot) > 1920 || bg_windowsize_height(slot) > 1080)) {
            offered = 0;
        }
    }
    expect(offered, "the 1080p picker offers nothing larger than 1920x1080");

    /* Every size the table offers must be non-empty and landscape. */
    int sane = 1;
    for (int slot = 0; slot < BG_WINDOWSIZE_COUNT; ++slot) {
        if (bg_windowsize_width(slot) <= 0 || bg_windowsize_height(slot) <= 0 ||
            bg_windowsize_width(slot) <= bg_windowsize_height(slot)) {
            sane = 0;
        }
        if (bg_windowsize_label(slot)[0] == '\0') {
            sane = 0;
        }
    }
    expect(sane, "every size is a positive landscape resolution with a label");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
