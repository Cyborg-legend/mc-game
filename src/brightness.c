#include "brightness.h"

#include <stdio.h>

int bg_brightness_clamp(int step) {
    if (step < 0) {
        return 0;
    }
    if (step >= BG_BRIGHTNESS_STEPS) {
        return BG_BRIGHTNESS_STEPS - 1;
    }
    return step;
}

int bg_brightness_step(int step, int change) {
    return bg_brightness_clamp(bg_brightness_clamp(step) + change);
}

float bg_brightness_scale(int step) {
    const int clamped = bg_brightness_clamp(step);
    const float span = BG_BRIGHTNESS_MAX - BG_BRIGHTNESS_MIN;
    return BG_BRIGHTNESS_MIN + span * (float)clamped / (float)(BG_BRIGHTNESS_STEPS - 1);
}

void bg_brightness_apply(float rgb[3], float scale) {
    if (!rgb) {
        return;
    }
    /* Written so a NaN scale fails the comparison and becomes neutral. */
    if (!(scale > 0.0f)) {
        scale = 1.0f;
    }
    for (int i = 0; i < 3; ++i) {
        float value = rgb[i] * scale;
        if (!(value > 0.0f)) {
            value = 0.0f; /* Also catches a NaN channel from a bad palette. */
        }
        if (value > 1.0f) {
            value = 1.0f;
        }
        rgb[i] = value;
    }
}

const char *bg_brightness_label(int step, char *out, size_t size) {
    if (!out || size == 0) {
        return "";
    }
    const float percent = bg_brightness_scale(step) * 100.0f;
    snprintf(out, size, "%d%%", (int)(percent + 0.5f));
    return out;
}
