#include "worldhealth.h"

BgWorldHealth bg_world_health(unsigned live, unsigned backups) {
    if (live != 0u) {
        return BG_WORLD_HEALTH_SAVED;
    }
    if (backups != 0u) {
        return BG_WORLD_HEALTH_BACKUP;
    }
    return BG_WORLD_HEALTH_MISSING;
}

const char *bg_world_health_label(BgWorldHealth health) {
    switch (health) {
        case BG_WORLD_HEALTH_BACKUP:  return "BACKUP ONLY";
        case BG_WORLD_HEALTH_MISSING: return "SAVES UNREADABLE";
        default:                      return "";
    }
}
