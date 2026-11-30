#include "remesh.h"

#include <string.h>

void bg_remesh_clear(BgRemeshQueue *queue) {
    if (!queue) {
        return;
    }
    queue->count = 0;
}

int bg_remesh_count(const BgRemeshQueue *queue) {
    return queue ? queue->count : 0;
}

bool bg_remesh_contains(const BgRemeshQueue *queue, BgRemeshKey key) {
    if (!queue) {
        return false;
    }
    for (int i = 0; i < queue->count; ++i) {
        const BgRemeshKey *other = &queue->keys[i];
        if (other->cx == key.cx && other->cy == key.cy && other->cz == key.cz) {
            return true;
        }
    }
    return false;
}

BgRemeshAdd bg_remesh_add(BgRemeshQueue *queue, BgRemeshKey key) {
    if (!queue) {
        return BG_REMESH_FULL;
    }
    /* A duplicate is checked before the capacity so an edit to a chunk that is
     * already waiting never grows the queue. */
    if (bg_remesh_contains(queue, key)) {
        return BG_REMESH_ALREADY_QUEUED;
    }
    if (queue->count >= BG_REMESH_QUEUE_MAX) {
        return BG_REMESH_FULL;
    }
    queue->keys[queue->count++] = key;
    return BG_REMESH_ADDED;
}

bool bg_remesh_take(BgRemeshQueue *queue, BgRemeshKey *out) {
    if (!queue || queue->count <= 0) {
        return false;
    }
    if (out) {
        *out = queue->keys[0];
    }
    queue->count -= 1;
    if (queue->count > 0) {
        memmove(&queue->keys[0], &queue->keys[1],
                (size_t)queue->count * sizeof(queue->keys[0]));
    }
    return true;
}

bool bg_remesh_allow(double elapsed, double limit, int meshed) {
    if (meshed < 0) {
        meshed = 0;
    }
    if (meshed == 0) {
        return true;
    }
    if (meshed >= BG_REMESH_PER_FRAME) {
        return false;
    }
    if (limit <= 0.0) {
        return false;
    }
    return elapsed < limit;
}
