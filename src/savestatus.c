#include "savestatus.h"

void bg_savestatus_reset(BgSaveStatus *status) {
    status->failing = false;
}

BgSaveNote bg_savestatus_record(BgSaveStatus *status, bool ok) {
    if (!ok) {
        if (status->failing) {
            return BG_SAVE_NOTE_NONE;
        }
        status->failing = true;
        return BG_SAVE_NOTE_FAILED;
    }
    if (!status->failing) {
        return BG_SAVE_NOTE_NONE;
    }
    status->failing = false;
    return BG_SAVE_NOTE_RECOVERED;
}

bool bg_savestatus_failing(const BgSaveStatus *status) {
    return status->failing;
}
