/* Headless check: save backup rotation. Slot 0 must keep the name older builds
 * wrote, the plan must move every generation exactly one step older without two
 * steps writing the same file, the oldest must fall off the end, and the newest
 * save must land where a restore looks first. */
#include "backup.h"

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

static int path_is(int slot, const char *wanted) {
    char path[128];
    if (bg_backup_path("worlds/slot_1.sav", slot, path, sizeof(path)) != 0) {
        return 0;
    }
    return strcmp(path, wanted) == 0;
}

/* Applies a plan to a tiny model of the chain: index 0..2 are the slots and
 * index 3 is the live save, 0 meaning "absent". */
static void apply(int *chain, const BgBackupStep *steps, int count) {
    for (int i = 0; i < count; ++i) {
        const int from = steps[i].from_slot == BG_BACKUP_LIVE ? 3 : steps[i].from_slot;
        if (steps[i].kind == BG_BACKUP_REMOVE) {
            chain[from] = 0;
            continue;
        }
        chain[steps[i].to_slot] = chain[from];
        chain[from] = 0;
    }
}

int main(void) {
    /* --- names --- */
    expect(path_is(0, "worlds/slot_1.sav.bak"), "slot 0 keeps the old .bak name");
    expect(path_is(1, "worlds/slot_1.sav.bak.1"), "slot 1 gets one suffix");
    expect(path_is(2, "worlds/slot_1.sav.bak.2"), "slot 2 gets its own suffix");

    char path[128];
    expect(bg_backup_path("a.sav", -1, path, sizeof(path)) != 0, "a negative slot is refused");
    expect(bg_backup_path("a.sav", BG_BACKUP_SLOTS, path, sizeof(path)) != 0,
           "one past the last slot is refused");
    expect(bg_backup_path(NULL, 0, path, sizeof(path)) != 0, "no save path, no backup path");
    expect(bg_backup_path("a.sav", 0, NULL, 10) != 0, "no buffer, no path");
    expect(bg_backup_path("a.sav", 0, path, 0) != 0, "a zero buffer is refused");
    char tiny[4];
    expect(bg_backup_path("worlds/slot_1.sav", 0, tiny, sizeof(tiny)) != 0,
           "a buffer too small is refused");
    expect(tiny[0] == '\0', "a refused path leaves the buffer empty");
    char exact[11];
    expect(bg_backup_path("a.sav", 0, exact, sizeof(exact)) == 0, "an exact-size buffer fits");
    expect(strcmp(exact, "a.sav.bak") == 0, "and holds the whole name");

    /* --- the newest backup --- */
    expect(bg_backup_newest(0) == -1, "no backups means nothing to restore");
    expect(bg_backup_newest(0x1) == 0, "slot 0 is the newest");
    expect(bg_backup_newest(0x2) == 1, "slot 1 when slot 0 is gone");
    expect(bg_backup_newest(0x7) == 0, "a full chain restores the newest");
    expect(bg_backup_newest(0x4) == 2, "only the oldest left");

    /* --- the plan: first save, nothing to rotate --- */
    BgBackupStep steps[8];
    expect(bg_backup_plan(0, 0, steps, 8) == 0, "with no save and no backups there is no work");
    expect(bg_backup_plan(0, 1, steps, 8) == 1, "the first save has one step");
    expect(steps[0].kind == BG_BACKUP_MOVE, "the first save is moved");
    expect(steps[0].from_slot == BG_BACKUP_LIVE, "from the live save");
    expect(steps[0].to_slot == 0, "into slot 0");

    /* --- the plan: a full chain --- */
    expect(bg_backup_plan(0x7, 1, steps, 8) == 4, "a full chain takes four steps");
    expect(steps[0].kind == BG_BACKUP_REMOVE && steps[0].from_slot == 2,
           "the oldest generation is removed first");
    expect(steps[1].kind == BG_BACKUP_MOVE && steps[1].from_slot == 1 &&
               steps[1].to_slot == 2,
           "slot 1 moves down to slot 2");
    expect(steps[2].kind == BG_BACKUP_MOVE && steps[2].from_slot == 0 &&
               steps[2].to_slot == 1,
           "slot 0 moves down to slot 1");
    expect(steps[3].kind == BG_BACKUP_MOVE && steps[3].from_slot == BG_BACKUP_LIVE &&
               steps[3].to_slot == 0,
           "the save being replaced lands in slot 0");

    /* --- the plan: gaps in the chain --- */
    expect(bg_backup_plan(0x1, 1, steps, 8) == 2, "only slot 0 present needs two steps");
    expect(steps[0].from_slot == 0 && steps[0].to_slot == 1, "slot 0 still moves down");
    expect(steps[1].from_slot == BG_BACKUP_LIVE, "and the save lands in slot 0");
    expect(bg_backup_plan(0x2, 0, steps, 8) == 1, "no live save means no last move");
    expect(steps[0].from_slot == 1 && steps[0].to_slot == 2, "the survivor still slides down");
    expect(bg_backup_plan(0x4, 1, steps, 8) == 2, "only the oldest plus a save");
    expect(steps[0].kind == BG_BACKUP_REMOVE, "the oldest is still dropped");
    expect(steps[1].to_slot == 0, "and the save still lands in slot 0");
    expect(bg_backup_plan(0x6, 1, steps, 8) == 3, "slots 1 and 2 with a save take three steps");

    /* --- no two steps write the same file --- */
    for (int mask = 0; mask < (1 << BG_BACKUP_SLOTS); ++mask) {
        for (int live = 0; live <= 1; ++live) {
            const int count = bg_backup_plan(mask, live, steps, 8);
            int used = 0;
            int clash = 0;
            for (int i = 0; i < count; ++i) {
                if (steps[i].kind != BG_BACKUP_MOVE) {
                    continue;
                }
                const int bit = 1 << steps[i].to_slot;
                if (used & bit) {
                    clash = 1;
                }
                used |= bit;
            }
            expect(!clash, "no two moves share a destination");
        }
    }

    /* --- the plan, played out on a model of the chain --- */
    int chain[4] = { 8, 7, 6, 9 }; /* slot0, slot1, slot2, live */
    int mask = 0;
    for (int slot = 0; slot < BG_BACKUP_SLOTS; ++slot) {
        if (chain[slot]) {
            mask |= 1 << slot;
        }
    }
    const int count = bg_backup_plan(mask, 1, steps, 8);
    apply(chain, steps, count);
    chain[3] = 10; /* the new save is written where the live file was */
    expect(chain[0] == 9, "the replaced save is now the newest backup");
    expect(chain[1] == 8, "the previous backup is one generation older");
    expect(chain[2] == 7, "and the one before that is older still");
    expect(chain[3] == 10, "the new save is live");

    /* --- the plan honours the caller's step budget --- */
    expect(bg_backup_plan(0x7, 1, steps, 2) == 2, "a short budget truncates the plan");
    expect(steps[1].to_slot == 2, "and keeps the first steps in order");
    expect(bg_backup_plan(0x7, 1, steps, 0) == 0, "no room for steps, no plan");
    expect(bg_backup_plan(0x7, 1, NULL, 8) == 0, "no buffer, no plan");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
