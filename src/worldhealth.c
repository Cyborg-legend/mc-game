#include "worldhealth.h"

const char *bg_world_health_label(unsigned live, unsigned backups) {
    if (live != 0u) {
        return BG_WORLD_HEALTH_OK;
    }
    if (backups != 0u) {
        return "BACKUP ONLY";
    }
    return "SAVES UNREADABLE";
}
