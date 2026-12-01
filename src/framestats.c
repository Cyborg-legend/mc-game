#include "framestats.h"

#include <stdio.h>
#include <string.h>

static int clamp_budget(int hz) {
    if (hz <= 0) {
        return BG_FRAMESTATS_DEFAULT_HZ;
    }
    if (hz > BG_FRAMESTATS_MAX_HZ) {
        return BG_FRAMESTATS_MAX_HZ;
    }
    return hz;
}

void framestats_init(BgFrameStats *stats, int budget_hz) {
    if (!stats) {
        return;
    }
    memset(stats, 0, sizeof(*stats));
    stats->budget_hz = budget_hz > 0 ? clamp_budget(budget_hz) : 0;
}

void framestats_set_budget(BgFrameStats *stats, int budget_hz) {
    if (!stats) {
        return;
    }
    stats->budget_hz = budget_hz > 0 ? clamp_budget(budget_hz) : 0;
}

int framestats_budget_hz(const BgFrameStats *stats) {
    if (!stats) {
        return BG_FRAMESTATS_DEFAULT_HZ;
    }
    return clamp_budget(stats->budget_hz);
}

double framestats_budget_ms(const BgFrameStats *stats) {
    if (!stats) {
        return 0.0;
    }
    return 1000.0 / (double)framestats_budget_hz(stats);
}

bool framestats_push(BgFrameStats *stats, double seconds) {
    if (!stats) {
        return false;
    }
    /* Written this way so a NaN counts as nonsense rather than slipping past
     * both comparisons and poisoning the mean. */
    if (!(seconds >= 0.0) || !(seconds < 1000000.0)) {
        return false;
    }
    stats->samples[stats->next] = seconds;
    stats->next = (stats->next + 1) % BG_FRAMESTATS_WINDOW;
    if (stats->count < BG_FRAMESTATS_WINDOW) {
        ++stats->count;
    }
    return seconds * 1000.0 > framestats_budget_ms(stats);
}

int framestats_count(const BgFrameStats *stats) {
    return stats ? stats->count : 0;
}

double framestats_average(const BgFrameStats *stats) {
    if (!stats || stats->count <= 0) {
        return 0.0;
    }
    double sum = 0.0;
    for (int i = 0; i < stats->count; ++i) {
        sum += stats->samples[i];
    }
    return sum / (double)stats->count;
}

double framestats_worst(const BgFrameStats *stats) {
    if (!stats || stats->count <= 0) {
        return 0.0;
    }
    double worst = stats->samples[0];
    for (int i = 1; i < stats->count; ++i) {
        if (stats->samples[i] > worst) {
            worst = stats->samples[i];
        }
    }
    return worst;
}

int framestats_over(const BgFrameStats *stats) {
    if (!stats || stats->count <= 0) {
        return 0;
    }
    const double budget = framestats_budget_ms(stats);
    int over = 0;
    for (int i = 0; i < stats->count; ++i) {
        if (stats->samples[i] * 1000.0 > budget) {
            ++over;
        }
    }
    return over;
}

const char *framestats_label(const BgFrameStats *stats, char *out, size_t size) {
    if (!out || size == 0) {
        return "";
    }
    out[0] = '\0';
    if (!stats || stats->count <= 0) {
        return out;
    }
    snprintf(out, size, "%.1f MS AVG  %.1f MS PEAK  %d OVER",
             framestats_average(stats) * 1000.0, framestats_worst(stats) * 1000.0,
             framestats_over(stats));
    return out;
}
