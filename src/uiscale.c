#include "uiscale.h"

static const float kScales[BG_UISCALE_COUNT] = { 0.75f, 1.0f, 1.25f, 1.5f };
static const char *kLabels[BG_UISCALE_COUNT] = { "75%", "100%", "125%", "150%" };

int bg_uiscale_clamp(int slot) {
    if (slot < 0) {
        return 0;
    }
    if (slot >= BG_UISCALE_COUNT) {
        return BG_UISCALE_COUNT - 1;
    }
    return slot;
}

float bg_uiscale_value(int slot) {
    return kScales[bg_uiscale_clamp(slot)];
}

const char *bg_uiscale_label(int slot) {
    return kLabels[bg_uiscale_clamp(slot)];
}

int bg_uiscale_next(int slot, int direction) {
    const int step = direction < 0 ? -1 : 1;
    return (bg_uiscale_clamp(slot) + step + BG_UISCALE_COUNT) % BG_UISCALE_COUNT;
}

int bg_uiscale_default(void) {
    for (int slot = 0; slot < BG_UISCALE_COUNT; ++slot) {
        if (kScales[slot] == 1.0f) {
            return slot;
        }
    }
    return 0;
}

void bg_uiscale_layout(int frame_width, int frame_height, int slot, int *ui_width,
                       int *ui_height) {
    const float scale = bg_uiscale_value(slot);
    int width = frame_width > 0 ? (int)((float)frame_width / scale + 0.5f) : 1280;
    int height = frame_height > 0 ? (int)((float)frame_height / scale + 0.5f) : 720;

    /* Menus are drawn with fixed-size pieces, so a tiny layout would clip them.
     * Keep the floor unless the window is smaller than it. */
    if (width < 320) {
        width = frame_width > 0 && frame_width < 320 ? frame_width : 320;
    }
    if (height < 180) {
        height = frame_height > 0 && frame_height < 180 ? frame_height : 180;
    }
    if (width < 1) {
        width = 1;
    }
    if (height < 1) {
        height = 1;
    }
    if (ui_width) {
        *ui_width = width;
    }
    if (ui_height) {
        *ui_height = height;
    }
}
