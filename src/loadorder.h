#ifndef BLOCKFORGE_C_LOADORDER_H
#define BLOCKFORGE_C_LOADORDER_H

/* The order a world's files are tried in when it is opened. A world has one save
 * per realm and a chain of backups beside each, so opening it is a search: the
 * realm the player last stood in comes first, then the others, and inside a
 * realm the save itself comes before its backups, newest first. That way a world
 * whose main save is lost still opens from its best surviving copy instead of
 * failing, and the player can carry on playing rather than only restoring.
 *
 * Only the ordering is decided here; the caller says which backup files are
 * readable and does the loading. The headless `loadorder` check covers it. */

#include "backup.h"
#include "worldmeta.h"

/* The files one realm can offer: its save and a full backup chain. */
#define BG_LOADORDER_PER_REALM (BG_BACKUP_SLOTS + 1)

/* The most candidates a plan can hold, for every realm the game has. Adding a
 * realm grows the plan with it instead of leaving room behind. */
#define BG_LOADORDER_MAX (BG_LOADORDER_PER_REALM * BG_WORLD_REALMS)

typedef struct BgLoadCandidate {
    int realm;
    int backup; /* -1 for the save itself, else the backup slot to try */
} BgLoadCandidate;

/* Writes the files to try for a world last played in `listed`, and returns how
 * many were written (at most `max`). `backups[realm]` has bit n set when backup
 * slot n of that realm is readable; a NULL `backups` means no backups at all.
 * Every realm's save itself is listed first for its realm, because only the
 * loader can say whether the file is there and readable; backups that are not
 * on disk are left out. A `listed` realm out of range just means the realms are
 * tried in their own order. Returns 0 for a null plan, no room, or no realms. */
int bg_loadorder_plan(int listed, int realms, const unsigned *backups, BgLoadCandidate *out,
                      int max);

#endif /* BLOCKFORGE_C_LOADORDER_H */
