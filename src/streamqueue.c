#include "streamqueue.h"

#include <string.h>

void bg_streamq_clear(BgStreamQueue *queue) {
    if (!queue) {
        return;
    }
    queue->count = 0;
}

int bg_streamq_count(const BgStreamQueue *queue) {
    return queue ? queue->count : 0;
}

bool bg_streamq_contains(const BgStreamQueue *queue, int cx, int cz) {
    if (!queue) {
        return false;
    }
    for (int i = 0; i < queue->count; ++i) {
        if (queue->columns[i].cx == cx && queue->columns[i].cz == cz) {
            return true;
        }
    }
    return false;
}

bool bg_streamq_add(BgStreamQueue *queue, int cx, int cz) {
    if (!queue) {
        return false;
    }
    /* Checked before the capacity so a repeat of a waiting column never grows
     * the queue. */
    if (bg_streamq_contains(queue, cx, cz)) {
        return true;
    }
    if (queue->count >= BG_STREAMQ_MAX) {
        return false;
    }
    queue->columns[queue->count].cx = cx;
    queue->columns[queue->count].cz = cz;
    queue->count++;
    return true;
}

/* The larger axis gap, so the ring this queue fills is the square the view
 * distance describes rather than a circle inside it. */
static int stream_gap(int ax, int az, int bx, int bz) {
    int dx = ax - bx;
    int dz = az - bz;
    if (dx < 0) {
        dx = -dx;
    }
    if (dz < 0) {
        dz = -dz;
    }
    return dx > dz ? dx : dz;
}

bool bg_streamq_take_nearest(BgStreamQueue *queue, int cx, int cz, BgStreamColumn *out) {
    if (!queue || queue->count <= 0) {
        return false;
    }
    int best = 0;
    int best_gap = stream_gap(queue->columns[0].cx, queue->columns[0].cz, cx, cz);
    /* Strictly closer only, so a tie keeps the column that was queued first and
     * the order stays stable from frame to frame. */
    for (int i = 1; i < queue->count; ++i) {
        const int gap = stream_gap(queue->columns[i].cx, queue->columns[i].cz, cx, cz);
        if (gap < best_gap) {
            best = i;
            best_gap = gap;
        }
    }
    if (out) {
        *out = queue->columns[best];
    }
    /* Closing the gap rather than swapping the last column in keeps the rest
     * of the queue in the order it was added, which is the order the tie-break
     * above reads. */
    queue->count--;
    if (best < queue->count) {
        memmove(&queue->columns[best], &queue->columns[best + 1],
                (size_t)(queue->count - best) * sizeof(queue->columns[0]));
    }
    return true;
}

int bg_streamq_prune(BgStreamQueue *queue, int cx, int cz, int radius) {
    if (!queue || queue->count <= 0) {
        return 0;
    }
    if (radius < 0) {
        radius = 0;
    }
    int kept = 0;
    for (int i = 0; i < queue->count; ++i) {
        const BgStreamColumn column = queue->columns[i];
        if (stream_gap(column.cx, column.cz, cx, cz) > radius) {
            continue;
        }
        queue->columns[kept++] = column;
    }
    const int dropped = queue->count - kept;
    queue->count = kept;
    return dropped;
}

bool bg_streamq_allow(double elapsed, double limit, int meshed) {
    if (meshed < 0) {
        meshed = 0;
    }
    if (meshed == 0) {
        return true;
    }
    if (meshed >= BG_STREAMQ_PER_FRAME) {
        return false;
    }
    if (limit <= 0.0) {
        return false;
    }
    return elapsed < limit;
}
