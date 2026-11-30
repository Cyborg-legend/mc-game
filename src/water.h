#ifndef BLOCKFORGE_C_WATER_H
#define BLOCKFORGE_C_WATER_H

#include "bg.h"

/* Water has depth. A puddle you stand in is waded through: your feet stay on
 * the bed, you move slower and you can jump out. Water three blocks or more
 * thick is deep water: you swim, sink slowly and can drown. The measurement is
 * plain block arithmetic so a headless check can cover it. */

/* Blocks of water in the column that still counts as wading. */
#define BG_WATER_SWIM_DEPTH 3

/* Reads one block for the column measurement. */
typedef BlockId (*BgWaterAt)(void *user, int x, int y, int z);

/* Blocks of water in the column through (x, y, z), counted up to the surface
 * and down to the bed, so a body floating on deep water still measures the
 * whole column. 0 when that cell is not water; never more than max_depth. */
int bg_water_column(BgWaterAt at, void *user, int x, int y, int z, int max_depth);

typedef enum {
    BG_WATER_DRY = 0,
    BG_WATER_WADE,
    BG_WATER_SWIM
} BgWaterKind;

BgWaterKind bg_water_kind(int depth);

/* Walking speed in that water, as a multiple of the speed on dry ground. */
float bg_water_speed_factor(BgWaterKind kind);

#endif /* BLOCKFORGE_C_WATER_H */
