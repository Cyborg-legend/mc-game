#ifndef BLOCKFORGE_C_WORLDSCAN_H
#define BLOCKFORGE_C_WORLDSCAN_H

#include <stdbool.h>
#include <stdint.h>

/* Rebuilding the world list from the saves themselves. The index names the
 * worlds, so losing it (and its `.bak`) used to hide every world on disk even
 * though all the saves were still there. The save file names carry the slot id
 * and realm, so a scan of `worlds/` can list them again; the caller peeks each
 * save for its seed and play time and gives the recovered entry a name.
 *
 * The backups beside a save count too. A world whose main saves are all gone
 * but whose `<save>.sav.bak` chain survives is still a world: it is listed so
 * the player can press the restore key and put the newest backup back instead
 * of the world quietly disappearing. Only files that read count, because a
 * world list that promises a backup the loader cannot open is worse than one
 * that warns the world has nothing left.
 *
 * A file that will not read still names its world, so a corrupt save is listed
 * as unreadable rather than vanishing; it just does not mark a realm saved.
 *
 * This file only works on names, ids and bits: no filesystem, no GL. The
 * headless `worldscan` check covers all of it. */

#define BG_WORLDSCAN_MAX 64
#define BG_WORLDSCAN_REALMS 3

typedef struct BgWorldScanEntry {
    int id;
    uint32_t realms;  /* bit n set when realm n has a readable save */
    uint32_t backups; /* bit n set when realm n has a readable backup */
    bool live;        /* at least one realm still has a save that reads */
    bool has_seed;    /* a save of this world gave up its seed */
    uint64_t seed;
    uint64_t played; /* newest stamp seen among the realm saves */
} BgWorldScanEntry;

typedef struct BgWorldScan {
    BgWorldScanEntry entries[BG_WORLDSCAN_MAX];
    int count;
} BgWorldScan;

void bg_worldscan_init(BgWorldScan *scan);

/* 1 when `name` is one of this build's slot saves or a backup of one, filling
 * `id`, `realm` and `backup`; 0 for anything else. Accepted exactly:
 * `slot_<id>.sav`, `slot_<id>_under.sav` and `slot_<id>_cinder.sav`, each with
 * an optional backup suffix — `.bak` for slot 0, `.bak.1` and `.bak.2` for the
 * later slots, the same names `bg_backup_path` writes. `<id>` is decimal with no
 * sign and no leading zero, so a copied file cannot alias another slot.
 * `backup` receives -1 for the save itself and the slot number for a backup.
 * Any of the outputs may be NULL. */
int bg_worldscan_name(const char *name, int *id, int *realm, int *backup);

/* Records one save or backup of `id` in `realm`, with `backup` -1 for the save
 * itself or a backup slot. A repeated id merges into the entry already there:
 * realms and the realms with a backup add up, a real seed replaces an unknown
 * one and the newest stamp wins. Only a `has_seed` file marks its realm saved,
 * so an unreadable one names the world without counting. Returns 1 when the
 * entry is new, 0 when it merged, and -1
 * when it is not a world slot (id below 1, realm or backup slot out of range) or
 * the scan has no room left for a new id. */
int bg_worldscan_add(BgWorldScan *scan, int id, int realm, int backup, bool has_seed,
                     uint64_t seed, uint64_t played);

/* Puts the entries in slot order (id ascending), so a rebuilt list reads the
 * same way whatever order the directory came back in. */
void bg_worldscan_sort(BgWorldScan *scan);

/* The realm a recovered world reopens in: the lowest one that still has its
 * save, which is the Upperworld whenever it exists, and the lowest one with a
 * backup when no save is left. Never returns a realm the entry knows nothing
 * about. */
int bg_worldscan_realm(const BgWorldScanEntry *entry);

#endif /* BLOCKFORGE_C_WORLDSCAN_H */
