/* Headless check: the brightness scale. The middle stop must be neutral, the
 * ends must sit at half and one and a half, every step must be visible, and no
 * scale (not even a broken one from a settings file) may push a colour outside
 * 0..1 or black the world out. */
#include "brightness.h"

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
    /* --- the ends and the middle --- */
    expect(nearly(bg_brightness_scale(0), BG_BRIGHTNESS_MIN), "the first stop is half");
    expect(nearly(bg_brightness_scale(BG_BRIGHTNESS_DEFAULT), 1.0f), "the default stop is neutral");
    expect(nearly(bg_brightness_scale(BG_BRIGHTNESS_STEPS - 1), BG_BRIGHTNESS_MAX),
           "the last stop is one and a half");
    expect(BG_BRIGHTNESS_DEFAULT * 2 == BG_BRIGHTNESS_STEPS - 1, "the default is the middle stop");

    /* --- every step is a visible change, and the scale only climbs --- */
    int rising = 1;
    int in_range = 1;
    float previous = bg_brightness_scale(0);
    for (int step = 1; step < BG_BRIGHTNESS_STEPS; ++step) {
        const float scale = bg_brightness_scale(step);
        if (!(scale > previous)) {
            rising = 0;
        }
        if (scale < BG_BRIGHTNESS_MIN || scale > BG_BRIGHTNESS_MAX) {
            in_range = 0;
        }
        if (scale - previous < 0.05f) {
            rising = 0; /* each stop should be worth seeing */
        }
        previous = scale;
    }
    expect(rising, "the scale climbs at every step");
    expect(in_range, "no step leaves the half to one-and-a-half range");
    expect(nearly(bg_brightness_scale(3), 0.8f), "four stops up is eighty percent");
    expect(nearly(bg_brightness_scale(7), 1.2f), "four stops down is a hundred and twenty");

    /* --- clamping --- */
    expect(bg_brightness_clamp(-7) == 0, "a step below the range is the first");
    expect(bg_brightness_clamp(0) == 0, "the first step stays");
    expect(bg_brightness_clamp(10) == 10, "the last step stays");
    expect(bg_brightness_clamp(999) == BG_BRIGHTNESS_STEPS - 1, "a step past the end is the last");
    expect(nearly(bg_brightness_scale(-7), BG_BRIGHTNESS_MIN), "a broken low step is dark, not black");
    expect(nearly(bg_brightness_scale(999), BG_BRIGHTNESS_MAX), "a broken high step is full");

    /* --- moving one step --- */
    expect(bg_brightness_step(5, 1) == 6, "one step up");
    expect(bg_brightness_step(5, -1) == 4, "one step down");
    expect(bg_brightness_step(0, -1) == 0, "the first step cannot go lower");
    expect(bg_brightness_step(10, 1) == 10, "the last step cannot go higher");
    expect(bg_brightness_step(99, -1) == 9, "a broken step is clamped before moving");
    expect(bg_brightness_step(-4, 1) == 1, "a negative step starts from the first");

    /* --- the labels --- */
    char label[16];
    expect(strcmp(bg_brightness_label(0, label, sizeof(label)), "50%") == 0, "the first stop reads 50%");
    expect(strcmp(bg_brightness_label(BG_BRIGHTNESS_DEFAULT, label, sizeof(label)), "100%") == 0,
           "the default reads 100%");
    expect(strcmp(bg_brightness_label(BG_BRIGHTNESS_STEPS - 1, label, sizeof(label)), "150%") == 0,
           "the last stop reads 150%");
    expect(strcmp(bg_brightness_label(3, label, sizeof(label)), "80%") == 0, "a middle stop reads 80%");
    expect(strcmp(bg_brightness_label(99, label, sizeof(label)), "150%") == 0,
           "a broken step still labels the range");
    expect(strcmp(bg_brightness_label(0, label, 0), "") == 0, "a zero buffer returns empty text");

    /* --- applying the scale to a colour --- */
    float colour[3] = { 0.40f, 0.50f, 0.60f };
    bg_brightness_apply(colour, 1.0f);
    expect(nearly(colour[0], 0.40f) && nearly(colour[1], 0.50f) && nearly(colour[2], 0.60f),
           "a neutral scale leaves the colour alone");

    colour[0] = 0.40f;
    colour[1] = 0.50f;
    colour[2] = 0.60f;
    bg_brightness_apply(colour, 0.5f);
    expect(nearly(colour[0], 0.20f) && nearly(colour[1], 0.25f) && nearly(colour[2], 0.30f),
           "half brightness halves every channel");

    colour[0] = 0.40f;
    colour[1] = 0.80f;
    colour[2] = 1.00f;
    bg_brightness_apply(colour, 1.5f);
    expect(nearly(colour[0], 0.60f), "one and a half brightens the dim channel");
    expect(nearly(colour[1], 1.0f), "and clamps the mid channel at full");
    expect(nearly(colour[2], 1.0f), "a full channel stays at full");

    /* --- broken scales and channels cannot escape the range --- */
    colour[0] = 0.40f;
    colour[1] = 0.50f;
    colour[2] = 0.60f;
    bg_brightness_apply(colour, 0.0f);
    expect(nearly(colour[0], 0.40f) && nearly(colour[1], 0.50f) && nearly(colour[2], 0.60f),
           "a zero scale is neutral, never black");

    colour[0] = 0.40f;
    colour[1] = 0.50f;
    colour[2] = 0.60f;
    bg_brightness_apply(colour, -2.0f);
    expect(nearly(colour[0], 0.40f), "a negative scale is neutral too");

    colour[0] = 0.40f;
    colour[1] = 0.50f;
    colour[2] = 0.60f;
    bg_brightness_apply(colour, NAN);
    expect(nearly(colour[0], 0.40f) && nearly(colour[1], 0.50f) && nearly(colour[2], 0.60f),
           "a NaN scale is neutral");

    colour[0] = -0.30f;
    colour[1] = 2.00f;
    colour[2] = NAN;
    bg_brightness_apply(colour, 1.0f);
    expect(nearly(colour[0], 0.0f), "a negative channel clamps to zero");
    expect(nearly(colour[1], 1.0f), "a channel over full clamps to one");
    expect(colour[2] == colour[2] && nearly(colour[2], 0.0f), "a NaN channel becomes zero");

    bg_brightness_apply(NULL, 1.0f);
    expect(1, "a missing colour is ignored rather than crashing");

    /* --- the whole scale stays inside the range on a real palette --- */
    const float sky[3] = { 0.62f, 0.78f, 0.96f };
    int safe = 1;
    for (int step = 0; step < BG_BRIGHTNESS_STEPS; ++step) {
        float copy[3] = { sky[0], sky[1], sky[2] };
        bg_brightness_apply(copy, bg_brightness_scale(step));
        for (int channel = 0; channel < 3; ++channel) {
            if (!(copy[channel] >= 0.0f && copy[channel] <= 1.0f)) {
                safe = 0;
            }
        }
    }
    expect(safe, "every stop leaves a daytime sky inside 0..1");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
