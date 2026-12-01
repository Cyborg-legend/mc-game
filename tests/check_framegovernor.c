/* Headless check: the frame governor halves the chunk slice while frames keep
 * missing the budget, holds still when a window is merely unremarkable, and
 * walks back up to the full slice once frames are comfortable. */
#include "chunkbudget.h"
#include "framegovernor.h"

#include <math.h>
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

static int near(double a, double b) {
    return fabs(a - b) < 1e-9;
}

/* Feeds `count` frames of `seconds` each and returns how many changed the
 * scale. */
static int feed(BgGovernor *governor, int count, double seconds, double budget) {
    int changes = 0;
    for (int i = 0; i < count; ++i) {
        if (bg_governor_frame(governor, seconds, budget)) {
            ++changes;
        }
    }
    return changes;
}

int main(void) {
    const double budget = 1.0 / 60.0;

    /* The bounds have to be a real range around the fixed slice. */
    expect(BG_GOVERNOR_MIN_SCALE > 0.0, "the slice never shrinks to nothing");
    expect(BG_GOVERNOR_MIN_SCALE < BG_GOVERNOR_MAX_SCALE, "the slice has a range");
    expect(BG_GOVERNOR_MAX_SCALE == 1.0, "the ceiling is the fixed slice itself");
    expect(BG_GOVERNOR_STEP_DOWN > 0.0 && BG_GOVERNOR_STEP_DOWN < 1.0,
           "a bad window shrinks the slice");
    expect(BG_GOVERNOR_STEP_UP > 1.0, "a good window grows the slice");
    expect(BG_GOVERNOR_STEP_UP * BG_GOVERNOR_STEP_DOWN < 1.0,
           "recovery is slower than the cut, so it cannot oscillate in one window");
    expect(BG_GOVERNOR_COMFORT > 0.0 && BG_GOVERNOR_COMFORT < 1.0,
           "comfort sits between an idle frame and the budget");
    expect(BG_GOVERNOR_OVER_SHARE > 0.0 && BG_GOVERNOR_OVER_SHARE < 0.5,
           "a minority of late frames is what triggers a cut");
    expect(BG_GOVERNOR_WINDOW > 1, "a window holds more than one frame");

    /* A fresh governor runs on the full fixed slice. */
    BgGovernor governor;
    bg_governor_reset(&governor);
    expect(near(bg_governor_scale(&governor), BG_GOVERNOR_MAX_SCALE), "a reset governor is full");
    expect(bg_governor_scale(NULL) == BG_GOVERNOR_MAX_SCALE, "no governor means no cut");
    expect(near(bg_governor_limit(&governor, budget), bg_chunkbudget_limit(budget)),
           "a full governor matches the fixed slice");
    expect(near(bg_governor_limit(NULL, budget), bg_chunkbudget_limit(budget)),
           "a missing governor matches the fixed slice");
    expect(near(bg_governor_limit(&governor, 0.0), bg_chunkbudget_limit(0.0)),
           "an unknown target falls back to 60 FPS");
    expect(bg_governor_limit(&governor, budget) > 0.0, "the slice is always positive");

    /* One short window decides nothing. */
    expect(feed(&governor, BG_GOVERNOR_WINDOW - 1, budget * 3.0, budget) == 0,
           "the window is not judged before it is full");
    expect(near(bg_governor_scale(&governor), BG_GOVERNOR_MAX_SCALE),
           "a half-filled window leaves the scale alone");

    /* One late frame completes the window; most of it was over budget. */
    expect(bg_governor_frame(&governor, budget * 3.0, budget) == 1,
           "the frame that fills the window makes the decision at once");
    expect(near(bg_governor_scale(&governor), 0.5), "that window halved the slice");

    bg_governor_reset(&governor);
    expect(feed(&governor, BG_GOVERNOR_WINDOW, budget * 2.0, budget) == 1,
           "a window of late frames changes the slice once");
    expect(near(bg_governor_scale(&governor), 0.5), "a bad window halves the slice");
    expect(near(bg_governor_limit(&governor, budget), bg_chunkbudget_limit(budget) * 0.5),
           "the slice the pumps get is halved");
    expect(feed(&governor, BG_GOVERNOR_WINDOW, budget * 2.0, budget) == 1,
           "a second bad window changes it again");
    expect(near(bg_governor_scale(&governor), 0.25), "the slice keeps halving");

    /* It bottoms out and stays there. */
    feed(&governor, BG_GOVERNOR_WINDOW * 40, budget * 4.0, budget);
    expect(near(bg_governor_scale(&governor), BG_GOVERNOR_MIN_SCALE),
           "the scale stops at its floor");
    expect(bg_governor_scale(&governor) >= BG_GOVERNOR_MIN_SCALE, "the floor is a real bound");
    expect(bg_governor_limit(&governor, budget) > 0.0, "a struggling frame still gets a slice");
    expect(bg_chunkbudget_allow(0.0, bg_governor_limit(&governor, budget), 0),
           "the first chunk of a frame is still allowed at the floor");
    expect(bg_governor_frame(&governor, budget * 4.0, budget) == 0,
           "a governor already at the floor reports no change");
    /* That late frame opened a window; finish it late too, so the next window
     * under test is made only of comfortable frames. */
    expect(feed(&governor, BG_GOVERNOR_WINDOW - 1, budget * 4.0, budget) == 0,
           "a late window at the floor still changes nothing");

    /* Comfortable frames walk the slice back up, no faster than the step. */
    expect(feed(&governor, BG_GOVERNOR_WINDOW, budget * 0.5, budget) == 1,
           "a comfortable window raises the slice");
    expect(near(bg_governor_scale(&governor), BG_GOVERNOR_MIN_SCALE * BG_GOVERNOR_STEP_UP),
           "the raise is one step");
    feed(&governor, BG_GOVERNOR_WINDOW * 60, budget * 0.5, budget);
    expect(near(bg_governor_scale(&governor), BG_GOVERNOR_MAX_SCALE),
           "enough comfortable windows get back to full");
    expect(bg_governor_frame(&governor, budget * 0.5, budget) == 0,
           "a governor already full reports no change");

    /* A window that is merely unremarkable holds the scale: some late frames,
     * but too few to act on, and not comfortable enough to grow. */
    bg_governor_reset(&governor);
    feed(&governor, BG_GOVERNOR_WINDOW, budget * 2.0, budget);
    const double held = bg_governor_scale(&governor);
    expect(near(held, 0.5), "the governor is half way down before the hold");
    {
        int over = (int)(BG_GOVERNOR_WINDOW * BG_GOVERNOR_OVER_SHARE); /* exactly the share */
        int changes = 0;
        for (int i = 0; i < BG_GOVERNOR_WINDOW; ++i) {
            const double seconds = i < over ? budget * 2.0 : budget * 0.5;
            if (bg_governor_frame(&governor, seconds, budget)) {
                ++changes;
            }
        }
        expect(changes == 0, "a window at exactly the over share changes nothing");
        expect(near(bg_governor_scale(&governor), held), "that window holds the scale");
    }
    {
        int changes = 0;
        for (int i = 0; i < BG_GOVERNOR_WINDOW; ++i) {
            const double seconds = i <= (int)(BG_GOVERNOR_WINDOW * BG_GOVERNOR_OVER_SHARE)
                                       ? budget * 2.0
                                       : budget * 0.5;
            if (bg_governor_frame(&governor, seconds, budget)) {
                ++changes;
            }
        }
        expect(changes == 1, "one frame past the over share is enough to cut");
        expect(near(bg_governor_scale(&governor), held * 0.5), "that window halves the slice");
    }

    /* Frames close to the budget but under it are not comfortable, so the
     * slice stays where it is rather than climbing into a hitch. */
    {
        const double before = bg_governor_scale(&governor);
        int changes = 0;
        for (int i = 0; i < BG_GOVERNOR_WINDOW; ++i) {
            if (bg_governor_frame(&governor, budget * 0.95, budget)) {
                ++changes;
            }
        }
        expect(changes == 0, "frames just under budget do not raise the slice");
        expect(near(bg_governor_scale(&governor), before), "a tight window holds the scale");
    }

    /* Nonsense times are not frames and do not fill the window. */
    bg_governor_reset(&governor);
    feed(&governor, BG_GOVERNOR_WINDOW, budget * 2.0, budget);
    expect(near(bg_governor_scale(&governor), 0.5), "half way down before the junk");
    expect(!bg_governor_frame(&governor, NAN, budget), "a NaN frame is ignored");
    expect(!bg_governor_frame(&governor, -1.0, budget), "a negative frame is ignored");
    expect(!bg_governor_frame(&governor, INFINITY, budget), "an infinite frame is ignored");
    expect(!bg_governor_frame(&governor, 1.0e7, budget), "an absurd frame is ignored");
    expect(!bg_governor_frame(NULL, budget, budget), "a missing governor accepts nothing");
    expect(near(bg_governor_scale(&governor), 0.5), "junk left the scale alone");
    expect(feed(&governor, BG_GOVERNOR_WINDOW - 1, budget * 0.5, budget) == 0,
           "junk frames did not count towards the window");
    expect(feed(&governor, 1, budget * 0.5, budget) == 1,
           "the window was still empty after the junk");

    /* A missing budget means 60 FPS rather than no decision at all. */
    bg_governor_reset(&governor);
    expect(feed(&governor, BG_GOVERNOR_WINDOW, budget * 2.0, 0.0) == 1,
           "a zero budget is judged against 60 FPS");
    expect(near(bg_governor_scale(&governor), 0.5), "that judgement is the 60 FPS one");

    /* A reset after a bad patch goes straight back to the fixed slice. */
    bg_governor_reset(&governor);
    expect(near(bg_governor_scale(&governor), BG_GOVERNOR_MAX_SCALE),
           "a reset forgets the bad patch");

    /* Over a whole run the slice stays inside its bounds. */
    bg_governor_reset(&governor);
    for (int i = 0; i < 4000; ++i) {
        const double seconds = (i % 7 < 2) ? budget * 3.0 : budget * 0.1;
        bg_governor_frame(&governor, seconds, budget);
        const double scale = bg_governor_scale(&governor);
        if (!(scale >= BG_GOVERNOR_MIN_SCALE && scale <= BG_GOVERNOR_MAX_SCALE)) {
            expect(0, "the scale left its bounds during a mixed run");
            break;
        }
    }
    expect(1, "the scale stayed inside its bounds through a mixed run");

    if (failures == 0) {
        printf("framegovernor: %d checks passed\n", checks);
        return 0;
    }
    printf("framegovernor: %d of %d checks failed\n", failures, checks);
    return 1;
}
