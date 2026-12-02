/* Headless check: opening a world tries the realm it was last played in first,
 * then the others, and inside a realm the save itself before its backups,
 * newest first, so a world whose save is gone opens from a backup. */
#include "loadorder.h"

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

static int slot_bit(int slot) {
    return (int)(1u << slot);
}

static void fill_full_chain(unsigned *backups, int realms) {
    for (int realm = 0; realm < realms; ++realm) {
        backups[realm] = 0;
        for (int slot = 0; slot < BG_BACKUP_SLOTS; ++slot) {
            backups[realm] |= (unsigned)slot_bit(slot);
        }
    }
}

/* The realm a full plan visits in block `k`, after the listed one. */
static int block_realm(int k, int listed) {
    if (k == 0) {
        return listed;
    }
    return (k - 1) < listed ? k - 1 : k;
}

int main(void) {
    BgLoadCandidate plan[BG_LOADORDER_MAX];
    unsigned backups[BG_WORLD_REALMS];
    const int realms = BG_WORLD_REALMS;

    /* The plan grows with the realms the game has. */
    expect(BG_LOADORDER_PER_REALM == BG_BACKUP_SLOTS + 1,
           "a realm offers its save and every backup slot");
    expect(BG_LOADORDER_MAX == realms * BG_LOADORDER_PER_REALM,
           "the plan holds a full chain for every realm");

    /* No backups: the listed realm first, then the rest in their own order. */
    memset(backups, 0, sizeof(backups));
    int count = bg_loadorder_plan(1, realms, backups, plan, BG_LOADORDER_MAX);
    expect(count == realms, "one file per realm when there are no backups");
    expect(plan[0].realm == 1 && plan[0].backup == -1, "the listed realm comes first");
    expect(plan[1].realm == 0 && plan[1].backup == -1, "then the first other realm");
    expect(plan[realms - 1].realm == realms - 1 && plan[realms - 1].backup == -1,
           "then the last realm");
    expect(bg_loadorder_plan(realms - 1, realms, backups, plan, BG_LOADORDER_MAX) == realms &&
               plan[0].realm == realms - 1 && plan[1].realm == 0,
           "the rest keep their own order after a later listed realm");
    expect(bg_loadorder_plan(0, realms, backups, plan, BG_LOADORDER_MAX) == realms,
           "the first realm listed keeps the natural order");
    expect(plan[0].realm == 0 && plan[1].realm == 1 && plan[realms - 1].realm == realms - 1,
           "the natural order starts at the upperworld");

    /* A NULL mask is the same as no backups anywhere. */
    expect(bg_loadorder_plan(1, realms, NULL, plan, BG_LOADORDER_MAX) == realms &&
               plan[0].realm == 1 && plan[1].realm == 0 && plan[2].realm == 2,
           "a missing mask means no backups");

    /* Backups come after the save of their own realm, newest first. */
    memset(backups, 0, sizeof(backups));
    backups[1] = (unsigned)(slot_bit(0) | slot_bit(2));
    count = bg_loadorder_plan(1, realms, backups, plan, BG_LOADORDER_MAX);
    expect(count == 2 + realms, "the realm's save and two backups, then the other realms");
    expect(plan[0].realm == 1 && plan[0].backup == -1, "the listed save is still first");
    expect(plan[1].realm == 1 && plan[1].backup == 0, "the newest backup follows it");
    expect(plan[2].realm == 1 && plan[2].backup == 2, "then the older backup");
    expect(plan[3].realm == 0 && plan[3].backup == -1, "the next realm comes after them");

    /* A backup realm is tried before an untouched later realm, in its place. */
    memset(backups, 0, sizeof(backups));
    backups[0] = (unsigned)slot_bit(1);
    count = bg_loadorder_plan(1, realms, backups, plan, BG_LOADORDER_MAX);
    expect(count == 1 + realms, "only the backups that exist are offered");
    expect(plan[0].realm == 1 && plan[0].backup == -1, "the listed save is tried first");
    expect(plan[1].realm == 0 && plan[1].backup == -1, "the other realm's save comes next");
    expect(plan[2].realm == 0 && plan[2].backup == 1, "then that realm's backup");

    /* A backup-only listed realm: the missing save is offered, then the chain. */
    memset(backups, 0, sizeof(backups));
    backups[1] = (unsigned)slot_bit(2);
    count = bg_loadorder_plan(1, realms, backups, plan, BG_LOADORDER_MAX);
    expect(count == 1 + realms, "a backup-only realm still gets its save and one backup");
    expect(plan[0].realm == 1 && plan[0].backup == -1,
           "the missing save is offered first so the loader can try it");
    expect(plan[1].realm == 1 && plan[1].backup == 2, "the surviving backup comes next");

    /* A full chain in every realm fills the plan exactly. */
    fill_full_chain(backups, realms);
    const int listed = realms - 1;
    count = bg_loadorder_plan(listed, realms, backups, plan, BG_LOADORDER_MAX);
    expect(count == BG_LOADORDER_MAX, "every realm fills the plan");
    expect(count == realms * BG_LOADORDER_PER_REALM, "a save and a full chain per realm");
    expect(plan[0].realm == listed && plan[0].backup == -1,
           "the listed realm heads the full plan");
    expect(plan[1].backup == 0 && plan[BG_BACKUP_SLOTS].backup == BG_BACKUP_SLOTS - 1,
           "its backups are newest first");
    int blocks = 1;
    for (int k = 0; k < realms; ++k) {
        const int realm = block_realm(k, listed);
        const int at = k * BG_LOADORDER_PER_REALM;
        if (plan[at].realm != realm || plan[at].backup != -1) {
            blocks = 0;
        }
        for (int slot = 0; slot < BG_BACKUP_SLOTS; ++slot) {
            if (plan[at + 1 + slot].realm != realm || plan[at + 1 + slot].backup != slot) {
                blocks = 0;
            }
        }
    }
    expect(blocks, "each realm gets a block, save then its backups newest first");

    /* Every realm's save comes before that realm's backups, and no pair repeats. */
    int ordered = 1;
    int unique = 1;
    for (int i = 1; i < count; ++i) {
        const BgLoadCandidate *before = &plan[i - 1];
        const BgLoadCandidate *now = &plan[i];
        if (before->realm == now->realm) {
            if (now->backup < 0) {
                /* A save turns up after a backup of the same realm. */
                ordered = 0;
            } else if (before->backup >= 0 && before->backup >= now->backup) {
                /* The backups are not running newest to oldest. */
                ordered = 0;
            }
        }
        for (int j = 0; j < i; ++j) {
            if (plan[j].realm == now->realm && plan[j].backup == now->backup) {
                unique = 0;
            }
        }
    }
    expect(ordered, "a realm's save comes first and its backups run newest to oldest");
    expect(unique, "no file is offered twice");

    /* Room runs out rather than writing past the end. */
    count = bg_loadorder_plan(1, realms, backups, plan, 2);
    expect(count == 2, "the plan stops at the room it was given");
    expect(plan[0].realm == 1 && plan[0].backup == -1 && plan[1].realm == 1 &&
               plan[1].backup == 0,
           "the first candidates are the ones kept");
    count = bg_loadorder_plan(1, realms, backups, plan, 1);
    expect(count == 1 && plan[0].realm == 1 && plan[0].backup == -1,
           "one slot of room keeps only the listed save");

    /* Anything that cannot name a realm falls back to the natural order. */
    count = bg_loadorder_plan(realms + 4, realms, backups, plan, BG_LOADORDER_MAX);
    expect(count == BG_LOADORDER_MAX, "an out-of-range listed realm still plans every file");
    int natural = 1;
    for (int k = 0; k < realms; ++k) {
        if (plan[k * BG_LOADORDER_PER_REALM].realm != k ||
            plan[k * BG_LOADORDER_PER_REALM].backup != -1) {
            natural = 0;
        }
    }
    expect(natural, "an out-of-range listed realm plans the realms in their own order");
    count = bg_loadorder_plan(-1, realms, backups, plan, BG_LOADORDER_MAX);
    expect(count == BG_LOADORDER_MAX && plan[0].realm == 0,
           "a negative listed realm is the same");
    count = bg_loadorder_plan(99, 1, backups, plan, BG_LOADORDER_MAX);
    expect(count == 1 + BG_BACKUP_SLOTS && plan[0].realm == 0,
           "a single realm is planned in order");

    /* A bit for a slot the game does not keep is not a backup. */
    memset(backups, 0, sizeof(backups));
    backups[0] = (unsigned)slot_bit(BG_BACKUP_SLOTS);
    count = bg_loadorder_plan(0, realms, backups, plan, BG_LOADORDER_MAX);
    expect(count == realms, "a backup slot past the chain is ignored");

    /* Nothing to plan. */
    expect(bg_loadorder_plan(1, realms, backups, NULL, BG_LOADORDER_MAX) == 0,
           "a null plan writes nothing");
    expect(bg_loadorder_plan(1, realms, backups, plan, 0) == 0, "no room writes nothing");
    expect(bg_loadorder_plan(1, realms, backups, plan, -4) == 0, "negative room writes nothing");
    expect(bg_loadorder_plan(1, 0, backups, plan, BG_LOADORDER_MAX) == 0,
           "no realms writes nothing");
    expect(bg_loadorder_plan(1, -2, backups, plan, BG_LOADORDER_MAX) == 0,
           "a negative realm count writes nothing");

    /* Every candidate names a slot the loader can build. */
    fill_full_chain(backups, realms);
    count = bg_loadorder_plan(1, realms, backups, plan, BG_LOADORDER_MAX);
    int sane = 1;
    for (int i = 0; i < count; ++i) {
        if (plan[i].realm < 0 || plan[i].realm >= realms || plan[i].backup < -1 ||
            plan[i].backup >= BG_BACKUP_SLOTS) {
            sane = 0;
        }
    }
    expect(sane, "every candidate names a realm and a real file slot");

    if (failures == 0) {
        printf("loadorder: %d checks passed\n", checks);
    } else {
        printf("loadorder: %d of %d checks failed\n", failures, checks);
    }
    return failures == 0 ? 0 : 1;
}
