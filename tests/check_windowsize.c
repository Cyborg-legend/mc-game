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
