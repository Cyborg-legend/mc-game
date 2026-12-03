/* Headless check: the saves on disk still name every world, so a lost index can
 * be rebuilt from them. The names are read strictly, a world whose save is gone
 * but whose backups remain still counts, repeated slots merge, and the list
 * comes back in slot order whatever order the directory gave. */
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

int main(void) {
    int id = 0;
    int realm = -1;
    int backup = -9;

    /* The three save names a world writes. */
    expect(bg_worldscan_name("slot_1.sav", &id, &realm, &backup) == 1 && id == 1 && realm == 0 &&
               backup == -1,
           "the upperworld save is slot 1, realm 0, not a backup");
    expect(bg_worldscan_name("slot_12_under.sav", &id, &realm, &backup) == 1 && id == 12 &&
               realm == 1 && backup == -1,
           "the underworld save carries its realm");
    expect(bg_worldscan_name("slot_7_cinder.sav", &id, &realm, &backup) == 1 && id == 7 &&
               realm == 2 && backup == -1,
           "the cinderhold save carries its realm");
    expect(bg_worldscan_name("slot_1000.sav", &id, NULL, NULL) == 1 && id == 1000,
           "a high slot still reads without the rest asked for");
    expect(bg_worldscan_name("slot_3.sav", NULL, &realm, NULL) == 1 && realm == 0,
           "the realm reads without the id asked for");
    expect(bg_worldscan_name("slot_3.sav", NULL, NULL, &backup) == 1 && backup == -1,
           "the backup slot reads without the id asked for");

    /* A world whose save is gone still exists while a backup is beside it. */
    expect(bg_worldscan_name("slot_3.sav.bak", &id, &realm, &backup) == 1 && id == 3 &&
               realm == 0 && backup == 0,
           "the newest backup of the upperworld save is found");
    expect(bg_worldscan_name("slot_3.sav.bak.1", &id, &realm, &backup) == 1 && id == 3 &&
               realm == 0 && backup == 1,
           "the second backup slot is found");
    expect(bg_worldscan_name("slot_3.sav.bak.2", &id, &realm, &backup) == 1 && id == 3 &&
               realm == 0 && backup == 2,
           "the oldest backup slot is found");
    expect(bg_worldscan_name("slot_9_under.sav.bak.2", &id, &realm, &backup) == 1 && id == 9 &&
               realm == 1 && backup == 2,
           "an underworld backup carries realm and slot");
    expect(bg_worldscan_name("slot_9_cinder.sav.bak", &id, &realm, &backup) == 1 && id == 9 &&
               realm == 2 && backup == 0,
           "a cinderhold backup carries realm and slot");
    expect(bg_worldscan_name("slot_4.sav.bak.2", NULL, NULL, NULL) == 1,
           "a backup reads with no outputs asked for");

    /* Backup names the game never writes are refused. */
    expect(bg_worldscan_name("slot_3.sav.bak.3", NULL, NULL, NULL) == 0,
           "a slot past the chain is refused");
    expect(bg_worldscan_name("slot_3.sav.bak.10", NULL, NULL, NULL) == 0,
           "a two-digit backup slot is refused");
    expect(bg_worldscan_name("slot_3.sav.bak.0", NULL, NULL, NULL) == 0,
           "backup slot zero is spelled .bak, not .bak.0");
    expect(bg_worldscan_name("slot_3.sav.bak.01", NULL, NULL, NULL) == 0,
           "a leading zero in the backup slot is refused");
    expect(bg_worldscan_name("slot_3.sav.bak.", NULL, NULL, NULL) == 0,
           "a dangling backup dot is refused");
    expect(bg_worldscan_name("slot_3.sav.bak.x", NULL, NULL, NULL) == 0,
           "a non-numeric backup slot is refused");
    expect(bg_worldscan_name("slot_3.sav.bak.1.tmp", NULL, NULL, NULL) == 0,
           "a half-written backup copy is refused");
    expect(bg_worldscan_name("slot_3.sav.bak.1.bak", NULL, NULL, NULL) == 0,
           "a backup of a backup is refused");

    /* The copies a save leaves behind are not worlds. */
    expect(bg_worldscan_name("slot_3.sav.tmp", NULL, NULL, NULL) == 0, "a temporary copy is ignored");
    expect(bg_worldscan_name("slot_3.sav.bak.1.tmp", NULL, NULL, NULL) == 0,
           "a temporary backup copy is ignored");

    /* Anything the game cannot have written is refused. */
    expect(bg_worldscan_name("", NULL, NULL, NULL) == 0, "an empty name is refused");
    expect(bg_worldscan_name("slot_.sav", NULL, NULL, NULL) == 0, "a missing number is refused");
    expect(bg_worldscan_name("slot_0.sav", NULL, NULL, NULL) == 0, "slot zero is refused");
    expect(bg_worldscan_name("slot_01.sav", NULL, NULL, NULL) == 0, "a leading zero is refused");
    expect(bg_worldscan_name("slot_1.savx", NULL, NULL, NULL) == 0, "trailing junk is refused");
    expect(bg_worldscan_name("Slot_1.sav", NULL, NULL, NULL) == 0, "the prefix is case sensitive");
    expect(bg_worldscan_name("slot_1.SAV", NULL, NULL, NULL) == 0, "the suffix is case sensitive");
    expect(bg_worldscan_name("slot_1.sav.BAK", NULL, NULL, NULL) == 0,
           "the backup suffix is case sensitive");
    expect(bg_worldscan_name("slot_1_sav", NULL, NULL, NULL) == 0, "a missing dot is refused");
    expect(bg_worldscan_name("slot_1_over.sav", NULL, NULL, NULL) == 0, "an unknown realm is refused");
    expect(bg_worldscan_name("slot_1.sav", NULL, NULL, NULL) == 1 &&
               bg_worldscan_name("myslot_1.sav", NULL, NULL, NULL) == 0,
           "a longer prefix is not a slot save");
    expect(bg_worldscan_name("slot_9999999.sav", NULL, NULL, NULL) == 0,
           "an absurd slot is refused");
    expect(bg_worldscan_name(NULL, NULL, NULL, NULL) == 0, "a null name is refused");

    /* A scan builds one entry per world, merging its realm saves. */
    BgWorldScan scan;
    bg_worldscan_init(&scan);
    expect(scan.count == 0, "a fresh scan is empty");

    expect(bg_worldscan_add(&scan, 4, 0, -1, true, 1234, 100) == 1, "the first save is new");
    expect(scan.count == 1 && scan.entries[0].id == 4, "it keeps the slot id");
    expect(scan.entries[0].realms == 1u, "one realm is set");
    expect(scan.entries[0].live, "a world with its save is live");
    expect(scan.entries[0].backups == 0u, "it has no backups yet");
    expect(scan.entries[0].has_seed && scan.entries[0].seed == 1234, "the seed is kept");
    expect(scan.entries[0].played == 100, "the play stamp is kept");

    expect(bg_worldscan_add(&scan, 4, 1, -1, true, 1234, 250) == 0, "a second realm merges");
    expect(scan.count == 1, "merging does not add a world");
    expect(scan.entries[0].realms == 3u, "both realms are remembered");
    expect(scan.entries[0].played == 250, "the newest stamp wins");

    expect(bg_worldscan_add(&scan, 4, 1, 0, true, 1234, 90) == 0, "a backup of it merges too");
    expect(scan.entries[0].backups == 2u, "the realm with a backup is remembered");
    expect(scan.entries[0].live, "a backup does not undo a live save");
    expect(scan.entries[0].played == 250, "an older stamp does not replace it");

    expect(bg_worldscan_add(&scan, 4, 1, 2, true, 1234, 300) == 0, "another backup slot merges");
    expect(scan.entries[0].backups == 2u, "the realm stays remembered once");
    expect(scan.entries[0].played == 300, "the newest stamp of any copy wins");

    expect(bg_worldscan_add(&scan, 4, 1, -1, false, 0, 90) == 0, "an unreadable save still merges");
    expect(scan.entries[0].has_seed && scan.entries[0].seed == 1234,
           "a missing seed does not wipe the known one");
    expect(scan.entries[0].realms == 3u, "an unreadable save does not add a realm");

    /* A world that only has a backup chain is still a world. */
    expect(bg_worldscan_add(&scan, 6, 0, 1, true, 4321, 50) == 1, "a backup-only world is new");
    expect(scan.entries[1].live == false, "it is not live");
    expect(scan.entries[1].realms == 0u, "it has no live save");
    expect(scan.entries[1].backups == 1u, "it has a backup");
    expect(scan.entries[1].has_seed && scan.entries[1].seed == 4321, "a backup gives up the seed");
    expect(bg_worldscan_realm(&scan.entries[1]) == 0, "it reopens in the realm of its backup");

    expect(bg_worldscan_add(&scan, 6, 0, 2, true, 4321, 20) == 0, "a second backup slot merges");
    expect(scan.entries[1].live == false, "the old backup does not make it live");
    expect(scan.entries[1].backups == 1u, "the realm stays remembered once");
    expect(scan.entries[1].played == 50, "an older backup stamp does not replace it");

    expect(bg_worldscan_add(&scan, 6, 0, -1, true, 4321, 60) == 0, "the lost save comes back");
    expect(scan.entries[1].live, "restoring the save makes the world live");
    expect(scan.entries[1].realms == 1u, "its realm is live again");
    expect(scan.entries[1].backups == 1u, "the backups are still remembered");
    expect(scan.entries[1].played == 60, "the newest stamp wins");

    expect(bg_worldscan_add(&scan, 2, 2, -1, true, 0, 0) == 1,
           "a world with only a later realm is new");
    expect(scan.entries[2].has_seed && scan.entries[2].seed == 0, "a zero seed still came from a file");
    expect(scan.entries[2].realms == 4u, "the later realm alone is set");
    expect(bg_worldscan_realm(&scan.entries[2]) == 2, "it reopens in the realm it has");

    expect(bg_worldscan_add(&scan, 2, 0, -1, true, 77, 10) == 0, "the world gains an earlier realm");
    expect(bg_worldscan_realm(&scan.entries[2]) == 0, "it reopens in the lowest realm it has");
    expect(scan.entries[2].seed == 77, "a seed seen later fills in");

    /* A realm with only a backup is still a better place to reopen than none. */
    expect(bg_worldscan_add(&scan, 11, 1, -1, true, 5, 0) == 1, "a live save in the underworld");
    expect(bg_worldscan_add(&scan, 11, 2, 0, true, 5, 0) == 0, "a cinderhold backup of it");
    expect(bg_worldscan_realm(&scan.entries[3]) == 1, "the live realm wins over a backup realm");

    /* Bad slots cannot be recovered into the list. */
    expect(bg_worldscan_add(&scan, 0, 0, -1, false, 0, 0) == -1, "slot zero is rejected");
    expect(bg_worldscan_add(&scan, -3, 0, -1, false, 0, 0) == -1, "a negative slot is rejected");
    expect(bg_worldscan_add(&scan, 5, 3, -1, false, 0, 0) == -1,
           "a realm past the last is rejected");
    expect(bg_worldscan_add(&scan, 5, -1, -1, false, 0, 0) == -1,
           "a negative realm is rejected");
    expect(bg_worldscan_add(&scan, 5, 0, 3, false, 0, 0) == -1,
           "a backup slot past the chain is rejected");
    expect(bg_worldscan_add(&scan, 5, 0, -2, false, 0, 0) == -1,
           "a backup slot below the save is rejected");
    expect(scan.count == 4, "rejected saves add nothing");
    expect(bg_worldscan_add(&scan, 4, 0, -1, false, 0, 0) == 0,
           "a rejected realm does not deny a merge of a real one");

    /* A file that will not read still names its world, so it is listed as
     * unreadable instead of disappearing, but it saves no realm. */
    expect(bg_worldscan_add(&scan, 16, 1, -1, false, 0, 0) == 1,
           "a corrupt save still names its world");
    expect(scan.entries[4].realms == 0u && scan.entries[4].live == false,
           "a corrupt save leaves no readable realm behind");
    expect(bg_worldscan_add(&scan, 16, 1, 0, true, 8, 5) == 0, "its backup still merges");
    expect(scan.entries[4].backups == 2u && scan.entries[4].seed == 8,
           "a readable backup is what the world has left");

    /* Slot order, not directory order. */
    bg_worldscan_init(&scan);
    expect(bg_worldscan_add(&scan, 9, 0, -1, true, 1, 0) == 1, "slot 9 arrives");
    expect(bg_worldscan_add(&scan, 2, 0, 1, true, 2, 0) == 1, "slot 2 arrives after it, backup only");
    expect(bg_worldscan_add(&scan, 5, 0, -1, true, 3, 0) == 1, "slot 5 arrives between");
    bg_worldscan_sort(&scan);
    expect(scan.count == 3, "sorting keeps every world");
    expect(scan.entries[0].id == 2 && scan.entries[1].id == 5 && scan.entries[2].id == 9,
           "the scan is in slot order");
    expect(scan.entries[0].seed == 2 && scan.entries[2].seed == 1,
           "sorting carries each world's seed with it");
    expect(scan.entries[0].live == false && scan.entries[2].live,
           "sorting carries whether each world is live");
    bg_worldscan_sort(&scan);
    expect(scan.entries[0].id == 2 && scan.entries[2].id == 9,
           "sorting an ordered scan changes nothing");

    bg_worldscan_init(&scan);
    bg_worldscan_sort(&scan);
    expect(scan.count == 0, "sorting an empty scan is harmless");
    bg_worldscan_add(&scan, 3, 0, -1, false, 0, 0);
    bg_worldscan_sort(&scan);
    expect(scan.count == 1 && scan.entries[0].id == 3, "sorting one world is harmless");

    /* Emptying a scan between rebuilds does not carry the old worlds over. */
    bg_worldscan_add(&scan, 8, 0, -1, true, 5, 5);
    bg_worldscan_init(&scan);
    expect(scan.count == 0, "re-initialising forgets the old scan");

    /* A full scan keeps merging known ids but will not grow. */
    bg_worldscan_init(&scan);
    int accepted = 0;
    for (int i = 1; i <= BG_WORLDSCAN_MAX; ++i) {
        if (bg_worldscan_add(&scan, 100 + i, 0, -1, true, (uint64_t)i, 0) == 1) {
            ++accepted;
        }
    }
    expect(accepted == BG_WORLDSCAN_MAX, "the scan fills to its limit");
    expect(bg_worldscan_add(&scan, 400, 0, -1, false, 0, 0) == -1,
           "a new id is refused when full");
    expect(bg_worldscan_add(&scan, 101, 1, 0, true, 9, 42) == 0,
           "a known id still merges when full");
    expect(scan.entries[0].realms == 1u && scan.entries[0].backups == 2u &&
               scan.entries[0].played == 42,
           "the merged backup lands on the right world");
    expect(scan.entries[0].live, "a backup merge leaves the live realm alone");

    expect(bg_worldscan_realm(NULL) == 0, "a missing entry reopens in the upperworld");
    BgWorldScanEntry none;
    memset(&none, 0, sizeof(none));
    expect(bg_worldscan_realm(&none) == 0, "an entry with no realm reopens in the upperworld");

    if (failures == 0) {
        printf("worldscan: %d checks passed\n", checks);
    } else {
        printf("worldscan: %d of %d checks failed\n", failures, checks);
    }
    return failures == 0 ? 0 : 1;
}
