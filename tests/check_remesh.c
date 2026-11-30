/* Headless check: the dirty-chunk queue behind per-frame remeshing. It remembers
 * each chunk once, drains oldest first, reports a full queue so the caller can
 * fall back to meshing at once, and never lets one frame mesh more than its
 * share. */
#include "remesh.h"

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

static BgRemeshKey key(int cx, int cy, int cz) {
    BgRemeshKey k;
    k.cx = cx;
    k.cy = cy;
    k.cz = cz;
    return k;
}

int main(void) {
    expect(BG_REMESH_QUEUE_MAX > 0, "the queue has room for the chunks of an edit");
    expect(BG_REMESH_PER_FRAME > 0, "a frame meshes at least the edited chunk");

    BgRemeshQueue queue;
    bg_remesh_clear(&queue);
    expect(bg_remesh_count(&queue) == 0, "a cleared queue is empty");
    expect(!bg_remesh_take(&queue, NULL), "taking from an empty queue fails");

    /* --- a single edit queues its band once --- */
    expect(bg_remesh_add(&queue, key(2, 3, 4)) == BG_REMESH_ADDED, "the first chunk is queued");
    expect(bg_remesh_count(&queue) == 1, "the queue counts it");
    expect(bg_remesh_contains(&queue, key(2, 3, 4)), "the queued chunk is found");
    expect(!bg_remesh_contains(&queue, key(2, 4, 4)), "a chunk above it is not queued yet");
    expect(bg_remesh_add(&queue, key(2, 3, 4)) == BG_REMESH_ALREADY_QUEUED,
           "the same chunk is queued once");
    expect(bg_remesh_count(&queue) == 1, "a duplicate grows nothing");

    /* --- a block edit dirties the vertical band around it --- */
    for (int cy = 2; cy <= 4; ++cy) {
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                bg_remesh_add(&queue, key(dx, cy, dz));
            }
        }
    }
    expect(bg_remesh_count(&queue) <= 1 + 3 * 9, "the band is bounded by three cube layers");
    expect(bg_remesh_contains(&queue, key(1, 2, 1)), "a corner of the band is queued");
    expect(bg_remesh_contains(&queue, key(-1, 4, -1)), "the far corner of the band is queued");

    /* --- oldest first, so an edit is never starved --- */
    bg_remesh_clear(&queue);
    bg_remesh_add(&queue, key(7, 0, 0));
    bg_remesh_add(&queue, key(8, 0, 0));
    bg_remesh_add(&queue, key(9, 0, 0));
    BgRemeshKey out;
    expect(bg_remesh_take(&queue, &out) && out.cx == 7, "the oldest chunk comes out first");
    expect(bg_remesh_take(&queue, &out) && out.cx == 8, "then the next one");
    expect(bg_remesh_count(&queue) == 1, "the queue shrinks as it drains");
    expect(bg_remesh_take(&queue, &out) && out.cx == 9, "the last chunk comes out");
    expect(bg_remesh_count(&queue) == 0, "draining empties the queue");
    expect(!bg_remesh_take(&queue, &out), "a drained queue takes nothing");

    /* --- a full queue asks the caller to mesh now --- */
    bg_remesh_clear(&queue);
    int added = 0;
    for (int i = 0; i < BG_REMESH_QUEUE_MAX + 10; ++i) {
        if (bg_remesh_add(&queue, key(i, 0, 0)) == BG_REMESH_ADDED) {
            ++added;
        }
    }
    expect(added == BG_REMESH_QUEUE_MAX, "the queue stops at its capacity");
    expect(bg_remesh_count(&queue) == BG_REMESH_QUEUE_MAX, "a full queue keeps every slot");
    expect(bg_remesh_add(&queue, key(999, 0, 0)) == BG_REMESH_FULL, "a full queue refuses more");
    expect(bg_remesh_add(&queue, key(0, 0, 0)) == BG_REMESH_ALREADY_QUEUED,
           "a queued chunk is still recognised when the queue is full");
    expect(bg_remesh_take(&queue, &out) && out.cx == 0, "the full queue still drains in order");
    expect(bg_remesh_add(&queue, key(999, 0, 0)) == BG_REMESH_ADDED,
           "room freed by a drain is usable again");

    /* --- one frame only spends its share --- */
    expect(bg_remesh_allow(999.0, 0.002, 0), "the first chunk is always allowed");
    expect(bg_remesh_allow(0.0, 0.002, 1), "a quick chunk leaves room for more");
    expect(!bg_remesh_allow(0.002, 0.002, 1), "a spent slice stops the pump");
    expect(!bg_remesh_allow(5.0, 0.002, 2), "an over-budget frame stops the pump");
    expect(bg_remesh_allow(0.001, 0.002, BG_REMESH_PER_FRAME - 1),
           "the last chunk under the cap is allowed");
    expect(!bg_remesh_allow(0.0, 100.0, BG_REMESH_PER_FRAME), "the cap stops the pump");
    expect(!bg_remesh_allow(0.0, 0.0, 1), "no slice means no more chunks");
    expect(bg_remesh_allow(0.0, 0.002, -3), "a bogus count starts from zero");

    /* --- a burst of edits drains over a few frames --- */
    bg_remesh_clear(&queue);
    for (int cy = 0; cy < 3; ++cy) {
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                bg_remesh_add(&queue, key(dx, cy, dz));
            }
        }
    }
    const int dirty = bg_remesh_count(&queue);
    int frames = 0;
    int meshed = 0;
    while (frames < 20 && bg_remesh_count(&queue) > 0) {
        /* No time spent, so only the count cap limits this frame. */
        int this_frame = 0;
        BgRemeshKey taken;
        while (bg_remesh_allow(0.0, 0.004, this_frame) && bg_remesh_take(&queue, &taken)) {
            ++this_frame;
        }
        expect(this_frame > 0 && this_frame <= BG_REMESH_PER_FRAME,
               "a frame meshes between one chunk and the cap");
        meshed += this_frame;
        ++frames;
    }
    expect(meshed == dirty, "every queued chunk is meshed exactly once");
    expect(frames > 1, "a whole band is spread over several frames");
    expect(frames <= 7, "and a band still drains within a few frames");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
