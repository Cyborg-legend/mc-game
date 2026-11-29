#include "windowsize.h"

static const int kWidths[BG_WINDOWSIZE_COUNT] = { 1280, 1600, 1920, 2560 };
static const int kHeights[BG_WINDOWSIZE_COUNT] = { 720, 900, 1080, 1440 };
static const char *kLabels[BG_WINDOWSIZE_COUNT] = {
    "1280 X 720", "1600 X 900", "1920 X 1080", "2560 X 1440"
};

int bg_windowsize_clamp(int slot) {
    if (slot < 0) {
        return 0;
    }
    if (slot >= BG_WINDOWSIZE_COUNT) {
        return BG_WINDOWSIZE_COUNT - 1;
    }
    return slot;
}

int bg_windowsize_width(int slot) {
    return kWidths[bg_windowsize_clamp(slot)];
}

int bg_windowsize_height(int slot) {
    return kHeights[bg_windowsize_clamp(slot)];
}

const char *bg_windowsize_label(int slot) {
    return kLabels[bg_windowsize_clamp(slot)];
}

int bg_windowsize_next(int slot, int direction) {
    const int step = direction < 0 ? -1 : 1;
    return (bg_windowsize_clamp(slot) + step + BG_WINDOWSIZE_COUNT) % BG_WINDOWSIZE_COUNT;
}

int bg_windowsize_find(int width, int height) {
    for (int slot = 0; slot < BG_WINDOWSIZE_COUNT; ++slot) {
        if (kWidths[slot] == width && kHeights[slot] == height) {
            return slot;
        }
    }
    return -1;
}

int bg_windowsize_largest_fitting(int work_width, int work_height) {
    for (int slot = BG_WINDOWSIZE_COUNT - 1; slot >= 0; --slot) {
        if (kWidths[slot] <= work_width && kHeights[slot] <= work_height) {
            return slot;
        }
    }
    return -1;
}

int bg_windowsize_fitting(int slot, int work_width, int work_height) {
    const int largest = bg_windowsize_largest_fitting(work_width, work_height);
    if (largest < 0) {
        /* Nothing in the table fits: a window still has to exist, so keep the
         * smallest entry. */
        return 0;
    }
    const int clamped = bg_windowsize_clamp(slot);
    return clamped > largest ? largest : clamped;
}

int bg_windowsize_next_fitting(int slot, int direction, int work_width,
                               int work_height) {
    const int largest = bg_windowsize_largest_fitting(work_width, work_height);
    if (largest <= 0) {
        return 0;
    }
    const int current = bg_windowsize_fitting(slot, work_width, work_height);
    const int step = direction < 0 ? -1 : 1;
    return (current + step + (largest + 1)) % (largest + 1);
}
