#ifndef BLOCKFORGE_C_VOLUME_H
#define BLOCKFORGE_C_VOLUME_H

#include <stddef.h>

/* The sound level, as a setting the player can step: eleven stops from silent
 * to full, plus a mute that keeps the level for later. The mixer gain is
 * squared rather than linear, because half the slider should sound about half
 * as loud and not nearly as loud as the top. Nothing here touches the audio
 * device, so a headless check covers the whole scale. */

#define BG_VOLUME_STEPS 11 /* 0..10, ten percent a stop */
#define BG_VOLUME_MAX_STEP (BG_VOLUME_STEPS - 1)

int bg_volume_clamp(int step);

/* One step up or down, stopping at the ends instead of wrapping, so holding the
 * key does not jump from silence to full. */
int bg_volume_step(int step, int direction);

/* "OFF" at zero, otherwise "10%".."100%". Writes into out and returns it, or
 * NULL when there is nowhere to write. */
const char *bg_volume_label(int step, char *out, size_t size);

/* The mixer gain for a stop, 0..1: (step / 10)^2. */
float bg_volume_gain(int step);

/* The gain to hand the mixer: zero when muted, otherwise the stop's gain. */
float bg_volume_effective_gain(int step, int muted);

#endif /* BLOCKFORGE_C_VOLUME_H */
