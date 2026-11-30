#ifndef BLOCKFORGE_C_MOBPACING_H
#define BLOCKFORGE_C_MOBPACING_H

#include <stdbool.h>

/* A hunting mob moves in paces rather than gliding at one speed: it lunges for
 * a moment, then drops to a recovery walk before the next lunge. The chase has a
 * rhythm the player can read and time a swing against, and a hit lands the mob
 * back in a lunge instead of mid-breath.
 *
 * The pace lives in one float beside the mob: the magnitude is the seconds left
 * in the current part of the cycle and the sign is the part itself, positive
 * for a lunge and negative for the recovery. That keeps a whole chase in one
 * number, and the arithmetic is pure so a headless check covers it. */

#define BG_PACE_LUNGE_SECONDS 1.10f
#define BG_PACE_RECOVER_SECONDS 1.90f

/* How much of its ordinary speed a mob keeps in each part. */
#define BG_PACE_LUNGE_SPEED 1.0f
#define BG_PACE_RECOVER_SPEED 0.45f

bool bg_pace_lunging(float pace);

/* Speed multiplier for this pace: full speed while lunging, a recovery walk
 * while the mob catches its breath. */
float bg_pace_speed_factor(float pace);

/* Counts the pace down by dt, flipping parts and carrying the leftover time
 * when one runs out. Always returns a pace with a usable part left, so the
 * result is safe to store straight back on the mob. */
float bg_pace_tick(float pace, float dt);

/* A pace for a newly placed mob. `draw` in [0, 1) picks the part and how far
 * into it the mob already is, so neighbours are never in lockstep; an
 * out-of-range draw falls back to the middle of the cycle. */
float bg_pace_start(float draw);

#endif /* BLOCKFORGE_C_MOBPACING_H */
