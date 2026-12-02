/* Headless check: the world list says whether a world opens from its save, only
 * from a backup, or not at all, so a fallback is never a surprise. */
#include "worldhealth.h"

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
    /* A readable save anywhere means the world is fine, whatever else is there. */
    expect(bg_world_health(1u, 0u) == BG_WORLD_HEALTH_SAVED, "one live save is a saved world");
    expect(bg_world_health(4u, 0u) == BG_WORLD_HEALTH_SAVED, "a later realm counts too");
    expect(bg_world_health(2u, 1u) == BG_WORLD_HEALTH_SAVED,
           "a live save wins over a backup in another realm");
    expect(bg_world_health(7u, 7u) == BG_WORLD_HEALTH_SAVED,
           "live saves everywhere beat backups everywhere");
    expect(bg_world_health(1u, 6u) == BG_WORLD_HEALTH_SAVED,
           "a live save wins even with two backup realms");

    /* Nothing live, but a backup: the world opens from an older generation. */
    expect(bg_world_health(0u, 1u) == BG_WORLD_HEALTH_BACKUP, "a backup alone is a backup world");
    expect(bg_world_health(0u, 6u) == BG_WORLD_HEALTH_BACKUP, "any backup realm counts");
    expect(bg_world_health(0u, 8u) == BG_WORLD_HEALTH_BACKUP,
           "a bit past the game's realms still counts as a backup");

    /* Nothing at all. */
    expect(bg_world_health(0u, 0u) == BG_WORLD_HEALTH_MISSING, "nothing readable is a missing world");

    /* The list's wording. */
    expect(strcmp(bg_world_health_label(BG_WORLD_HEALTH_SAVED), "") == 0,
           "a saved world shows no warning");
    expect(strcmp(bg_world_health_label(BG_WORLD_HEALTH_BACKUP), "BACKUP ONLY") == 0,
           "a backup world is labelled");
    expect(strcmp(bg_world_health_label(BG_WORLD_HEALTH_MISSING), "SAVES UNREADABLE") == 0,
           "a missing world is labelled");
    expect(bg_world_health_label((BgWorldHealth)99) != NULL, "an unknown health still has text");
    expect(strcmp(bg_world_health_label((BgWorldHealth)99), "") == 0,
           "an unknown health shows no warning");

    /* Every value the classifier can return has a label that fits a row. */
    int labelled = 1;
    for (int live = 0; live < 2; ++live) {
        for (int backup = 0; backup < 2; ++backup) {
            const BgWorldHealth health = bg_world_health((unsigned)live, (unsigned)backup);
            const char *label = bg_world_health_label(health);
            if (!label || strlen(label) > 20) {
                labelled = 0;
            }
            if (live && health != BG_WORLD_HEALTH_SAVED) {
                labelled = 0;
            }
            if (!live && backup && health != BG_WORLD_HEALTH_BACKUP) {
                labelled = 0;
            }
            if (!live && !backup && health != BG_WORLD_HEALTH_MISSING) {
                labelled = 0;
            }
        }
    }
    expect(labelled, "the classifier and its labels agree for every case");

    if (failures == 0) {
        printf("worldhealth: %d checks passed\n", checks);
    } else {
        printf("worldhealth: %d of %d checks failed\n", failures, checks);
    }
    return failures == 0 ? 0 : 1;
}
