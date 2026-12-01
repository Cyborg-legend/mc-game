#include "backup.h"

#include <stdio.h>

int bg_backup_path(const char *save_path, int slot, char *out, size_t size) {
    if (!save_path || !out || size == 0) {
        return -1;
    }
    if (slot < 0 || slot >= BG_BACKUP_SLOTS) {
        return -1;
    }
    const int written = slot == 0 ? snprintf(out, size, "%s.bak", save_path)
                                  : snprintf(out, size, "%s.bak.%d", save_path, slot);
    if (written < 0 || (size_t)written >= size) {
        out[0] = '\0';
        return -1;
    }
    return 0;
}

int bg_backup_plan(int present, int save_present, BgBackupStep *steps, int max_steps) {
    if (!steps || max_steps <= 0) {
        return 0;
    }
    int count = 0;
    const int oldest = BG_BACKUP_SLOTS - 1;

    /* The oldest generation falls off the end of the chain. */
    if ((present & (1 << oldest)) && count < max_steps) {
        steps[count].kind = BG_BACKUP_REMOVE;
        steps[count].from_slot = oldest;
        steps[count].to_slot = BG_BACKUP_NONE;
        ++count;
    }
    /* Then each surviving generation moves one step older, oldest first, so a
     * destination is always empty by the time its move happens. */
    for (int slot = oldest - 1; slot >= 0 && count < max_steps; --slot) {
        if (!(present & (1 << slot))) {
            continue;
        }
        steps[count].kind = BG_BACKUP_MOVE;
        steps[count].from_slot = slot;
        steps[count].to_slot = slot + 1;
        ++count;
    }
    if (save_present && count < max_steps) {
        steps[count].kind = BG_BACKUP_MOVE;
        steps[count].from_slot = BG_BACKUP_LIVE;
        steps[count].to_slot = 0;
        ++count;
    }
    return count;
}

int bg_backup_newest(int present) {
    for (int slot = 0; slot < BG_BACKUP_SLOTS; ++slot) {
        if (present & (1 << slot)) {
            return slot;
        }
    }
    return -1;
}
