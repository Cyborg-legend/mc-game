/* Headless check: the column streaming queue holds the columns a border step
 * made visible, hands them back nearest first, drops what the player walked
 * past, and lets the pump spend only a slice of a frame on them. */
#include "streamqueue.h"

#include <stdio.h>

static int checks = 0;
static int failures = 0;

static void expect(int ok, const char *what) {
    ++checks;
    if (!ok) {
        ++failures;
        printf("FAIL: %s\n", what);
    }
}

/* Fills an empty queue with the ring of columns around the origin up to
 * `radius`, the same shape the view distance describes. */
static int fill_ring(BgStreamQueue *queue, int radius) {
    int added = 0;
    for (int dz = -radius; dz <= radius; ++dz) {
        for (int dx = -radius; dx <= radius; ++dx) {
            if (bg_streamq_add(queue, dx, dz)) {
                ++added;
            }
        }
    }
    return added;
}

int main(void) {
    BgStreamQueue queue;

    expect(BG_STREAMQ_MAX > 0, "the queue holds something");
    expect(BG_STREAMQ_MAX >= 27 * 27, "the queue fits a fresh ring at the widest view");
    expect(BG_STREAMQ_PER_FRAME >= 0, "the per-frame count is a real number");

    /* An empty queue. */
    bg_streamq_clear(&queue);
    expect(bg_streamq_count(&queue) == 0, "a cleared queue is empty");
    expect(!bg_streamq_contains(&queue, 0, 0), "nothing is queued yet");
    expect(!bg_streamq_take_nearest(&queue, 0, 0, NULL), "an empty queue hands nothing back");
    expect(bg_streamq_prune(&queue, 10, 10, 3) == 0, "pruning an empty queue drops nothing");

    /* Adding, deduplicating and counting. */
    expect(bg_streamq_add(&queue, 3, -2), "a column can be queued");
    expect(bg_streamq_count(&queue) == 1, "and it is in the queue");
    expect(bg_streamq_contains(&queue, 3, -2), "and it can be found by its coordinates");
    expect(!bg_streamq_contains(&queue, -2, 3), "axes are not swapped for it");
    expect(bg_streamq_add(&queue, 3, -2), "queuing the same column again is accepted");
    expect(bg_streamq_count(&queue) == 1, "but it is not stored twice");
    expect(bg_streamq_add(&queue, -5, 5), "a second column can be queued");
    expect(bg_streamq_count(&queue) == 2, "both are waiting");
    expect(bg_streamq_add(NULL, 0, 0) == 0, "a missing queue takes nothing");

    /* Nearest first, measured the way the view distance is. */
    BgStreamColumn taken;
    bg_streamq_clear(&queue);
    bg_streamq_add(&queue, 7, 0);
    bg_streamq_add(&queue, 1, 1);
    bg_streamq_add(&queue, -3, -3);
    expect(bg_streamq_take_nearest(&queue, 0, 0, &taken), "a filled queue hands a column back");
    expect(taken.cx == 1 && taken.cz == 1, "the nearest column comes first");
    expect(bg_streamq_count(&queue) == 2, "and it leaves the queue");
    expect(!bg_streamq_contains(&queue, 1, 1), "for good");
    expect(bg_streamq_take_nearest(&queue, 0, 0, &taken), "there is more to take");
    expect(taken.cx == -3, "the next nearest follows");
    expect(bg_streamq_take_nearest(&queue, 0, 0, &taken), "the last one too");
    expect(taken.cx == 7, "even when it is the furthest");
    expect(!bg_streamq_take_nearest(&queue, 0, 0, &taken), "then the queue is empty");

    /* A diagonal gap counts as its larger axis, so a column two across and two
     * along is as far as one two across and none along. */
    bg_streamq_clear(&queue);
    bg_streamq_add(&queue, 5, 0);
    bg_streamq_add(&queue, 2, 2);
    (void)bg_streamq_take_nearest(&queue, 0, 0, &taken);
    expect(taken.cx == 2 && taken.cz == 2, "a diagonal counts by its wider axis");

    /* Nearest first while walking, so what is coming into view is meshed before
     * what is already behind the player. */
    bg_streamq_clear(&queue);
    bg_streamq_add(&queue, -4, 0);
    bg_streamq_add(&queue, 6, 0);
    bg_streamq_add(&queue, 1, 0);
    (void)bg_streamq_take_nearest(&queue, 5, 0, &taken);
    expect(taken.cx == 6, "the nearest to the player wins, not the first queued");

    /* Ties keep the column that has waited longest. */
    bg_streamq_clear(&queue);
    bg_streamq_add(&queue, 2, 0);
    bg_streamq_add(&queue, -2, 0);
    (void)bg_streamq_take_nearest(&queue, 0, 0, &taken);
    expect(taken.cx == 2, "a tie goes to the column queued first");
    (void)bg_streamq_take_nearest(&queue, 0, 0, &taken);
    expect(taken.cx == -2, "and the other follows");

    /* Pruning drops what is no longer in view and keeps the rest. */
    bg_streamq_clear(&queue);
    bg_streamq_add(&queue, 0, 0);
    bg_streamq_add(&queue, 3, 0);
    bg_streamq_add(&queue, -4, 0);
    bg_streamq_add(&queue, 0, 9);
    expect(bg_streamq_prune(&queue, 0, 0, 3) == 2, "two columns are out of view");
    expect(bg_streamq_count(&queue) == 2, "two stay");
    expect(bg_streamq_contains(&queue, 0, 0), "the one at the centre stays");
    expect(bg_streamq_contains(&queue, 3, 0), "the one on the edge stays");
    expect(!bg_streamq_contains(&queue, -4, 0), "the one just outside goes");
    expect(!bg_streamq_contains(&queue, 0, 9), "and so does the far one");
    expect(bg_streamq_prune(&queue, 0, 0, -5) == 1, "a negative radius is read as zero");
    expect(bg_streamq_count(&queue) == 1, "so only the column under the player stays");
    expect(bg_streamq_contains(&queue, 0, 0), "and it is the one at the centre");
    bg_streamq_clear(&queue);

    /* A player who has walked on carries the kept columns rather than losing
     * them: pruning around the new centre keeps what is still in front. */
    bg_streamq_clear(&queue);
    bg_streamq_add(&queue, 9, 0);
    bg_streamq_add(&queue, 40, 0);
    expect(bg_streamq_prune(&queue, 8, 0, 4) == 1, "one column fell behind");
    expect(bg_streamq_contains(&queue, 9, 0), "the one ahead of the player stays");

    /* The per-frame allowance. */
    expect(bg_streamq_allow(999.0, 0.002, 0), "the first column is always allowed");
    expect(bg_streamq_allow(0.0, 0.002, 1), "a quick first column leaves room");
    expect(!bg_streamq_allow(0.002, 0.002, 1), "a spent slice stops the pump");
    expect(!bg_streamq_allow(0.0001, 0.0, 1), "no slice means nothing more");
    expect(!bg_streamq_allow(0.0, 0.008, BG_STREAMQ_PER_FRAME),
           "the per-frame count stops the pump");
    expect(!bg_streamq_allow(0.0, 100.0, BG_STREAMQ_PER_FRAME + 5),
           "a huge slice cannot beat the count");
    expect(bg_streamq_allow(0.0001, 0.008, -2), "a bogus count starts from zero");

    /* A whole fresh ring fits, and the pump then takes it apart. */
    bg_streamq_clear(&queue);
    const int ring = 27 * 27;
    expect(fill_ring(&queue, 13) == ring, "a fresh ring at the widest view fits");
    expect(bg_streamq_count(&queue) == ring, "and every column is waiting");
    {
        int meshed = 0;
        const double limit = 0.004;
        while (bg_streamq_allow(0.001, limit, meshed) &&
               bg_streamq_take_nearest(&queue, 0, 0, &taken)) {
            ++meshed;
            if (meshed > ring) {
                break;
            }
        }
        expect(meshed == BG_STREAMQ_PER_FRAME, "one frame meshes only its share of the ring");
        expect(bg_streamq_count(&queue) == ring - BG_STREAMQ_PER_FRAME,
               "the rest waits for the next frames");
    }
    /* Draining it all takes the same number of columns, none twice. */
    {
        int drained = 0;
        while (bg_streamq_take_nearest(&queue, 0, 0, &taken)) {
            ++drained;
        }
        expect(drained == ring - BG_STREAMQ_PER_FRAME, "the rest drains exactly once each");
        expect(bg_streamq_count(&queue) == 0, "and the queue ends empty");
    }

    /* A full queue reports it instead of growing past its bounds. */
    bg_streamq_clear(&queue);
    for (int i = 0; i < BG_STREAMQ_MAX; ++i) {
        if (!bg_streamq_add(&queue, i, 0)) {
            expect(0, "the queue accepted every column up to its bound");
            break;
        }
    }
    expect(bg_streamq_count(&queue) == BG_STREAMQ_MAX, "the queue filled to its bound");
    expect(!bg_streamq_add(&queue, -1, 0), "a full queue refuses a new column");
    expect(bg_streamq_add(&queue, 0, 0), "but a waiting column is still a no-op success");
    expect(bg_streamq_count(&queue) == BG_STREAMQ_MAX, "so the queue did not grow");
    bg_streamq_clear(&queue);
    expect(bg_streamq_count(&queue) == 0, "clearing frees the whole queue at once");

    if (failures == 0) {
        printf("streamqueue: %d checks passed\n", checks);
        return 0;
    }
    printf("streamqueue: %d of %d checks failed\n", failures, checks);
    return 1;
}
