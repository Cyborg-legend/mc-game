#include "volume.h"

#include <stdio.h>

int bg_volume_clamp(int step) {
    if (step < 0) {
        return 0;
    }
    if (step > BG_VOLUME_MAX_STEP) {
        return BG_VOLUME_MAX_STEP;
    }
    return step;
}

int bg_volume_step(int step, int direction) {
    if (direction == 0) {
        return bg_volume_clamp(step);
    }
    return bg_volume_clamp(bg_volume_clamp(step) + (direction > 0 ? 1 : -1));
}

const char *bg_volume_label(int step, char *out, size_t size) {
    if (!out || size == 0) {
        return NULL;
    }
    const int clamped = bg_volume_clamp(step);
    if (clamped == 0) {
        snprintf(out, size, "OFF");
    } else {
        snprintf(out, size, "%d%%", clamped * 10);
    }
    return out;
}

float bg_volume_gain(int step) {
    const float fraction = (float)bg_volume_clamp(step) / (float)BG_VOLUME_MAX_STEP;
    return fraction * fraction;
}

float bg_volume_effective_gain(int step, int muted) {
    return muted ? 0.0f : bg_volume_gain(step);
}
