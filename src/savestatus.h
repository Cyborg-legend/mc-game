#ifndef BLOCKFORGE_C_SAVESTATUS_H
#define BLOCKFORGE_C_SAVESTATUS_H

#include <stdbool.h>

/* How the last write of the active world went, and whether the player still
 * needs to hear about it.
 *
 * A disk can refuse a save (full, read-only, removed while the game runs) and
 * the game carries on, retrying on the next autosave, focus change or gate.
 * Reporting every attempt would bury the player in toasts, and reporting none
 * hides a world that is no longer being written. So each run of failures is
 * announced once, and a write that works again is mentioned once as well.
 *
 * It is only that latch, so the headless `savestatus` check covers it. */

typedef struct {
    /* True from the first failed write until one succeeds again. */
    bool failing;
} BgSaveStatus;

typedef enum {
    /* Nothing new: the attempt matched the state already reported. */
    BG_SAVE_NOTE_NONE = 0,
    /* The first failure since the last good save; tell the player now. */
    BG_SAVE_NOTE_FAILED,
    /* A save worked again after at least one failure. */
    BG_SAVE_NOTE_RECOVERED
} BgSaveNote;

/* Forgets the last attempt, so the next failure is announced again. Used when
 * a visit to a world starts: a fresh refusal is worth hearing about. */
void bg_savestatus_reset(BgSaveStatus *status);

/* Records one attempt and says what, if anything, it is new to tell. */
BgSaveNote bg_savestatus_record(BgSaveStatus *status, bool ok);

/* Whether the world on disk is behind what the player sees. */
bool bg_savestatus_failing(const BgSaveStatus *status);

#endif /* BLOCKFORGE_C_SAVESTATUS_H */
