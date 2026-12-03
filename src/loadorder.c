#include "loadorder.h"

int bg_loadorder_plan(int listed, int realms, const unsigned *backups, BgLoadCandidate *out,
                      int max) {
    if (!out || max <= 0 || realms <= 0) {
        return 0;
    }
    /* The listed realm first, then the rest in their own order; a `listed` that
     * names no realm leaves the natural order intact. */
    const int first = (listed >= 0 && listed < realms) ? listed : 0;
    int count = 0;
    for (int k = 0; k < realms && count < max; ++k) {
        const int realm = k == 0 ? first : (k <= first ? k - 1 : k);
        /* The save itself is always offered; a missing file costs one failed
         * open and lets the loader say so. */
        out[count].realm = realm;
        out[count].backup = -1;
        ++count;
        for (int slot = 0; slot < BG_BACKUP_SLOTS && count < max; ++slot) {
            if (!backups || !(backups[realm] & (1u << slot))) {
                continue;
            }
            out[count].realm = realm;
            out[count].backup = slot;
            ++count;
        }
    }
    return count;
}
