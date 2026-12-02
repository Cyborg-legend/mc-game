#ifndef BLOCKFORGE_C_WORLDHEALTH_H
#define BLOCKFORGE_C_WORLDHEALTH_H

/* How a world's saves are doing, from the world list's point of view. A world
 * whose save is gone but whose backups survive still opens (from the newest
 * readable generation), so the list should say that rather than look normal and
 * surprise the player with older terrain. A world with nothing readable says so
 * too, instead of failing to open without a word.
 *
 * The masks are over realms, the same bits `worldscan` builds: it is only bit
 * counting, so the headless `worldhealth` check covers it. */

typedef enum {
    BG_WORLD_HEALTH_SAVED = 0, /* a realm's save is readable */
    BG_WORLD_HEALTH_BACKUP,    /* only backups are readable */
    BG_WORLD_HEALTH_MISSING    /* nothing readable for any realm */
} BgWorldHealth;

/* `live` has a bit set per realm whose save is readable, `backups` a bit per
 * realm with at least one readable backup. A readable save anywhere wins, even
 * when backups also exist; bits past the game's realms still count, so a caller
 * that grows the realm list does not need to change here. */
BgWorldHealth bg_world_health(unsigned live, unsigned backups);

/* The line the world list shows in place of the play time: "" when the world is
 * saved normally, "BACKUP ONLY" when it opens from a backup, and
 * "SAVES UNREADABLE" when nothing is left. */
const char *bg_world_health_label(BgWorldHealth health);

#endif /* BLOCKFORGE_C_WORLDHEALTH_H */
