/* Headless check: the per-frame chunk adoption budget always lets the first
 * chunk through, then stops on the time slice and the hard count cap. */
#include "chunkbudget.h"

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

int main(void) {
    expect(BG_CHUNKBUDGET_MAX_CHUNKS > 0, "the cap allows some progress");
    expect(BG_CHUNKBUDGET_FRACTION > 0.0 && BG_CHUNKBUDGET_FRACTION < 1.0,
           "the slice is only part of a frame");
    expect(BG_CHUNKBUDGET_MIN_SECONDS > 0.0, "the slice never shrinks to nothing");
    expect(BG_CHUNKBUDGET_MIN_SECONDS < BG_CHUNKBUDGET_MAX_SECONDS,
           "the slice has a real range");

    /* A quarter of 1/60 s is a few milliseconds: inside both bounds. */
    const double sixty = bg_chunkbudget_limit(1.0 / 60.0);
    expect(sixty > BG_CHUNKBUDGET_MIN_SECONDS && sixty < BG_CHUNKBUDGET_MAX_SECONDS,
           "a 60 FPS frame gets a slice inside the range");
    expect(sixty > 0.002 && sixty < 0.006, "a 60 FPS slice is a few milliseconds");
    expect(bg_chunkbudget_limit(1.0 / 1000.0) == BG_CHUNKBUDGET_MIN_SECONDS,
           "a very fast frame still gets the floor");
    expect(bg_chunkbudget_limit(1.0 / 120.0) > 0.0 &&
               bg_chunkbudget_limit(1.0 / 120.0) < sixty,
           "a 120 FPS target gets a smaller slice");

    /* 1/30 s * 0.25 is over the ceiling, so the ceiling wins. */
    expect(bg_chunkbudget_limit(1.0 / 30.0) == BG_CHUNKBUDGET_MAX_SECONDS,
           "a slow frame is capped at the ceiling");
    expect(bg_chunkbudget_limit(0.0) == sixty, "an unknown target falls back to 60 FPS");
    expect(bg_chunkbudget_limit(-1.0) == sixty, "a negative target falls back to 60 FPS");

    /* The time slice. */
    expect(bg_chunkbudget_allow(999.0, 0.002, 0), "the first chunk is always allowed");
    expect(bg_chunkbudget_allow(0.0, 0.002, 1), "a quick first chunk leaves room");
    expect(!bg_chunkbudget_allow(0.002, 0.002, 1), "a spent slice stops the pump");
    expect(!bg_chunkbudget_allow(5.0, 0.002, 1), "an over-budget frame stops the pump");
    expect(bg_chunkbudget_allow(0.001, 0.002, 3), "a partly spent slice keeps going");
    expect(!bg_chunkbudget_allow(0.0, 0.0, 1), "no slice means nothing more");

    /* The hard cap applies even when the chunks were free. */
    expect(bg_chunkbudget_allow(0.0, 0.008, BG_CHUNKBUDGET_MAX_CHUNKS - 1),
           "the last chunk under the cap is allowed");
    expect(!bg_chunkbudget_allow(0.0, 0.008, BG_CHUNKBUDGET_MAX_CHUNKS),
           "the cap stops the pump");
    expect(!bg_chunkbudget_allow(0.0, 100.0, BG_CHUNKBUDGET_MAX_CHUNKS + 40),
           "a huge slice cannot beat the cap");
    expect(bg_chunkbudget_allow(0.0, 0.008, -3), "a bogus count starts from zero");

    /* Walking with the pump in place: each frame adopts a bounded number. */
    int frames = 0;
    int adopted = 0;
    while (frames < 100 && adopted < 40) {
        const double limit = bg_chunkbudget_limit(1.0 / 60.0);
        int this_frame = 0;
        while (bg_chunkbudget_allow((double)this_frame * limit * 0.5, limit, this_frame)) {
            ++this_frame;
        }
        expect(this_frame > 0 && this_frame <= BG_CHUNKBUDGET_MAX_CHUNKS,
               "a frame adopts between one and the cap");
        adopted += this_frame;
        ++frames;
    }
    expect(frames < 100, "a capped pump still drains the backlog");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
