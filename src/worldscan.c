#include "worldscan.h"

#include <string.h>

/* The largest slot id a name may carry. Anything bigger is a file the game
 * cannot have written, and refusing it keeps the arithmetic in an int. */
#define SCAN_ID_MAX 1000000L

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

int bg_worldscan_name(const char *name, int *id, int *realm) {
    if (!name || strncmp(name, "slot_", 5) != 0) {
        return 0;
    }
    int slot = 0;
    const char *rest = NULL;
    if (!scan_number(name + 5, &slot, &rest)) {
        return 0;
    }
    int which = 0;
    if (strcmp(rest, ".sav") == 0) {
        which = 0;
    } else if (strcmp(rest, "_under.sav") == 0) {
        which = 1;
    } else if (strcmp(rest, "_cinder.sav") == 0) {
        which = 2;
    } else {
        return 0;
    }
    if (id) {
        *id = slot;
    }
    if (realm) {
        *realm = which;
    }
    return 1;
}

int bg_worldscan_add(BgWorldScan *scan, int id, int realm, bool has_seed, uint64_t seed,
                     uint64_t played) {
    if (!scan || id < 1 || realm < 0 || realm >= BG_WORLDSCAN_REALMS) {
        return -1;
    }
    for (int i = 0; i < scan->count; ++i) {
        BgWorldScanEntry *entry = &scan->entries[i];
        if (entry->id != id) {
            continue;
        }
        entry->realms |= 1u << realm;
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
    /* The scan holds one entry per world already listed plus the ones it can
     * add, so a full scan refuses only ids it has not seen. */
    BgWorldScanEntry *entry = &scan->entries[scan->count++];
    entry->id = id;
    entry->realms = 1u << realm;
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
    return 0;
}
