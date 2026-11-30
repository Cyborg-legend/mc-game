#include "comfort.h"

#include <math.h>

void bg_comfort_defaults(BgComfort *comfort) {
    if (!comfort) {
        return;
    }
    /* All on by default, so the switches have something to turn off. */
    comfort->bob = true;
    comfort->shake = true;
    comfort->flash = true;
}

const char *bg_comfort_name(int toggle) {
    switch (toggle) {
        case BG_COMFORT_BOB:
            return "VIEW BOB";
        case BG_COMFORT_SHAKE:
            return "SCREEN SHAKE";
        case BG_COMFORT_FLASH:
            return "HURT FLASH";
        default:
            return "";
    }
}

bool bg_comfort_get(const BgComfort *comfort, int toggle) {
    if (!comfort) {
        return false;
    }
    switch (toggle) {
        case BG_COMFORT_BOB:
            return comfort->bob;
        case BG_COMFORT_SHAKE:
            return comfort->shake;
        case BG_COMFORT_FLASH:
            return comfort->flash;
        default:
            return false;
    }
}

bool bg_comfort_toggle(BgComfort *comfort, int toggle) {
    if (!comfort) {
        return false;
    }
    switch (toggle) {
        case BG_COMFORT_BOB:
            comfort->bob = !comfort->bob;
            return comfort->bob;
        case BG_COMFORT_SHAKE:
            comfort->shake = !comfort->shake;
            return comfort->shake;
        case BG_COMFORT_FLASH:
            comfort->flash = !comfort->flash;
            return comfort->flash;
        default:
            return false;
    }
}

float bg_comfort_bob_advance(float distance) {
    if (!(distance > 0.0f)) {
        return 0.0f;
    }
    return distance * BG_COMFORT_BOB_RATE;
}

BgBob bg_comfort_bob(float phase, float speed, bool on) {
    BgBob bob = { 0.0f, 0.0f };
    if (!on || !(speed > 0.0f)) {
        return bob;
    }
    /* Sprinting sways a little more than walking; swimming and wading less. */
    float stride = speed / BG_COMFORT_BOB_SPEED;
    if (stride > 1.15f) {
        stride = 1.15f;
    }
    if (stride < 0.0f) {
        stride = 0.0f;
    }
    bob.height = sinf(phase * 2.0f) * BG_COMFORT_BOB_HEIGHT * stride;
    bob.sideways = sinf(phase) * BG_COMFORT_BOB_SIDE * stride;
    return bob;
}

BgShake bg_comfort_shake(float remaining, bool on) {
    BgShake shake = { 0.0f, 0.0f };
    if (!on || !(remaining > 0.0f)) {
        return shake;
    }
    if (remaining > BG_COMFORT_SHAKE_SECONDS) {
        remaining = BG_COMFORT_SHAKE_SECONDS;
    }
    /* Squared fade so the jolt is sharp at the hit and settles quickly, and two
     * rates so it wobbles instead of pushing once. */
    const float fade = remaining / BG_COMFORT_SHAKE_SECONDS;
    const float energy = fade * fade;
    shake.pitch = cosf(remaining * 53.0f) * BG_COMFORT_SHAKE_PITCH * energy;
    shake.yaw = sinf(remaining * 71.0f) * BG_COMFORT_SHAKE_YAW * energy;
    return shake;
}

float bg_comfort_flash_alpha(int health, float seconds, bool on) {
    if (!on || health >= BG_COMFORT_FLASH_HEALTH || health < 0) {
        return 0.0f;
    }
    const float missing =
        (float)(BG_COMFORT_FLASH_HEALTH - health) / (float)BG_COMFORT_FLASH_HEALTH;
    /* A slow breath, never below a third of the strength, so the edge shows even
     * between pulses rather than blinking out. */
    const float pulse = 0.72f + 0.28f * sinf(seconds * 3.4f);
    const float alpha = BG_COMFORT_FLASH_MAX * missing * pulse;
    return alpha < 0.0f ? 0.0f : (alpha > BG_COMFORT_FLASH_MAX ? BG_COMFORT_FLASH_MAX : alpha);
}
