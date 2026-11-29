/* Headless check: the UI scale table rounds, cycles and lays a framebuffer out
 * at a readable size, and scaling keeps the whole frame covered. */
#include "uiscale.h"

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
    int width = 0;
    int height = 0;

    expect(BG_UISCALE_COUNT == 4, "the table has four scales");
    expect(bg_uiscale_value(bg_uiscale_default()) == 1.0f, "the default reads 100%");
    expect(bg_uiscale_label(bg_uiscale_default())[0] == '1', "the default is labelled 100%");
    expect(bg_uiscale_value(0) < 1.0f, "the first slot shrinks the UI");
    expect(bg_uiscale_value(BG_UISCALE_COUNT - 1) > 1.0f, "the last slot grows the UI");

    expect(bg_uiscale_next(0, 1) == 1, "forward steps up a scale");
    expect(bg_uiscale_next(0, -1) == BG_UISCALE_COUNT - 1, "backwards wraps");
    expect(bg_uiscale_next(BG_UISCALE_COUNT - 1, 1) == 0, "forwards wraps");
    expect(bg_uiscale_clamp(-2) == 0, "negative slots clamp");
    expect(bg_uiscale_clamp(77) == BG_UISCALE_COUNT - 1, "huge slots clamp");

    bg_uiscale_layout(1280, 720, bg_uiscale_default(), &width, &height);
    expect(width == 1280 && height == 720, "100% keeps the framebuffer size");

    bg_uiscale_layout(1280, 720, 0, &width, &height);
    expect(width == 1707 && height == 960, "75% enlarges the layout area");

    bg_uiscale_layout(1920, 1080, BG_UISCALE_COUNT - 1, &width, &height);
    expect(width == 1280 && height == 720, "150% of 1920x1080 lays out at 1280x720");

    bg_uiscale_layout(400, 300, BG_UISCALE_COUNT - 1, &width, &height);
    expect(width >= 320 && height >= 180, "a tiny window still gets a usable floor");
    bg_uiscale_layout(200, 100, BG_UISCALE_COUNT - 1, &width, &height);
    expect(width <= 200 && height <= 100, "the floor never exceeds a smaller window");

    bg_uiscale_layout(0, 0, bg_uiscale_default(), &width, &height);
    expect(width == 1280 && height == 720, "a missing framebuffer falls back to 1280x720");

    bg_uiscale_layout(1280, 720, 1, NULL, NULL); /* must not crash */

    /* For every scale, the layout must cover the frame when stretched back. */
    int covered = 1;
    for (int slot = 0; slot < BG_UISCALE_COUNT; ++slot) {
        const float scale = bg_uiscale_value(slot);
        bg_uiscale_layout(1280, 720, slot, &width, &height);
        if ((float)width * scale < 1280.0f - 1.0f || (float)height * scale < 720.0f - 1.0f) {
            covered = 0;
        }
    }
    expect(covered, "every layout stretches to cover the framebuffer");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
