#include "loadorder.h"

int bg_loadorder_plan(int listed, int realms, const unsigned *backups, BgLoadCandidate *out,
                      int max) {
    if (!out || max <= 0 || realms <= 0) {
        return 0;
    }
    int count = 0;
    /* The listed realm first, then the rest in their own order. The extra pass is
     * skipped when `listed` names no realm, which leaves every realm in order. */
    for (int pass = -1; pass < realms; ++pass) {
        const int realm = pass < 0 ? listed : pass;
        if (realm < 0 || realm >= realms) {
            continue;
        }
        if (pass >= 0 && realm == listed) {
            continue;
        }
        /* The save itself is always offered; a missing file costs one failed
         * open and lets the loader say so. */
        if (count < max) {
            out[count].realm = realm;
            out[count].backup = -1;
            ++count;
        }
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
