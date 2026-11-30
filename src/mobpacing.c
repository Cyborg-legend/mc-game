#include "mobpacing.h"

#include <math.h>

/* A fresh mob never starts with less than this share of its part left, so it is
 * never caught mid-flip on the frame it appears. */
#define BG_PACE_MIN_FRACTION 0.35f

bool bg_pace_lunging(float pace) {
    return pace >= 0.0f;
}

float bg_pace_speed_factor(float pace) {
    return bg_pace_lunging(pace) ? BG_PACE_LUNGE_SPEED : BG_PACE_RECOVER_SPEED;
}

float bg_pace_tick(float pace, float dt) {
    /* Zero or nonsense time leaves the pace alone; NaN is rejected by the test
     * so a corrupted value cannot stop the countdown. */
    if (!(dt > 0.0f)) {
        dt = 0.0f;
    }
    float left = fabsf(pace);
    int sign = bg_pace_lunging(pace) ? 1 : -1;
    left -= dt;

    /* A part that runs out hands its leftover time to the next one. The guard
     * keeps a wildly long dt from spinning here; the lengths are both well
     * above a frame. */
    for (int guard = 0; guard < 64 && left <= 0.0f; ++guard) {
        sign = -sign;
        left += sign > 0 ? BG_PACE_LUNGE_SECONDS : BG_PACE_RECOVER_SECONDS;
    }
    if (!(left > 0.0f)) {
        /* Only reachable with nonsense input: fall back to a whole part. */
        left = sign > 0 ? BG_PACE_LUNGE_SECONDS : BG_PACE_RECOVER_SECONDS;
    }
    return (float)sign * left;
}

float bg_pace_start(float draw) {
    if (!(draw >= 0.0f && draw < 1.0f)) {
        draw = 0.5f;
    }
    const bool recover = draw >= 0.5f;
    const float within = recover ? (draw - 0.5f) * 2.0f : draw * 2.0f;
    const float length = recover ? BG_PACE_RECOVER_SECONDS : BG_PACE_LUNGE_SECONDS;
    const float left =
        length * (BG_PACE_MIN_FRACTION + (1.0f - BG_PACE_MIN_FRACTION) * within);
    return recover ? -left : left;
}
