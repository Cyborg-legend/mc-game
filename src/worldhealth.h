#ifndef BLOCKFORGE_C_WORLDHEALTH_H
#define BLOCKFORGE_C_WORLDHEALTH_H

/* How a world's saves are doing, as the world list puts it. A world whose save
 * is gone but whose backups survive still opens (from the newest readable
 * generation), so the list should say that rather than look normal and surprise
 * the player with older terrain. A world with nothing readable says so too,
 * instead of failing to open without a word.
 *
 * The masks are over realms, the same bits `worldscan` builds: it is only bit
 * counting, so the headless `worldhealth` check covers it. */

/* The row warning for a world whose save reads: none. */
#define BG_WORLD_HEALTH_OK ""

/* "" when a realm's save reads, "BACKUP ONLY" when only backups do, and
 * "SAVES UNREADABLE" when nothing does. `live` has a bit set per realm whose
 * save is readable, `backups` a bit per realm with at least one readable
 * backup. A readable save anywhere wins, even when backups also exist; bits
 * past the game's realms still count, so a caller that grows the realm list
 * does not need to change here. */
const char *bg_world_health_label(unsigned live, unsigned backups);

#endif /* BLOCKFORGE_C_WORLDHEALTH_H */
