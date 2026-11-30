#include "grave.h"

int bg_grave_fill(BgStack *pack, BgStack *slots, int slot_count) {
    if (!pack || !slots || slot_count <= 0) {
        return 0;
    }
    int moved = 0;
    for (int i = 0; i < INVENTORY_SLOTS; ++i) {
        if (pack[i].count == 0) {
            continue;
        }
        int free_slot = -1;
        for (int j = 0; j < slot_count; ++j) {
            if (slots[j].count == 0) {
                free_slot = j;
                break;
            }
        }
        if (free_slot < 0) {
            /* The grave is full: the rest stays in the pack, never lost. */
            break;
        }
        slots[free_slot] = pack[i];
        pack[i].item = BG_AIR;
        pack[i].count = 0;
        pack[i].damage = 0;
        ++moved;
    }
    return moved;
}

bool bg_grave_site(BgGraveAt at, void *user, int x, int y, int z, int min_y, int max_y,
                   int *out_x, int *out_y, int *out_z) {
    if (!at || !out_x || !out_y || !out_z || min_y > max_y) {
        return false;
    }
    if (y < min_y || y > max_y) {
        return false;
    }

    /* The ground under the body, searched from the death cell down. A body that
     * died inside a block finds that block first, which still puts the grave
     * above the rock it is stuck in. */
    int floor = -1;
    for (int ey = y; ey >= min_y - 1; --ey) {
        if (block_collidable(at(user, x, ey, z))) {
            floor = ey;
            break;
        }
    }
    if (floor < 0) {
        return false;
    }

    /* Then the first open cell above that ground, so a grave in a lake stands
     * on the surface rather than on the lakebed. */
    for (int ey = floor + 1; ey <= max_y; ++ey) {
        if (at(user, x, ey, z) == BG_AIR) {
            *out_x = x;
            *out_y = ey;
            *out_z = z;
            return true;
        }
    }
    return false;
}
