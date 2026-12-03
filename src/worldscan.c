#include "worldscan.h"

#include "backup.h"

#include <string.h>

/* The largest slot id a name may carry. Anything bigger is a file the game
 * cannot have written, and refusing it keeps the arithmetic in an int. */
#define SCAN_ID_MAX 1000000L

/* scan_backup's answer for text that is not a backup suffix at all. */
#define SCAN_NOT_BACKUP (-2)

void bg_worldscan_init(BgWorldScan *scan) {
    if (!scan) {
        return;
    }
    scan->count = 0;
    memset(scan->entries, 0, sizeof(scan->entries));
}

/* Reads a decimal slot number starting at `text` and leaves `end` on the first
 * character after it. A leading zero is refused, because `slot_01.sav` would
 * otherwise be a second name for slot 1. */
static bool scan_number(const char *text, int *out, const char **end) {
    if (!text || *text < '1' || *text > '9') {
        return false;
    }
    long value = 0;
    const char *p = text;
    while (*p >= '0' && *p <= '9') {
        value = value * 10 + (*p - '0');
        if (value > SCAN_ID_MAX) {
            return false;
        }
        ++p;
    }
    if (out) {
        *out = (int)value;
    }
    if (end) {
        *end = p;
    }
    return true;
}

/* The suffix left after ".sav": empty for the save itself, `.bak` for slot 0 and
 * `.bak.N` for the later slots. Returns the backup slot, -1 for the save, or
 * SCAN_NOT_BACKUP for anything else. Only the slots the game keeps are
 * accepted, so a stray `slot_1.sav.bak.9` is not mistaken for a world file. */
static int scan_backup(const char *rest) {
    if (!rest) {
        return SCAN_NOT_BACKUP;
    }
    if (rest[0] == '\0') {
        return -1;
    }
    if (strcmp(rest, ".bak") == 0) {
        return 0;
    }
    if (strncmp(rest, ".bak.", 5) != 0) {
        return SCAN_NOT_BACKUP;
    }
    const char *digits = rest + 5;
    if (digits[0] < '1' || digits[0] > '9' || digits[1] != '\0') {
        return SCAN_NOT_BACKUP;
    }
    const int slot = digits[0] - '0';
    if (slot >= BG_BACKUP_SLOTS) {
        return SCAN_NOT_BACKUP;
    }
    return slot;
}

int bg_worldscan_name(const char *name, int *id, int *realm, int *backup) {
    if (!name || strncmp(name, "slot_", 5) != 0) {
        return 0;
    }
    int slot = 0;
    const char *rest = NULL;
    if (!scan_number(name + 5, &slot, &rest)) {
        return 0;
    }
    int which = 0;
    const char *after = NULL;
    if (strncmp(rest, ".sav", 4) == 0) {
        which = 0;
        after = rest + 4;
    } else if (strncmp(rest, "_under.sav", 10) == 0) {
        which = 1;
        after = rest + 10;
    } else if (strncmp(rest, "_cinder.sav", 11) == 0) {
        which = 2;
        after = rest + 11;
    } else {
        return 0;
    }
    const int backup_slot = scan_backup(after);
    if (backup_slot == SCAN_NOT_BACKUP) {
        return 0;
    }
    if (id) {
        *id = slot;
    }
    if (realm) {
        *realm = which;
    }
    if (backup) {
        *backup = backup_slot;
    }
    return 1;
}

int bg_worldscan_add(BgWorldScan *scan, int id, int realm, int backup, bool has_seed,
                     uint64_t seed, uint64_t played) {
    if (!scan || id < 1 || realm < 0 || realm >= BG_WORLDSCAN_REALMS || backup < -1 ||
        backup >= BG_BACKUP_SLOTS) {
        return -1;
    }
    for (int i = 0; i < scan->count; ++i) {
        BgWorldScanEntry *entry = &scan->entries[i];
        if (entry->id != id) {
            continue;
        }
        /* A file that did not give up a seed did not read, so it names the
         * world but does not promise anything can be opened from it. */
        if (has_seed && backup < 0) {
            entry->realms |= 1u << realm;
        } else if (has_seed) {
            entry->backups |= 1u << realm;
        }
        entry->live = entry->realms != 0u;
        if (has_seed) {
            entry->has_seed = true;
            entry->seed = seed;
        }
        if (played > entry->played) {
            entry->played = played;
        }
        return 0;
    }
    if (scan->count >= BG_WORLDSCAN_MAX) {
        return -1;
    }
    BgWorldScanEntry *entry = &scan->entries[scan->count++];
    entry->id = id;
    if (has_seed && backup < 0) {
        entry->realms = 1u << realm;
    } else if (has_seed) {
        entry->backups = 1u << realm;
    }
    entry->live = entry->realms != 0u;
    entry->has_seed = has_seed;
    entry->seed = has_seed ? seed : 0;
    entry->played = played;
    return 1;
}

void bg_worldscan_sort(BgWorldScan *scan) {
    if (!scan || scan->count < 2) {
        return;
    }
    for (int i = 1; i < scan->count; ++i) {
        const BgWorldScanEntry moving = scan->entries[i];
        int at = i;
        while (at > 0 && scan->entries[at - 1].id > moving.id) {
            scan->entries[at] = scan->entries[at - 1];
            --at;
        }
        scan->entries[at] = moving;
    }
}

int bg_worldscan_realm(const BgWorldScanEntry *entry) {
    if (!entry) {
        return 0;
    }
    for (int realm = 0; realm < BG_WORLDSCAN_REALMS; ++realm) {
        if (entry->realms & (1u << realm)) {
            return realm;
        }
    }
    /* Nothing live: reopen in the realm a backup survives for, so the restore
     * lands somewhere a save can actually be put back. */
    for (int realm = 0; realm < BG_WORLDSCAN_REALMS; ++realm) {
        if (entry->backups & (1u << realm)) {
            return realm;
        }
    }
    return 0;
}
