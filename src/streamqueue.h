#ifndef BLOCKFORGE_C_STREAMQUEUE_H
#define BLOCKFORGE_C_STREAMQUEUE_H

#include <stdbool.h>

/* Walking across a chunk border makes a whole ring of new columns visible at
 * once: at the default view distance a single step adds over a hundred of them,
 * and each column is several chunks of meshing. Doing that inside the step's
 * frame is the biggest hitch the game can produce, so the columns wait in this
 * queue instead and a pump meshes a few of them per frame, nearest the player
 * first. A column that is already waiting is not queued twice, and columns
 * left behind by a sprint are dropped rather than meshed.
 *
 * Nothing here knows about chunks or the renderer: it is a bounded list of
 * coordinates and some distance arithmetic, so the headless `streamqueue` check
 * covers it. */

/* Room for the largest fresh ring the view distance allows, with a little
 * slack: a radius of 12 enqueues 27 x 27 columns. */
#define BG_STREAMQ_MAX 768

/* Columns meshed in one frame at most, after the first one. */
#define BG_STREAMQ_PER_FRAME 2

typedef struct {
    int cx, cz;
} BgStreamColumn;

typedef struct {
    BgStreamColumn columns[BG_STREAMQ_MAX];
    int count;
} BgStreamQueue;

void bg_streamq_clear(BgStreamQueue *queue);
int bg_streamq_count(const BgStreamQueue *queue);
bool bg_streamq_contains(const BgStreamQueue *queue, int cx, int cz);

/* Queues a column. A column that is already waiting is not queued twice.
 * Returns false when the queue is full or there is nowhere to store it, so the
 * caller can mesh that column at once instead of leaving a hole. */
bool bg_streamq_add(BgStreamQueue *queue, int cx, int cz);

/* Takes the queued column nearest to (cx, cz), measured in columns the way the
 * view distance is: the larger of the two axis gaps. Ties go to the column that
 * was queued first, so the order is stable. False when the queue is empty. */
bool bg_streamq_take_nearest(BgStreamQueue *queue, int cx, int cz, BgStreamColumn *out);

/* Drops every column further than `radius` columns from (cx, cz), which is what
 * a player who has already walked away no longer sees. Returns how many went. */
int bg_streamq_prune(BgStreamQueue *queue, int cx, int cz, int radius);

/* True while another column may be meshed this frame: the first one always is,
 * so a fresh border makes progress even on a struggling machine; after that the
 * count must stay under BG_STREAMQ_PER_FRAME and the time under the slice. */
bool bg_streamq_allow(double elapsed, double limit, int meshed);

#endif /* BLOCKFORGE_C_STREAMQUEUE_H */
