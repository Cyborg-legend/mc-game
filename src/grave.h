#ifndef BLOCKFORGE_C_GRAVE_H
#define BLOCKFORGE_C_GRAVE_H

#include <stdbool.h>

#include "bg.h"

/* The death rule: the pack stays in a grave where the player fell, so a bad
 * fight costs a walk back rather than the whole pack. A grave is a chest, which
 * the save already keeps with its contents, so the save format does not change.
 * Everything here is plain inventory and block arithmetic, so a headless check
 * can cover it without a world or a window. */

/* Moves every stack of `pack` into the first free slot of `slots`, wear and all.
 * Returns how many stacks moved; whatever the grave cannot hold stays in the
 * pack so the caller can spill it beside the grave. */
int bg_grave_fill(BgStack *pack, BgStack *slots, int slot_count);

/* Reads one block for the grave search. */
typedef BlockId (*BgGraveAt)(void *user, int x, int y, int z);

/* Where a grave goes: the first open air cell above the ground beneath the spot
 * where the player fell. A death mid-fall, in a tunnel or in water therefore
 * leaves a grave standing on the ground below the body instead of inside rock
 * or at the bottom of a lake. False when there is no solid ground and no open
 * cell below the height limit, or the spot is outside it. */
bool bg_grave_site(BgGraveAt at, void *user, int x, int y, int z, int min_y, int max_y,
                   int *out_x, int *out_y, int *out_z);

#endif /* BLOCKFORGE_C_GRAVE_H */
