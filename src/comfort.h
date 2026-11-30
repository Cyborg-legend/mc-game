#ifndef BLOCKFORGE_C_COMFORT_H
#define BLOCKFORGE_C_COMFORT_H

#include <stdbool.h>

/* Comfort and accessibility switches. Three things in a first-person game can
 * make it unplayable for someone sensitive to motion or flashing — the eye
 * rising and falling with each step, the view jolting when the player is hit,
 * and a red glow when health runs low — so each one has its own switch and the
 * game plays normally with all three off. The effects themselves are plain
 * offsets and alphas, so a headless check can cover them. */

typedef enum {
    BG_COMFORT_BOB = 0, /* the eye rises and falls with each step */
    BG_COMFORT_SHAKE,   /* the view jolts when the player is hurt */
    BG_COMFORT_FLASH,   /* a red edge glow while health runs low */
    BG_COMFORT_COUNT
} BgComfortToggle;

typedef struct BgComfort {
    bool bob;
    bool shake;
    bool flash;
} BgComfort;

/* Blocks the eye moves at a full walking stride, and how much sideways sway
 * comes with it. */
#define BG_COMFORT_BOB_HEIGHT 0.055f
#define BG_COMFORT_BOB_SIDE 0.028f
/* Radians of stride clock per block walked, and the speed a full bob is scaled
 * for, so sprinting sways more than walking and drifting sways less. */
#define BG_COMFORT_BOB_RATE 1.35f
#define BG_COMFORT_BOB_SPEED 4.5f

/* How long a jolt lasts and how far it can turn the view, in radians. */
#define BG_COMFORT_SHAKE_SECONDS 0.32f
#define BG_COMFORT_SHAKE_YAW 0.030f
#define BG_COMFORT_SHAKE_PITCH 0.020f

/* The hurt glow starts below this much health and never outshines this alpha. */
#define BG_COMFORT_FLASH_HEALTH 6
#define BG_COMFORT_FLASH_MAX 0.55f

void bg_comfort_defaults(BgComfort *comfort);

/* "VIEW BOB", "SCREEN SHAKE", "HURT FLASH"; empty for an unknown switch. */
const char *bg_comfort_name(int toggle);

bool bg_comfort_get(const BgComfort *comfort, int toggle);

/* Flips one switch and returns its new value; false, changing nothing, for an
 * unknown switch. */
bool bg_comfort_toggle(BgComfort *comfort, int toggle);

/* Camera sway while walking: `phase` is the stride clock in radians and `speed`
 * the horizontal walking speed. Both offsets stay zero when the switch is off
 * or the player is standing still. */
typedef struct BgBob {
    float height;   /* blocks added to the eye */
    float sideways; /* blocks along the player's right */
} BgBob;

BgBob bg_comfort_bob(float phase, float speed, bool on);

/* How far the stride clock advances for a distance walked, in radians. */
float bg_comfort_bob_advance(float distance);

/* A jolt that fades out over BG_COMFORT_SHAKE_SECONDS, given the seconds left
 * on it, as camera turn; also a wobble rather than one push, so it reads as an
 * impact. Zero when switched off or spent. */
typedef struct BgShake {
    float pitch; /* radians added to the view's pitch */
    float yaw;   /* radians added to the view's yaw */
} BgShake;

BgShake bg_comfort_shake(float remaining, bool on);

/* Alpha of the hurt glow: 0 when healthy or switched off, rising as health
 * drops below BG_COMFORT_FLASH_HEALTH and breathing with `seconds` so it reads
 * as a warning. Never above BG_COMFORT_FLASH_MAX. */
float bg_comfort_flash_alpha(int health, float seconds, bool on);

#endif /* BLOCKFORGE_C_COMFORT_H */
