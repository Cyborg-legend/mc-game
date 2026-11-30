#ifndef BLOCKFORGE_C_REMESH_H
#define BLOCKFORGE_C_REMESH_H

#include <stdbool.h>

/* Placing or breaking one block changes the faces of its own chunk and of the
 * neighbours it touches, so a single click can dirty up to eight chunks.
 * Meshing them all inside the click's frame is a visible hitch, so the dirty
 * chunks are queued instead: deduplicated, so holding the mouse button on one
 * spot does not pile up the same work, and drained a few per frame inside a
 * slice of that frame's budget. The bookkeeping is pure arithmetic so a
 * headless check can cover it. */

/* Chunks remembered at once. Reaching this means the pump is not keeping up
 * with the edits, so the caller meshes the chunk at once rather than leaving
 * stale geometry on screen. */
#define BG_REMESH_QUEUE_MAX 96

/* Chunks meshed in one frame at most, after the first one. */
#define BG_REMESH_PER_FRAME 4

/* One chunk of a column: the vertical neighbours are separate chunks. */
typedef struct BgRemeshKey {
    int cx, cy, cz;
} BgRemeshKey;

typedef struct BgRemeshQueue {
    BgRemeshKey keys[BG_REMESH_QUEUE_MAX];
    int count;
} BgRemeshQueue;

typedef enum {
    BG_REMESH_ADDED = 0,
    BG_REMESH_ALREADY_QUEUED,
    BG_REMESH_FULL
} BgRemeshAdd;

void bg_remesh_clear(BgRemeshQueue *queue);
int bg_remesh_count(const BgRemeshQueue *queue);
bool bg_remesh_contains(const BgRemeshQueue *queue, BgRemeshKey key);

/* Queues a chunk for the next pump. A chunk that is already waiting is not
 * queued twice; a full queue is reported so the caller can mesh at once. */
BgRemeshAdd bg_remesh_add(BgRemeshQueue *queue, BgRemeshKey key);

/* Takes the chunk that has waited longest; false when the queue is empty. */
bool bg_remesh_take(BgRemeshQueue *queue, BgRemeshKey *out);

/* True when another chunk may be meshed this frame: the first one always is,
 * so the block just edited shows up immediately; after that the count must stay
 * under BG_REMESH_PER_FRAME and the time spent under the frame's slice. */
bool bg_remesh_allow(double elapsed, double limit, int meshed);

#endif /* BLOCKFORGE_C_REMESH_H */
