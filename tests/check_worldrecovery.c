/* Headless check: a world whose save is lost but whose backup chain survives is
 * listed as BACKUP ONLY, opening it walks the load plan past the missing save to
 * the newest backup that reads, the opened generation goes back where the save
 * was, and the next scan reads the world as saved again. */
#include "backup.h"
#include "loadorder.h"
#include "worldhealth.h"
#include "worldscan.h"

#include <stdio.h>
#include <string.h>

static int checks = 0;
static int failures = 0;

static void expect(int ok, const char *what) {
    ++checks;
    if (!ok) {
        ++failures;
        printf("FAIL: %s\n", what);
    }
}

/* The files one world has on disk: whether each save reads, and backups that
 * were written at all, some of which are half-written and do not read. */
typedef struct Disk {
    int save_reads[BG_WORLDSCAN_REALMS];
    int backup_written[BG_WORLDSCAN_REALMS][BG_BACKUP_SLOTS];
    int backup_reads[BG_WORLDSCAN_REALMS][BG_BACKUP_SLOTS];
} Disk;

/* The save name the game writes for one realm, without the directory. */
static void realm_save_name(int id, int realm, char *out, size_t size) {
    static const char *suffix[BG_WORLDSCAN_REALMS] = { ".sav", "_under.sav", "_cinder.sav" };
    snprintf(out, size, "slot_%d%s", id, suffix[realm]);
}

/* Feeds one real file name through the scanner, the way the launch scan does
 * with a directory entry. */
static void disk_add(BgWorldScan *scan, const char *name, int reads, uint64_t stamp) {
    int id = 0;
    int realm = 0;
    int backup = -1;
    if (!bg_worldscan_name(name, &id, &realm, &backup)) {
        return;
    }
    bg_worldscan_add(scan, id, realm, backup, reads != 0, 4242, stamp);
}

/* The scan the launch recovery builds from this disk. */
static void disk_scan(const Disk *disk, int id, BgWorldScan *scan) {
    bg_worldscan_init(scan);
    for (int realm = 0; realm < BG_WORLDSCAN_REALMS; ++realm) {
        char save[64];
        realm_save_name(id, realm, save, sizeof(save));
        if (disk->save_reads[realm]) {
            disk_add(scan, save, 1, 100);
        }
        for (int slot = 0; slot < BG_BACKUP_SLOTS; ++slot) {
            if (!disk->backup_written[realm][slot]) {
                continue;
            }
            char path[96];
            if (bg_backup_path(save, slot, path, sizeof(path)) == 0) {
                disk_add(scan, path, disk->backup_reads[realm][slot], 50);
            }
        }
    }
}

static void disk_masks(const Disk *disk, unsigned *backups) {
    for (int realm = 0; realm < BG_WORLDSCAN_REALMS; ++realm) {
        backups[realm] = 0u;
        for (int slot = 0; slot < BG_BACKUP_SLOTS; ++slot) {
            if (disk->backup_reads[realm][slot]) {
                backups[realm] |= 1u << slot;
            }
        }
    }
}

/* The plan `load_game` walks, and the index of the first candidate that loads,
 * or -1 when nothing does. */
static int disk_plan(const Disk *disk, const BgWorldScanEntry *entry, BgLoadCandidate *plan,
                     int *count) {
    unsigned backups[BG_WORLDSCAN_REALMS];
    disk_masks(disk, backups);
    *count = bg_loadorder_plan(bg_worldscan_realm(entry), BG_WORLDSCAN_REALMS, backups, plan,
                               BG_LOADORDER_MAX);
    for (int i = 0; i < *count; ++i) {
        const int reads = plan[i].backup < 0
                              ? disk->save_reads[plan[i].realm]
                              : disk->backup_reads[plan[i].realm][plan[i].backup];
        if (reads) {
            return i;
        }
    }
    return -1;
}

