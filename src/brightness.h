#ifndef BLOCKFORGE_C_BRIGHTNESS_H
#define BLOCKFORGE_C_BRIGHTNESS_H

#include <stddef.h>

/* The world's light comes from the block shader, so brightness here is a
 * multiplier on the colours the renderer hands it: sky, fog and ambient light.
 * Eleven stops run from half to one and a half, neutral in the middle, and the
 * scale is clamped so a damaged settings file can neither black the world out
 * nor blow it white.
 *
 * Pure floats, so the headless `brightness` check covers the whole scale. */

#define BG_BRIGHTNESS_STEPS 11
#define BG_BRIGHTNESS_DEFAULT 5
#define BG_BRIGHTNESS_MIN 0.50f
#define BG_BRIGHTNESS_MAX 1.50f

/* A step inside 0..BG_BRIGHTNESS_STEPS-1; nonsense becomes one end or the
 * other rather than wrapping. */
int bg_brightness_clamp(int step);

/* One step up or down, stopping at the ends. */
int bg_brightness_step(int step, int change);

/* The multiplier for a step: 0.5 at the first, 1.0 at the default, 1.5 at the
 * last. */
float bg_brightness_scale(int step);

/* Multiplies an rgb triple in place and clamps each channel to 0..1. A zero,
 * negative or NaN scale is treated as neutral, so it can never black the
 * world out. */
void bg_brightness_apply(float rgb[3], float scale);

/* "50%" .. "150%", for the settings value column. */
const char *bg_brightness_label(int step, char *out, size_t size);

#endif /* BLOCKFORGE_C_BRIGHTNESS_H */
