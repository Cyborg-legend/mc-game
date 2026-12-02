/* Headless check: the saves on disk still name every world, so a lost index can
 * be rebuilt from them. The names are read strictly, repeated slots merge, and
 * the list comes back in slot order whatever order the directory gave. */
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

    /* The three names a world writes. */
    expect(bg_worldscan_name("slot_1.sav", &id, &realm) == 1 && id == 1 && realm == 0,
           "the upperworld save is slot 1, realm 0");
    expect(bg_worldscan_name("slot_12_under.sav", &id, &realm) == 1 && id == 12 && realm == 1,
           "the underworld save carries its realm");
    expect(bg_worldscan_name("slot_7_cinder.sav", &id, &realm) == 1 && id == 7 && realm == 2,
           "the cinderhold save carries its realm");
    expect(bg_worldscan_name("slot_1000.sav", &id, NULL) == 1 && id == 1000,
           "a high slot still reads without the realm asked for");
    expect(bg_worldscan_name("slot_3.sav", NULL, &realm) == 1 && realm == 0,
           "the realm reads without the id asked for");

    /* The copies a save leaves behind are not worlds. */
    expect(bg_worldscan_name("slot_3.sav.tmp", NULL, NULL) == 0, "a temporary copy is ignored");
    expect(bg_worldscan_name("slot_3.sav.bak", NULL, NULL) == 0, "a backup copy is ignored");
    expect(bg_worldscan_name("slot_3.sav.bak.2", NULL, NULL) == 0, "an old backup is ignored");

    /* Anything the game cannot have written is refused. */
    expect(bg_worldscan_name("", NULL, NULL) == 0, "an empty name is refused");
    expect(bg_worldscan_name("slot_.sav", NULL, NULL) == 0, "a missing number is refused");
    expect(bg_worldscan_name("slot_0.sav", NULL, NULL) == 0, "slot zero is refused");
    expect(bg_worldscan_name("slot_01.sav", NULL, NULL) == 0, "a leading zero is refused");
    expect(bg_worldscan_name("slot_1.savx", NULL, NULL) == 0, "trailing junk is refused");
    expect(bg_worldscan_name("Slot_1.sav", NULL, NULL) == 0, "the prefix is case sensitive");
    expect(bg_worldscan_name("slot_1.SAV", NULL, NULL) == 0, "the suffix is case sensitive");
    expect(bg_worldscan_name("slot_1_sav", NULL, NULL) == 0, "a missing dot is refused");
    expect(bg_worldscan_name("slot_1_over.sav", NULL, NULL) == 0, "an unknown realm is refused");
    expect(bg_worldscan_name("slot_1.sav", NULL, NULL) == 1 &&
               bg_worldscan_name("myslot_1.sav", NULL, NULL) == 0,
           "a longer prefix is not a slot save");
    expect(bg_worldscan_name("slot_9999999.sav", NULL, NULL) == 0, "an absurd slot is refused");
    expect(bg_worldscan_name(NULL, NULL, NULL) == 0, "a null name is refused");

    /* A scan builds one entry per world, merging its realm saves. */
    BgWorldScan scan;
    bg_worldscan_init(&scan);
    expect(scan.count == 0, "a fresh scan is empty");

    expect(bg_worldscan_add(&scan, 4, 0, true, 1234, 100) == 1, "the first save is new");
    expect(scan.count == 1 && scan.entries[0].id == 4, "it keeps the slot id");
    expect(scan.entries[0].realms == 1u, "one realm is set");
    expect(scan.entries[0].has_seed && scan.entries[0].seed == 1234, "the seed is kept");
    expect(scan.entries[0].played == 100, "the play stamp is kept");

    expect(bg_worldscan_add(&scan, 4, 1, true, 1234, 250) == 0, "a second realm merges");
    expect(scan.count == 1, "merging does not add a world");
    expect(scan.entries[0].realms == 3u, "both realms are remembered");
    expect(scan.entries[0].played == 250, "the newest stamp wins");

    expect(bg_worldscan_add(&scan, 4, 1, false, 0, 90) == 0, "an older stamp still merges");
    expect(scan.entries[0].played == 250, "an older stamp does not replace it");
    expect(scan.entries[0].has_seed && scan.entries[0].seed == 1234,
           "a missing seed does not wipe the known one");

    expect(bg_worldscan_add(&scan, 2, 2, false, 0, 0) == 1, "a world with only a later realm is new");
    expect(scan.entries[1].has_seed == false, "a seed that was never seen stays unknown");
    expect(scan.entries[1].realms == 4u, "the later realm alone is set");
    expect(bg_worldscan_realm(&scan.entries[1]) == 2, "it reopens in the realm it has");

    expect(bg_worldscan_add(&scan, 2, 0, true, 77, 10) == 0, "the world gains an earlier realm");
    expect(bg_worldscan_realm(&scan.entries[1]) == 0, "it reopens in the lowest realm it has");
    expect(scan.entries[1].seed == 77, "a seed seen later fills in");

    /* Bad slots cannot be recovered into the list. */
    expect(bg_worldscan_add(&scan, 0, 0, false, 0, 0) == -1, "slot zero is rejected");
    expect(bg_worldscan_add(&scan, -3, 0, false, 0, 0) == -1, "a negative slot is rejected");
    expect(bg_worldscan_add(&scan, 5, 3, false, 0, 0) == -1, "a realm past the last is rejected");
    expect(bg_worldscan_add(&scan, 5, -1, false, 0, 0) == -1, "a negative realm is rejected");
    expect(scan.count == 2, "rejected saves add nothing");
    expect(bg_worldscan_add(&scan, 4, 0, false, 0, 0) == 0,
           "a rejected realm does not deny a merge of a real one");

    /* Slot order, not directory order. */
    bg_worldscan_init(&scan);
    expect(bg_worldscan_add(&scan, 9, 0, true, 1, 0) == 1, "slot 9 arrives");
    expect(bg_worldscan_add(&scan, 2, 0, true, 2, 0) == 1, "slot 2 arrives after it");
    expect(bg_worldscan_add(&scan, 5, 0, true, 3, 0) == 1, "slot 5 arrives between");
    bg_worldscan_sort(&scan);
    expect(scan.count == 3, "sorting keeps every world");
    expect(scan.entries[0].id == 2 && scan.entries[1].id == 5 && scan.entries[2].id == 9,
           "the scan is in slot order");
    expect(scan.entries[0].seed == 2 && scan.entries[2].seed == 1,
           "sorting carries each world's seed with it");
    bg_worldscan_sort(&scan);
    expect(scan.entries[0].id == 2 && scan.entries[2].id == 9, "sorting an ordered scan changes nothing");

    bg_worldscan_init(&scan);
    bg_worldscan_sort(&scan);
    expect(scan.count == 0, "sorting an empty scan is harmless");
    bg_worldscan_add(&scan, 3, 0, false, 0, 0);
    bg_worldscan_sort(&scan);
    expect(scan.count == 1 && scan.entries[0].id == 3, "sorting one world is harmless");

    /* Emptying a scan between rebuilds does not carry the old worlds over. */
    bg_worldscan_add(&scan, 8, 0, true, 5, 5);
    bg_worldscan_init(&scan);
    expect(scan.count == 0, "re-initialising forgets the old scan");

    /* A full scan keeps merging known ids but will not grow. */
    bg_worldscan_init(&scan);
    int accepted = 0;
    for (int i = 1; i <= BG_WORLDSCAN_MAX; ++i) {
        if (bg_worldscan_add(&scan, 100 + i, 0, true, (uint64_t)i, 0) == 1) {
            ++accepted;
        }
    }
    expect(accepted == BG_WORLDSCAN_MAX, "the scan fills to its limit");
    expect(bg_worldscan_add(&scan, 400, 0, false, 0, 0) == -1, "a new id is refused when full");
    expect(bg_worldscan_add(&scan, 101, 1, true, 9, 42) == 0, "a known id still merges when full");
    expect(scan.entries[0].realms == 3u && scan.entries[0].played == 42,
           "the merged save lands on the right world");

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
