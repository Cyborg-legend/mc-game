/* Headless check: the sound level. The steps stop at both ends instead of
 * wrapping, the label never reads louder than it is, and the gain climbs from
 * silence to full without ever leaving 0..1 — so no setting can clip the mixer
 * or jump from mute to a shout. */
#include "volume.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int checks = 0;
static int failures = 0;

static void expect(int ok, const char *what) {
    ++checks;
    if (!ok) {
        ++failures;
        printf("FAIL: %s\n", what);
    }
}

static int nearly(float a, float b) {
    return fabsf(a - b) < 0.0005f;
}

int main(void) {
    /* --- clamping --- */
    expect(bg_volume_clamp(-1) == 0, "a level below silence clamps to silence");
    expect(bg_volume_clamp(0) == 0, "silence is a level");
    expect(bg_volume_clamp(7) == 7, "a level in range is kept");
    expect(bg_volume_clamp(BG_VOLUME_MAX_STEP) == BG_VOLUME_MAX_STEP, "full is a level");
    expect(bg_volume_clamp(BG_VOLUME_STEPS) == BG_VOLUME_MAX_STEP,
           "a level past the top clamps to full");
    expect(bg_volume_clamp(999) == BG_VOLUME_MAX_STEP, "a nonsense level clamps to full");

    /* --- stepping stops at the ends --- */
    expect(bg_volume_step(5, 1) == 6, "a step up climbs one");
    expect(bg_volume_step(5, -1) == 4, "a step down falls one");
    expect(bg_volume_step(0, -1) == 0, "the bottom does not wrap to full");
    expect(bg_volume_step(BG_VOLUME_MAX_STEP, 1) == BG_VOLUME_MAX_STEP,
           "the top does not wrap to silence");
    expect(bg_volume_step(0, 5) == 1, "a big step up is still one stop");
    expect(bg_volume_step(5, 0) == 5, "no direction changes nothing");
    expect(bg_volume_step(-3, 1) == 1, "a broken level climbs from silence");
    expect(bg_volume_step(50, -1) == BG_VOLUME_MAX_STEP - 1,
           "a broken large level steps down from full");

    /* --- labels --- */
    char label[16];
    expect(bg_volume_label(0, label, sizeof(label)) == label, "silence is labelled");
    expect(strcmp(label, "OFF") == 0, "silence reads OFF");
    bg_volume_label(10, label, sizeof(label));
    expect(strcmp(label, "100%") == 0, "full reads 100 percent");
    bg_volume_label(5, label, sizeof(label));
    expect(strcmp(label, "50%") == 0, "half reads 50 percent");
    bg_volume_label(1, label, sizeof(label));
    expect(strcmp(label, "10%") == 0, "the first stop reads 10 percent");
    bg_volume_label(7, label, sizeof(label));
    expect(strcmp(label, "70%") == 0, "the default reads 70 percent");
    bg_volume_label(-2, label, sizeof(label));
    expect(strcmp(label, "OFF") == 0, "a broken level reads as silence");
    bg_volume_label(42, label, sizeof(label));
    expect(strcmp(label, "100%") == 0, "a broken level past the top reads full");
    expect(bg_volume_label(5, label, 3) == label, "a tiny buffer is still written");
    expect(strlen(label) <= 2, "a tiny buffer is not overrun");
    expect(bg_volume_label(5, NULL, 8) == NULL, "nowhere to write, no label");
    expect(bg_volume_label(5, label, 0) == NULL, "a zero buffer writes nothing");

    /* --- gain --- */
    expect(nearly(bg_volume_gain(0), 0.0f), "silence is silent");
    expect(nearly(bg_volume_gain(BG_VOLUME_MAX_STEP), 1.0f), "full is full");
    expect(nearly(bg_volume_gain(5), 0.25f), "the middle is a quarter of the gain");
    expect(nearly(bg_volume_gain(7), 0.49f), "seventy percent is about half the gain");
    expect(bg_volume_gain(3) < bg_volume_gain(4), "the gain climbs with the level");
    expect(bg_volume_gain(9) < bg_volume_gain(10), "right up to the top");

    int in_range = 1;
    for (int step = -5; step <= 20; ++step) {
        const float gain = bg_volume_gain(step);
        if (gain < 0.0f || gain > 1.0f) {
            in_range = 0;
        }
    }
    expect(in_range, "no level can push the gain out of range");
    expect(nearly(bg_volume_gain(-5), 0.0f), "a broken low level is silent");
    expect(nearly(bg_volume_gain(99), 1.0f), "a broken high level is full");

    /* --- mute --- */
    expect(nearly(bg_volume_effective_gain(7, 0), bg_volume_gain(7)),
           "unmuted, the level is the gain");
    expect(nearly(bg_volume_effective_gain(7, 1), 0.0f), "muted is silent");
    expect(nearly(bg_volume_effective_gain(0, 0), 0.0f), "silence is silent even unmuted");
    expect(nearly(bg_volume_effective_gain(10, 1), 0.0f), "mute beats full volume");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
