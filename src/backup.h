#ifndef BLOCKFORGE_C_BACKUP_H
#define BLOCKFORGE_C_BACKUP_H

#include <stddef.h>

/* Save backups rotate through a short chain of files beside the save, so a
 * damaged save can fall back a few generations instead of losing everything
 * the last write replaced. Slot 0 keeps the name older builds wrote
 * ("<save>.bak"); later slots append ".1", ".2".
 *
 * Planning is pure path and integer work, so the headless `backup` check pins
 * the naming and the moves without touching the filesystem. */

#define BG_BACKUP_SLOTS 3

/* A step's source may be the live save file itself. */
#define BG_BACKUP_LIVE (-1)
/* A remove step has nowhere to move to. */
#define BG_BACKUP_NONE (-1)

typedef enum {
    BG_BACKUP_REMOVE = 0, /* erase the file held by the slot */
    BG_BACKUP_MOVE = 1    /* rename the source slot onto the destination slot */
} BgBackupKind;

typedef struct {
    BgBackupKind kind;
    int from_slot; /* slot, or BG_BACKUP_LIVE for the save being replaced */
    int to_slot;   /* slot, or BG_BACKUP_NONE for a remove */
} BgBackupStep;

/* Writes the path of backup `slot` for the save at `save_path`. Returns 0 on
 * success, -1 for an unknown slot, a missing argument or a buffer too small. */
int bg_backup_path(const char *save_path, int slot, char *out, size_t size);

/* The steps that make room for a new save, given which slots exist (`present`
 * has bit `slot` set) and whether the live save does. At most `max_steps` are
 * written and the count is returned. Every destination is emptied by an earlier
 * step, so the caller can simply rename in order. */
int bg_backup_plan(int present, int save_present, BgBackupStep *steps, int max_steps);

/* The newest backup slot present, or -1 when there is none. */
int bg_backup_newest(int present);

#endif /* BLOCKFORGE_C_BACKUP_H */
