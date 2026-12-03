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

static int label_is(unsigned live, unsigned backups, const char *wanted) {
    return strcmp(bg_world_health_label(live, backups), wanted) == 0;
}

int main(void) {
    /* A readable save anywhere means the world is fine, whatever else is there. */
    expect(label_is(1u, 0u, BG_WORLD_HEALTH_OK), "one live save is a saved world");
    expect(label_is(4u, 0u, ""), "a later realm counts too");
    expect(label_is(2u, 1u, ""), "a live save wins over a backup in another realm");
    expect(label_is(7u, 7u, ""), "live saves everywhere beat backups everywhere");
    expect(label_is(1u, 6u, ""), "a live save wins even with two backup realms");

    /* Nothing live, but a backup: the world opens from an older generation. */
    expect(label_is(0u, 1u, "BACKUP ONLY"), "a backup alone is a backup world");
    expect(label_is(0u, 6u, "BACKUP ONLY"), "any backup realm counts");
    expect(label_is(0u, 8u, "BACKUP ONLY"), "a bit past the game's realms still counts");

    /* Nothing at all. */
    expect(label_is(0u, 0u, "SAVES UNREADABLE"), "nothing readable is a missing world");

    /* Every combination has a warning that fits a row, and a save is silence. */
    int coherent = 1;
    for (unsigned live = 0; live <= 8u; live += 8u) {
        for (unsigned backup = 0; backup <= 8u; backup += 8u) {
            const char *label = bg_world_health_label(live, backup);
            if (!label || strlen(label) > 20) {
                coherent = 0;
            }
            if (live != 0u && label[0] != '\0') {
                coherent = 0;
            }
            if (live == 0u && backup != 0u && strcmp(label, "BACKUP ONLY") != 0) {
                coherent = 0;
            }
            if (live == 0u && backup == 0u && strcmp(label, "SAVES UNREADABLE") != 0) {
                coherent = 0;
            }
        }
    }
    expect(coherent, "the label fits every mask combination");

    if (failures == 0) {
        printf("worldhealth: %d checks passed\n", checks);
    } else {
        printf("worldhealth: %d of %d checks failed\n", failures, checks);
    }
    return failures == 0 ? 0 : 1;
}