int main(void) {
    BgWorldScan scan;
    BgLoadCandidate plan[BG_LOADORDER_MAX];
    int count = 0;

    /* A world whose only save is gone, with a half-written newest backup and a
     * readable older one beside it. */
    Disk disk;
    memset(&disk, 0, sizeof(disk));
    disk.backup_written[0][0] = 1;
    disk.backup_written[0][1] = 1;
    disk.backup_reads[0][1] = 1;

    disk_scan(&disk, 7, &scan);
    expect(scan.count == 1 && scan.entries[0].id == 7, "a backup still names the world");
    expect(scan.entries[0].live == false, "no save means the world is not live");
    expect(scan.entries[0].realms == 0u, "no realm has a readable save");
    expect(scan.entries[0].backups == 1u, "only the realm with a readable backup counts");
    expect(scan.entries[0].has_seed && scan.entries[0].seed == 4242,
           "the readable backup gave up the seed");
    expect(bg_worldscan_realm(&scan.entries[0]) == 0, "it reopens where its backup is");

    const char *label =
        bg_world_health_label(scan.entries[0].realms, scan.entries[0].backups);
    expect(strcmp(label, "BACKUP ONLY") == 0, "the list warns it opens from a backup");

    /* Opening walks past the missing save to the newest backup that reads. */
    int used = disk_plan(&disk, &scan.entries[0], plan, &count);
    expect(count == BG_WORLDSCAN_REALMS + 1, "the missing save and the readable backup, then realms");
    expect(plan[0].realm == 0 && plan[0].backup == -1, "the missing save is tried first");
    expect(plan[1].realm == 0 && plan[1].backup == 1, "the readable backup comes next");
    expect(used == 1, "the backup is the first generation that opens");
    int planned_unreadable = 0;
    for (int i = 0; i < count; ++i) {
        if (plan[i].backup == 0) {
            planned_unreadable = 1;
        }
    }
    expect(!planned_unreadable, "the half-written backup is never offered");

    /* load_game copies the opened generation back where the save was. */
    disk.save_reads[0] = 1;
    disk_scan(&disk, 7, &scan);
    expect(scan.count == 1 && scan.entries[0].live, "putting the save back makes the world live");
    expect(scan.entries[0].realms == 1u, "its realm is readable again");
    label = bg_world_health_label(scan.entries[0].realms, scan.entries[0].backups);
    expect(label[0] == '\0', "the row goes back to the play time");
    expect(disk_plan(&disk, &scan.entries[0], plan, &count) == 0, "the save opens first now");
    expect(plan[0].realm == 0 && plan[0].backup == -1, "and no backup is needed");

    /* Nothing readable at all: the world is still named, and warns instead of
     * failing silently. */
    memset(&disk, 0, sizeof(disk));
    disk.backup_written[1][0] = 1;
    disk_scan(&disk, 9, &scan);
    expect(scan.count == 1, "a corrupt backup still names its world");
    expect(scan.entries[0].realms == 0u && scan.entries[0].backups == 0u,
           "a corrupt backup saves no realm");
    label = bg_world_health_label(scan.entries[0].realms, scan.entries[0].backups);
    expect(strcmp(label, "SAVES UNREADABLE") == 0, "the list says nothing can be opened");
    expect(disk_plan(&disk, &scan.entries[0], plan, &count) == -1,
           "no readable generation means the open fails");

    /* A live save elsewhere still wins over a backup: the backup is not used. */
    memset(&disk, 0, sizeof(disk));
    disk.save_reads[0] = 1;
    disk.backup_written[2][0] = 1;
    disk.backup_reads[2][0] = 1;
    disk_scan(&disk, 12, &scan);
    expect(scan.entries[0].live && scan.entries[0].realms == 1u, "the world is live");
    label = bg_world_health_label(scan.entries[0].realms, scan.entries[0].backups);
    expect(label[0] == '\0', "a readable save shows no warning");
    expect(disk_plan(&disk, &scan.entries[0], plan, &count) == 0, "the live save opens first");
    expect(plan[0].realm == 0 && plan[0].backup == -1,
           "the realm with the save is enough, backup untouched");

    if (failures == 0) {
        printf("worldrecovery: %d checks passed\n", checks);
    } else {
        printf("worldrecovery: %d of %d checks failed\n", failures, checks);
    }
    return failures == 0 ? 0 : 1;
}
