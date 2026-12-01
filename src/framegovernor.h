#ifndef BLOCKFORGE_C_FRAMEGOVERNOR_H
#define BLOCKFORGE_C_FRAMEGOVERNOR_H

#include <stdbool.h>

/* The chunk pumps spend a slice of every frame on adoption and remeshing. That
 * slice is a fixed share of the frame budget, which is right on the machine it
 * was tuned on and too generous on a slower one: a quarter of 16 ms can be most
 * of the work a frame has time for. The governor watches the frames that
 * actually happened and shrinks the slice while frames keep running over
 * budget, then creeps back up once the frame rate is comfortable again. It
 * never touches the frame budget itself, only how much of it the pumps may
 * spend. Everything is arithmetic over the frames the caller reports, so a
 * headless check covers it without a clock or a GPU. */

/* Frames between decisions: half a second at 60 Hz. Short enough to react to a
 * hitch, long enough that one odd frame does not change anything. */
#define BG_GOVERNOR_WINDOW 30

/* The slice never falls below this share of the fixed budget, so the pumps
 * still make progress on a machine that is struggling. */
#define BG_GOVERNOR_MIN_SCALE 0.125

/* Back to the fixed budget when there is room for it. */
#define BG_GOVERNOR_MAX_SCALE 1.0

/* Halve the slice on a bad window, then recover in smaller steps so the
 * governor does not oscillate between too much and too little work. */
#define BG_GOVERNOR_STEP_DOWN 0.5
#define BG_GOVERNOR_STEP_UP 1.25

/* A window is comfortable when no frame went over budget and the mean stayed
 * below this share of it. */
#define BG_GOVERNOR_COMFORT 0.8

/* More than this share of a window over budget halves the slice. */
#define BG_GOVERNOR_OVER_SHARE 0.1

typedef struct BgGovernor {
    double scale; /* share of the fixed slice, within the bounds above */
    int frames;   /* frames counted in the window being filled */
    int over;     /* how many of those ran over budget */
    double total; /* their frame times, for the mean */
} BgGovernor;

/* Back to full slice with an empty window, for startup and for a new world. */
void bg_governor_reset(BgGovernor *governor);

/* The share in force, never outside the bounds even for a zeroed governor. */
double bg_governor_scale(const BgGovernor *governor);

/* Records one finished frame against the budget it was aiming at. Returns true
 * on the frame a decision changed the scale, so the caller can log it. Nonsense
 * times are ignored, and a missing budget means 60 FPS. */
bool bg_governor_frame(BgGovernor *governor, double frame_seconds, double budget_seconds);

/* The slice this frame for a pump aiming at `target_seconds`: the fixed chunk
 * budget scaled by the governor. Zero or negative means 60 FPS, as there. */
double bg_governor_limit(const BgGovernor *governor, double target_seconds);

#endif /* BLOCKFORGE_C_FRAMEGOVERNOR_H */
