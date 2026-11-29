#ifndef BLOCKFORGE_C_CHUNKBUDGET_H
#define BLOCKFORGE_C_CHUNKBUDGET_H

#include <stdbool.h>

/* The main thread installs, lights and meshes whatever the chunk worker has
 * finished. Adopting every ready chunk in one frame turns a walking step into
 * a visible hitch, so the pump may spend only a slice of each frame on it and
 * leaves the rest for the next one.
 *
 * Everything here is pure arithmetic so a headless check can cover it. */

/* Chunks adopted in one frame at most, even when installing them is cheap. */
#define BG_CHUNKBUDGET_MAX_CHUNKS 6

/* The slice is a fraction of one frame: enough to keep up with walking, small
 * enough that the frame it lands in stays inside its budget. */
#define BG_CHUNKBUDGET_FRACTION 0.25

/* Shortest and longest slice in seconds. The floor makes progress on a slow
 * machine; the ceiling keeps a low frame cap from handing a whole frame to
 * chunk adoption. */
#define BG_CHUNKBUDGET_MIN_SECONDS 0.001
#define BG_CHUNKBUDGET_MAX_SECONDS 0.008

/* Seconds this frame the pump may spend, for a frame it is trying to hit at
 * `target_seconds`. Zero or negative means no known target and is treated as
 * 60 FPS. */
double bg_chunkbudget_limit(double target_seconds);

/* True when another chunk may be adopted: the first one is always allowed so
 * progress cannot stall, after that the elapsed time must still be under the
 * limit and the count under the per-frame cap. */
bool bg_chunkbudget_allow(double elapsed, double limit, int adopted);

#endif /* BLOCKFORGE_C_CHUNKBUDGET_H */
