#include "framegovernor.h"

#include "chunkbudget.h"

void bg_governor_reset(BgGovernor *governor) {
    if (!governor) {
        return;
    }
    governor->scale = BG_GOVERNOR_MAX_SCALE;
    governor->frames = 0;
    governor->over = 0;
    governor->total = 0.0;
}

double bg_governor_scale(const BgGovernor *governor) {
    if (!governor) {
        return BG_GOVERNOR_MAX_SCALE;
    }
    /* Written as "not in range" so a NaN scale reads as full rather than as a
     * slice of nothing. */
    if (!(governor->scale >= BG_GOVERNOR_MIN_SCALE)) {
        return BG_GOVERNOR_MIN_SCALE;
    }
    if (!(governor->scale <= BG_GOVERNOR_MAX_SCALE)) {
        return BG_GOVERNOR_MAX_SCALE;
    }
    return governor->scale;
}

bool bg_governor_frame(BgGovernor *governor, double frame_seconds, double budget_seconds) {
    if (!governor) {
        return false;
    }
    /* The same rule the frame stats use: a NaN, an infinity or a negative does
     * not describe a frame, so it is not counted either way. */
    if (!(frame_seconds >= 0.0) || !(frame_seconds < 1000000.0)) {
        return false;
    }
    if (!(budget_seconds > 0.0) || !(budget_seconds < 1000000.0)) {
        budget_seconds = 1.0 / 60.0;
    }

    ++governor->frames;
    governor->total += frame_seconds;
    if (frame_seconds > budget_seconds) {
        ++governor->over;
    }
    if (governor->frames < BG_GOVERNOR_WINDOW) {
        return false;
    }

    const double mean = governor->total / (double)governor->frames;
    const bool too_many_over =
        (double)governor->over > (double)governor->frames * BG_GOVERNOR_OVER_SHARE;
    const bool comfortable = governor->over == 0 && mean < budget_seconds * BG_GOVERNOR_COMFORT;
    const double before = bg_governor_scale(governor);

    if (too_many_over) {
        governor->scale = before * BG_GOVERNOR_STEP_DOWN;
        if (governor->scale < BG_GOVERNOR_MIN_SCALE) {
            governor->scale = BG_GOVERNOR_MIN_SCALE;
        }
    } else if (comfortable) {
        governor->scale = before * BG_GOVERNOR_STEP_UP;
        if (governor->scale > BG_GOVERNOR_MAX_SCALE) {
            governor->scale = BG_GOVERNOR_MAX_SCALE;
        }
    }

    governor->frames = 0;
    governor->over = 0;
    governor->total = 0.0;
    return bg_governor_scale(governor) != before;
}

double bg_governor_limit(const BgGovernor *governor, double target_seconds) {
    return bg_chunkbudget_limit(target_seconds) * bg_governor_scale(governor);
}
