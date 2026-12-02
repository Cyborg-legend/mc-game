/* Headless check: a list longer than its window scrolls just enough to keep
 * the selected row on screen, never shows a gap, and says which rows are up. */
#include "scrollwindow.h"

#include <stdio.h>
#include <string.h>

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
    char label[32];

    /* How many rows fit. */
    expect(bg_scrollwindow_fit(100.0f, 400.0f, 50.0f) == 6, "six rows fit in 300 pixels");
    expect(bg_scrollwindow_fit(0.0f, 720.0f, 50.0f) == 14, "a tall window fits more rows");
    expect(bg_scrollwindow_fit(100.0f, 400.0f, 1000.0f) == 0, "a row taller than the span fits none");
    expect(bg_scrollwindow_fit(400.0f, 100.0f, 50.0f) == 0, "an upside-down span fits none");
    expect(bg_scrollwindow_fit(100.0f, 400.0f, 0.0f) == 0, "a zero pitch fits none");
    expect(bg_scrollwindow_fit(100.0f, 400.0f, -50.0f) == 0, "a negative pitch fits none");
    expect(bg_scrollwindow_fit(100.0f, 149.0f, 50.0f) == 0, "less than a row of room fits none");

    /* The list bottom is the button row, so the gap keeps them apart. */
    expect(bg_scrollwindow_rows_above(100.0f, 500.0f, 16.0f, 50.0f) ==
               bg_scrollwindow_fit(100.0f, 484.0f, 50.0f),
           "the rows stop a gap above the buttons");
    expect(bg_scrollwindow_rows_above(100.0f, 500.0f, 16.0f, 50.0f) == 7,
           "seven rows fit above a far button row");
    expect(bg_scrollwindow_rows_above(100.0f, 300.0f, 16.0f, 50.0f) == 3,
           "raising the buttons takes rows away");
    expect(bg_scrollwindow_rows_above(100.0f, 105.0f, 16.0f, 50.0f) == 0,
           "a button row on top of the list leaves no rows");
    expect(bg_scrollwindow_rows_above(100.0f, 300.0f, 900.0f, 50.0f) == 0,
           "a gap wider than the space leaves no rows");
    expect(bg_scrollwindow_rows_above(100.0f, 300.0f, -20.0f, 50.0f) == 4,
           "a negative gap is read as none");
    expect(bg_scrollwindow_rows_above(100.0f, 100.0f, 0.0f, 50.0f) == 0,
           "buttons level with the list leave no rows");

    /* A list that already fits never scrolls. */
    expect(bg_scrollwindow_first(0, 0, 5, 8) == 0, "a short list starts at the top");
    expect(bg_scrollwindow_first(0, 4, 5, 5) == 0, "the last row of a fitting list needs no scroll");
    expect(bg_scrollwindow_first(3, 1, 5, 8) == 0, "a stale scroll is pulled back when it fits");

    /* Stepping down past the bottom scrolls by one row at a time. */
    expect(bg_scrollwindow_first(0, 0, 24, 8) == 0, "the first row needs no scroll");
    expect(bg_scrollwindow_first(0, 7, 24, 8) == 0, "the last visible row of the first window holds");
    expect(bg_scrollwindow_first(0, 8, 24, 8) == 1, "one past it scrolls by one");
    expect(bg_scrollwindow_first(0, 20, 24, 8) == 13, "a jump down puts the row at the bottom");
    expect(bg_scrollwindow_first(13, 23, 24, 8) == 16, "the last row sits at the bottom of the list");
    expect(bg_scrollwindow_first(16, 23, 24, 8) == 16, "and the window stops there");

    /* Stepping back up past the top scrolls back by one. */
    expect(bg_scrollwindow_first(13, 13, 24, 8) == 13, "the top visible row holds");
    expect(bg_scrollwindow_first(13, 12, 24, 8) == 12, "one above it scrolls back by one");
    expect(bg_scrollwindow_first(13, 0, 24, 8) == 0, "a jump up puts the row at the top");

    /* Wrapping from the first row to the last one moves the window with it. */
    expect(bg_scrollwindow_first(0, 23, 24, 8) == 16, "a wrap to the end shows the end");
    expect(bg_scrollwindow_first(16, 0, 24, 8) == 0, "a wrap to the start shows the start");

    /* Nonsense in, sane out. */
    expect(bg_scrollwindow_first(-4, 3, 10, 4) == 0, "a negative first is pulled back to the top");
    expect(bg_scrollwindow_first(-4, 7, 10, 4) == 4, "and then follows a selection past its window");
    expect(bg_scrollwindow_first(99, 3, 10, 4) == 3, "a first past the end comes back to the selection");
    expect(bg_scrollwindow_first(0, 3, 10, 0) == 3, "a window of no rows is read as one row");
    expect(bg_scrollwindow_first(0, -5, 10, 4) == 0, "a negative selection reads as the first row");
    expect(bg_scrollwindow_first(0, 40, 10, 4) == 6, "a selection past the end reads as the last row");
    expect(bg_scrollwindow_first(5, 0, 0, 4) == 0, "an empty list has nothing to scroll");
    expect(bg_scrollwindow_first(-5, 0, -3, 4) == 0, "a negative list still reports zero");

    /* Visibility matches the window. */
    expect(bg_scrollwindow_visible(0, 0, 24, 8), "the first row is visible at the top");
    expect(bg_scrollwindow_visible(0, 7, 24, 8), "the last row of the window is visible");
    expect(!bg_scrollwindow_visible(0, 8, 24, 8), "the row after it is not");
    expect(!bg_scrollwindow_visible(0, 24, 24, 8), "a row past the list is never visible");
    expect(!bg_scrollwindow_visible(0, -1, 24, 8), "a negative row is never visible");
    expect(bg_scrollwindow_visible(16, 23, 24, 8), "the end of the list is visible once scrolled");
    expect(!bg_scrollwindow_visible(16, 15, 24, 8), "the row just above the window is not");
    expect(bg_scrollwindow_visible(2, 2, 10, 0), "a window of no rows still shows its first row");
    expect(!bg_scrollwindow_visible(5, 0, 0, 4), "an empty list shows nothing");

    /* Every visible row of every window is inside the list, and the window
     * never runs past the end. */
    {
        int bad = 0;
        for (int total = 0; total <= 30; ++total) {
            for (int fits = 1; fits <= 12; ++fits) {
                for (int selected = 0; selected <= total; ++selected) {
                    const int first = bg_scrollwindow_first(0, selected, total, fits);
                    if (first < 0 || (total > 0 && first > (total > fits ? total - fits : 0))) {
                        ++bad;
                    }
                    if (total > 0 && selected < total &&
                        !bg_scrollwindow_visible(first, selected, total, fits)) {
                        ++bad;
                    }
                }
            }
        }
        expect(bad == 0, "no selection or scroll ever lands outside its list");
    }

    /* The label only appears when there is more list than window. */
    expect(strcmp(bg_scrollwindow_label(0, 5, 8, label, sizeof(label)), "") == 0,
           "a list that fits has no range line");
    expect(strcmp(bg_scrollwindow_label(0, 0, 8, label, sizeof(label)), "") == 0,
           "an empty list has no range line");
    expect(strcmp(bg_scrollwindow_label(0, 24, 8, label, sizeof(label)), "1-8 OF 24") == 0,
           "the first window names its rows");
    expect(strcmp(bg_scrollwindow_label(16, 24, 8, label, sizeof(label)), "17-24 OF 24") == 0,
           "the last window ends at the list");
    expect(strcmp(bg_scrollwindow_label(13, 24, 8, label, sizeof(label)), "14-21 OF 24") == 0,
           "a middle window names both ends");
    expect(strcmp(bg_scrollwindow_label(99, 24, 8, label, sizeof(label)), "17-24 OF 24") == 0,
           "a scroll past the end is read back into range");
    expect(strcmp(bg_scrollwindow_label(-3, 24, 8, label, sizeof(label)), "1-8 OF 24") == 0,
           "a negative scroll is read as the top");
    expect(strcmp(bg_scrollwindow_label(0, 10, 10, label, sizeof(label)), "") == 0,
           "a window exactly as long as the list has no range line");
    expect(strcmp(bg_scrollwindow_label(0, 10, 4, label, sizeof(label)), "1-4 OF 10") == 0,
           "a partial window on a longer list names its rows");
    expect(strcmp(bg_scrollwindow_label(0, 10, 0, label, sizeof(label)), "1-1 OF 10") == 0,
           "a window of no rows reports the one row it shows");
    expect(strcmp(bg_scrollwindow_label(0, 10, 4, NULL, 0), "") == 0,
           "a label with nowhere to write is empty");
    expect(strcmp(bg_scrollwindow_label(0, 10, 4, label, 4), "1-4") == 0,
           "a small buffer still gets a usable label");
    bg_scrollwindow_label(0, 10, 4, label, 4);
    expect(strlen(label) < 4, "and the label is truncated, not overrun");

    /* The wheel turns the window, and stops at either end. */
    expect(bg_scrollwindow_scroll(0, 3, 24, 8) == 3, "three notches down walk three rows");
    expect(bg_scrollwindow_scroll(3, -2, 24, 8) == 1, "two notches up walk two rows back");
    expect(bg_scrollwindow_scroll(0, -5, 24, 8) == 0, "scrolling up at the top stays put");
    expect(bg_scrollwindow_scroll(16, 5, 24, 8) == 16, "scrolling down at the end stays put");
    expect(bg_scrollwindow_scroll(0, 999, 24, 8) == 16, "a fast flick lands on the last window");
    expect(bg_scrollwindow_scroll(16, -999, 24, 8) == 0, "a fast flick back lands on the top");
    expect(bg_scrollwindow_scroll(4, 0, 24, 8) == 4, "no wheel movement moves nothing");
    expect(bg_scrollwindow_scroll(4, 2, 5, 8) == 0, "a list that fits never scrolls");
    expect(bg_scrollwindow_scroll(9, 2, 0, 8) == 0, "an empty list has nothing to scroll");
    expect(bg_scrollwindow_scroll(-4, 2, 24, 8) == 2, "a stale window is read back into range first");
    expect(bg_scrollwindow_scroll(99, -2, 24, 8) == 14, "a window past the end is pulled back first");
    expect(bg_scrollwindow_scroll(0, 2, 24, 0) == 2, "a window of no rows is read as one row");

    /* A wheel moves the window, so the choice is pulled into what it shows. */
    expect(bg_scrollwindow_pick(0, 12, 24, 8) == 7, "a wheel past the choice pulls it to the last row");
    expect(bg_scrollwindow_pick(8, 2, 24, 8) == 8, "a wheel above the choice pulls it to the first row");
    expect(bg_scrollwindow_pick(4, 6, 24, 8) == 6, "a choice on screen keeps its row");
    expect(bg_scrollwindow_pick(0, 99, 24, 8) == 7, "a choice past the list is read to its last row");
    expect(bg_scrollwindow_pick(0, -3, 24, 8) == 0, "a choice before the list is read to the top");
    expect(bg_scrollwindow_pick(3, 5, 1, 8) == 0, "a single-world list keeps its only choice");
    expect(bg_scrollwindow_pick(0, 5, 0, 8) == 0, "an empty list picks nothing");
    expect(bg_scrollwindow_pick(0, 20, 24, 0) == 0, "a window of no rows shows only its first row");

    /* However far the wheel turns, the highlight stays on a row on screen. */
    {
        int bad = 0;
        for (int total = 0; total <= 20; ++total) {
            for (int fits = 1; fits <= 6; ++fits) {
                for (int first = 0; first <= total; ++first) {
                    for (int steps = -5; steps <= 5; ++steps) {
                        const int scrolled = bg_scrollwindow_scroll(first, steps, total, fits);
                        for (int choice = 0; choice <= total; ++choice) {
                            const int picked =
                                bg_scrollwindow_pick(scrolled, choice, total, fits);
                            if (total > 0 &&
                                !bg_scrollwindow_visible(scrolled, picked, total, fits)) {
                                ++bad;
                            }
                        }
                    }
                }
            }
        }
        expect(bad == 0, "a wheel scroll always leaves the choice on a visible row");
    }

    if (failures == 0) {
        printf("scrollwindow: %d checks passed\n", checks);
        return 0;
    }
    printf("scrollwindow: %d of %d checks failed\n", failures, checks);
    return 1;
}
