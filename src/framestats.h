#ifndef BLOCKFORGE_C_FRAMESTATS_H
#define BLOCKFORGE_C_FRAMESTATS_H

#include <stdbool.h>
#include <stddef.h>

/* How long a frame is taking against the frame budget. An average hides a
 * hitch, so the debug overlay also shows the worst recent frame and how many
 * of the last samples ran over budget. Everything is plain arithmetic over a
 * ring of samples, so a headless check covers it without a clock or a GPU. */

#define BG_FRAMESTATS_WINDOW 120 /* two seconds of frames at 60 Hz */
#define BG_FRAMESTATS_DEFAULT_HZ 60
#define BG_FRAMESTATS_MAX_HZ 10000

typedef struct BgFrameStats {
    double samples[BG_FRAMESTATS_WINDOW]; /* seconds per frame, oldest overwritten */
    int count;                            /* samples held, up to the window */
    int next;                             /* where the next sample goes */
    int budget_hz;                        /* 0 means BG_FRAMESTATS_DEFAULT_HZ */
} BgFrameStats;

void framestats_init(BgFrameStats *stats, int budget_hz);

/* Retargets the budget without throwing the samples away, for a VSync or
 * frame-cap change made in Settings. Zero or negative means the default. */
void framestats_set_budget(BgFrameStats *stats, int budget_hz);

/* The rate a frame is measured against; never zero, so it can divide. */
int framestats_budget_hz(const BgFrameStats *stats);

/* That rate as milliseconds per frame, or 0 for no statistics at all. */
double framestats_budget_ms(const BgFrameStats *stats);

/* Records one frame's time. Negative and NaN times are ignored. Returns true
 * when the frame went over budget. */
bool framestats_push(BgFrameStats *stats, double seconds);

/* How many samples the window holds. */
int framestats_count(const BgFrameStats *stats);

/* Mean and worst frame time in the window, 0 when it is empty. */
double framestats_average(const BgFrameStats *stats);
double framestats_worst(const BgFrameStats *stats);

/* Frames in the window that ran over budget. */
int framestats_over(const BgFrameStats *stats);

/* "8.3 MS AVG  14.2 MS PEAK  3 OVER", or "" before the first frame. */
const char *framestats_label(const BgFrameStats *stats, char *out, size_t size);

#endif /* BLOCKFORGE_C_FRAMESTATS_H */
