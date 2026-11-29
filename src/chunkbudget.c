#include "chunkbudget.h"

double bg_chunkbudget_limit(double target_seconds) {
    if (target_seconds <= 0.0) {
        target_seconds = 1.0 / 60.0;
    }
    double limit = target_seconds * BG_CHUNKBUDGET_FRACTION;
    if (limit < BG_CHUNKBUDGET_MIN_SECONDS) {
        limit = BG_CHUNKBUDGET_MIN_SECONDS;
    }
    if (limit > BG_CHUNKBUDGET_MAX_SECONDS) {
        limit = BG_CHUNKBUDGET_MAX_SECONDS;
    }
    return limit;
}

bool bg_chunkbudget_allow(double elapsed, double limit, int adopted) {
    if (adopted < 0) {
        adopted = 0;
    }
    if (adopted >= BG_CHUNKBUDGET_MAX_CHUNKS) {
        return false;
    }
    if (adopted == 0) {
        return true;
    }
    if (limit <= 0.0) {
        return false;
    }
    return elapsed < limit;
}
