/* Headless check: frame-time budget statistics. A missing sample must not move
 * the mean, the ring must keep only its window, the peak must be the worst in
 * that window, and the over-budget count must follow a budget change made in
 * Settings without losing the history. */
#include "framestats.h"

#include <math.h>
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

static int nearly(double a, double b) {
    return fabs(a - b) < 0.000001;
}

int main(void) {
    /* --- an empty window --- */
    BgFrameStats stats;
    framestats_init(&stats, 0);
    expect(framestats_count(&stats) == 0, "a fresh window holds no frames");
    expect(nearly(framestats_average(&stats), 0.0), "and has no average");
    expect(nearly(framestats_worst(&stats), 0.0), "and no peak");
    expect(framestats_over(&stats) == 0, "and nothing over budget");
    expect(framestats_budget_hz(&stats) == BG_FRAMESTATS_DEFAULT_HZ,
           "a zero budget falls back to the default rate");
    expect(nearly(framestats_budget_ms(&stats), 1000.0 / 60.0), "which is 16.7 ms");
    framestats_init(NULL, 100);
    expect(1, "initialising nothing is harmless");
    expect(framestats_budget_hz(NULL) == BG_FRAMESTATS_DEFAULT_HZ, "no stats, no rate");
    expect(nearly(framestats_budget_ms(NULL), 0.0), "no stats, no budget");
    expect(!framestats_push(NULL, 0.01), "pushing to nothing is harmless");

    /* --- budgets --- */
    framestats_init(&stats, 144);
    expect(framestats_budget_hz(&stats) == 144, "a cap becomes the budget");
    expect(nearly(framestats_budget_ms(&stats), 1000.0 / 144.0), "as milliseconds");
    framestats_init(&stats, -30);
    expect(framestats_budget_hz(&stats) == BG_FRAMESTATS_DEFAULT_HZ,
           "a negative rate falls back");
    framestats_init(&stats, 999999);
    expect(framestats_budget_hz(&stats) == BG_FRAMESTATS_MAX_HZ, "an absurd rate is capped");

    /* --- a frame is measured against its budget --- */
    framestats_init(&stats, 60);
    expect(!framestats_push(&stats, 0.010), "10 ms fits a 60 Hz budget");
    expect(framestats_push(&stats, 0.020), "20 ms goes over a 60 Hz budget");
    expect(framestats_count(&stats) == 2, "both frames were kept");
    expect(nearly(framestats_average(&stats), 0.015), "the mean of the window");
    expect(nearly(framestats_worst(&stats), 0.020), "the peak of the window");
    expect(framestats_over(&stats) == 1, "one frame over budget");

    /* --- exactly on budget is not over --- */
    framestats_init(&stats, 60);
    expect(!framestats_push(&stats, 1.0 / 60.0), "a frame exactly on budget is not over");
    expect(framestats_over(&stats) == 0, "so nothing counts against it");

    /* --- a new budget recolours the same samples --- */
    framestats_init(&stats, 60);
    framestats_push(&stats, 0.010);
    framestats_push(&stats, 0.005);
    expect(framestats_over(&stats) == 0, "10 ms fits 60 Hz");
    framestats_set_budget(&stats, 120);
    expect(framestats_budget_hz(&stats) == 120, "the budget follows a settings change");
    expect(framestats_over(&stats) == 1, "and the same history is judged again");
    expect(framestats_count(&stats) == 2, "without losing the samples");
    framestats_set_budget(&stats, 0);
    expect(framestats_budget_hz(&stats) == BG_FRAMESTATS_DEFAULT_HZ,
           "and falls back to the default when cleared");
    expect(framestats_over(&stats) == 0, "which is 60 Hz again");
    framestats_set_budget(NULL, 120);
    expect(1, "retargeting nothing is harmless");

    /* --- nonsense times are ignored, not averaged in --- */
    framestats_init(&stats, 60);
    expect(!framestats_push(&stats, -0.5), "a negative frame is ignored");
    expect(framestats_count(&stats) == 0, "and not recorded");
    expect(!framestats_push(&stats, NAN), "a NaN frame is ignored");
    expect(framestats_count(&stats) == 0, "and still not recorded");
    expect(!framestats_push(&stats, INFINITY), "an infinite frame is ignored");
    expect(framestats_count(&stats) == 0, "and the window stays empty");
    framestats_push(&stats, 0.004);
    expect(framestats_count(&stats) == 1, "a real frame after a bad one counts");
    expect(nearly(framestats_average(&stats), 0.004), "and the mean is not poisoned");

    /* --- the ring keeps only its window --- */
    framestats_init(&stats, 60);
    for (int i = 0; i < BG_FRAMESTATS_WINDOW + 30; ++i) {
        framestats_push(&stats, 0.001);
    }
    expect(framestats_count(&stats) == BG_FRAMESTATS_WINDOW, "the window fills and stops");
    expect(nearly(framestats_average(&stats), 0.001), "an old window of one time stays one time");
    for (int i = 0; i < BG_FRAMESTATS_WINDOW; ++i) {
        framestats_push(&stats, 0.020);
    }
    expect(nearly(framestats_average(&stats), 0.020),
           "the oldest frames have been overwritten");
    expect(nearly(framestats_worst(&stats), 0.020), "and the peak follows them");
    expect(framestats_over(&stats) == BG_FRAMESTATS_WINDOW, "every kept frame is over 60 Hz");

    /* --- a hitch leaves the window once enough good frames follow --- */
    framestats_init(&stats, 60);
    framestats_push(&stats, 0.050);
    framestats_push(&stats, 0.005);
    expect(nearly(framestats_worst(&stats), 0.050), "the hitch is the peak while it is kept");
    for (int i = 0; i < BG_FRAMESTATS_WINDOW; ++i) {
        framestats_push(&stats, 0.005);
    }
    expect(nearly(framestats_worst(&stats), 0.005), "the hitch ages out of the window");
    expect(framestats_over(&stats) == 0, "and stops counting against the frame budget");

    /* --- the overlay text --- */
    char label[96];
    framestats_init(&stats, 60);
    expect(strcmp(framestats_label(&stats, label, sizeof(label)), "") == 0,
           "no frames means no text");
    framestats_push(&stats, 0.008);
    framestats_push(&stats, 0.020);
    const char *text = framestats_label(&stats, label, sizeof(label));
    expect(strlen(text) > 0, "frames produce a label");
    expect(strstr(text, "MS AVG") != NULL, "the label names the average");
    expect(strstr(text, "MS PEAK") != NULL, "the label names the peak");
    expect(strstr(text, "OVER") != NULL, "the label counts frames over budget");
    expect(strstr(text, "1 OVER") != NULL, "20 ms over a 60 Hz budget is one frame");
    expect(framestats_label(&stats, NULL, sizeof(label)) != NULL, "no buffer, safe text");
    expect(strcmp(framestats_label(&stats, label, 0), "") == 0, "a zero buffer is empty");
    expect(strcmp(framestats_label(NULL, label, sizeof(label)), "") == 0,
           "no stats, no text");
    expect(framestats_label(&stats, label, 8) == label, "a short buffer still returns it");
    expect(strlen(label) < 8, "and the text is truncated to fit");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
