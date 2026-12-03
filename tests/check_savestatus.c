/* Headless check: a world whose saves stop being written says so once, and says
 * when they work again, instead of failing silently (or nagging every try). */
#include "savestatus.h"

#include <stdio.h>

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
    BgSaveStatus status;

    /* A world that saves normally has nothing to say about it. */
    bg_savestatus_reset(&status);
    expect(bg_savestatus_record(&status, true) == BG_SAVE_NOTE_NONE,
           "a good save is silent");
    expect(bg_savestatus_record(&status, true) == BG_SAVE_NOTE_NONE,
           "repeated good saves stay silent");
    expect(!bg_savestatus_failing(&status), "a saved world is not behind");

    /* The first refused write is the one worth a toast. */
    expect(bg_savestatus_record(&status, false) == BG_SAVE_NOTE_FAILED,
           "the first failure is announced");
    expect(bg_savestatus_failing(&status), "a refused save leaves the world behind");
    expect(bg_savestatus_record(&status, false) == BG_SAVE_NOTE_NONE,
           "a second failure is not repeated");
    expect(bg_savestatus_record(&status, false) == BG_SAVE_NOTE_NONE,
           "autosaves keep retrying without nagging");
    expect(bg_savestatus_failing(&status), "the world stays behind through retries");

    /* Getting back on disk is worth one line too. */
    expect(bg_savestatus_record(&status, true) == BG_SAVE_NOTE_RECOVERED,
           "recovering is announced once");
    expect(!bg_savestatus_failing(&status), "a written save catches the world up");
    expect(bg_savestatus_record(&status, true) == BG_SAVE_NOTE_NONE,
           "staying recovered is silent");

    /* A fresh visit starts the story over: the same broken disk should be
     * reported again rather than remembered from the last visit. */
    expect(bg_savestatus_record(&status, false) == BG_SAVE_NOTE_FAILED,
           "a new outage is announced");
    bg_savestatus_reset(&status);
    expect(!bg_savestatus_failing(&status), "a reset forgets the outage");
    expect(bg_savestatus_record(&status, false) == BG_SAVE_NOTE_FAILED,
           "the first failure after a reset is announced");

    /* Resetting while the disk is fine cannot invent a recovery. */
    bg_savestatus_reset(&status);
    expect(bg_savestatus_record(&status, true) == BG_SAVE_NOTE_NONE,
           "a reset on a healthy world is silent");

    /* Every run of failures gives exactly one warning and one recovery, however
     * long the run and however many autosaves land inside it. */
    static const int attempts[] = { 1, 1, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0, 0, 1 };
    const int count = (int)(sizeof(attempts) / sizeof(attempts[0]));
    bg_savestatus_reset(&status);
    int warnings = 0;
    int recoveries = 0;
    int unmatched_warning = 0;
    for (int i = 0; i < count; ++i) {
        const bool ok = attempts[i] != 0;
        const BgSaveNote note = bg_savestatus_record(&status, ok);
        const bool was_failing = bg_savestatus_failing(&status);
        if (note == BG_SAVE_NOTE_FAILED) {
            ++warnings;
            if (ok || !was_failing) {
                ++unmatched_warning; /* a warning must follow a real failure */
            }
        } else if (note == BG_SAVE_NOTE_RECOVERED) {
            ++recoveries;
            if (!ok || was_failing) {
                ++unmatched_warning; /* a recovery must follow a real success */
            }
        }
    }
    expect(unmatched_warning == 0, "every note matches the write that caused it");
    expect(warnings == 3, "one good save between refusals starts a new warning");
    expect(recoveries == 3, "each run that ends in a good save recovers");
    expect(!bg_savestatus_failing(&status), "the last attempt worked, so the world is caught up");

    /* Ten thousand attempts keep the latch from drifting. */
    bg_savestatus_reset(&status);
    int reported = 0;
    int expected_reports = 0;
    int was_ok = 1;
    for (int i = 0; i < 10000; ++i) {
        const bool ok = (i / 7) % 3 != 1;
        if (bg_savestatus_record(&status, ok) != BG_SAVE_NOTE_NONE) {
            ++reported;
        }
        if (ok != was_ok) {
            if (!ok || was_ok == 0) {
                ++expected_reports;
            }
            was_ok = ok;
        }
    }
    expect(reported == expected_reports, "a long run reports each change exactly once");

    if (failures == 0) {
        printf("savestatus: %d checks passed\n", checks);
    } else {
        printf("savestatus: %d of %d checks failed\n", failures, checks);
    }
    return failures == 0 ? 0 : 1;
}
