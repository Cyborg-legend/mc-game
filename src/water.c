#include "water.h"

int bg_water_column(BgWaterAt at, void *user, int x, int y, int z, int max_depth) {
    if (!at || max_depth <= 0 || !block_liquid(at(user, x, y, z))) {
        return 0;
    }
    int depth = 1;
    for (int dy = 1; depth < max_depth && block_liquid(at(user, x, y + dy, z)); ++dy) {
        ++depth;
    }
    for (int dy = 1; depth < max_depth && block_liquid(at(user, x, y - dy, z)); ++dy) {
        ++depth;
    }
    return depth;
}

BgWaterKind bg_water_kind(int depth) {
    if (depth <= 0) {
        return BG_WATER_DRY;
    }
    if (depth < BG_WATER_SWIM_DEPTH) {
        return BG_WATER_WADE;
    }
    return BG_WATER_SWIM;
}

float bg_water_speed_factor(BgWaterKind kind) {
    switch (kind) {
        case BG_WATER_WADE:
            return 0.72f;
        case BG_WATER_SWIM:
            return 0.64f;
        default:
            return 1.0f;
    }
}
