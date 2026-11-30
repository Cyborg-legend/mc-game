/* Headless check: the comfort switches and the three effects they gate. With a
 * switch off its effect is exactly zero; with it on the effect stays small,
 * bounded and believable, so neither the toggle nor the effect can surprise the
 * player or the camera. */
#include "comfort.h"

#include <math.h>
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

static int nearly(float a, float b) {
    return fabsf(a - b) < 0.0005f;
}

int main(void) {
    BgComfort comfort;

    /* --- every switch starts on, so each one has something to turn off --- */
    memset(&comfort, 0, sizeof(comfort));
    bg_comfort_defaults(&comfort);
    for (int i = 0; i < BG_COMFORT_COUNT; ++i) {
        expect(bg_comfort_get(&comfort, i), "every comfort switch starts on");
        const char *name = bg_comfort_name(i);
        expect(name && name[0] != '\0', "every comfort switch has a name");
    }
    expect(strcmp(bg_comfort_name(BG_COMFORT_BOB), bg_comfort_name(BG_COMFORT_SHAKE)) != 0,
           "the switches have different names");
    expect(bg_comfort_name(-1)[0] == '\0' && bg_comfort_name(BG_COMFORT_COUNT)[0] == '\0',
           "an unknown switch has no name");

    /* --- toggling flips one switch and reports its new value --- */
    expect(!bg_comfort_toggle(&comfort, BG_COMFORT_BOB), "toggling bob reports it off");
    expect(!bg_comfort_get(&comfort, BG_COMFORT_BOB), "bob is off");
    expect(bg_comfort_get(&comfort, BG_COMFORT_SHAKE), "shake is untouched by the bob switch");
    expect(bg_comfort_get(&comfort, BG_COMFORT_FLASH), "flash is untouched by the bob switch");
    expect(bg_comfort_toggle(&comfort, BG_COMFORT_BOB), "toggling bob reports it on");
    expect(bg_comfort_get(&comfort, BG_COMFORT_BOB), "bob is on again");

    /* --- unknown switches change nothing, and null is safe --- */
    BgComfort before = comfort;
    expect(!bg_comfort_toggle(&comfort, -1), "an unknown switch toggles nothing");
    expect(!bg_comfort_toggle(&comfort, BG_COMFORT_COUNT), "a switch past the end toggles nothing");
    expect(memcmp(&before, &comfort, sizeof(comfort)) == 0, "a refused toggle changes nothing");
    expect(!bg_comfort_toggle(NULL, BG_COMFORT_BOB), "no settings, no toggle");
    expect(!bg_comfort_get(NULL, BG_COMFORT_BOB), "no settings reads false");
    bg_comfort_defaults(NULL); /* must not crash */

    /* --- camera sway --- */
    expect(nearly(bg_comfort_bob(1.0f, 4.5f, false).height, 0.0f),
           "sway is off when the switch is off");
    expect(nearly(bg_comfort_bob(1.0f, 4.5f, false).sideways, 0.0f),
           "sideways sway is off too");
    expect(nearly(bg_comfort_bob(1.0f, 0.0f, true).height, 0.0f),
           "standing still does not sway");
    expect(nearly(bg_comfort_bob(0.0f, 4.5f, true).height, 0.0f), "a fresh stride starts level");
    expect(nearly(bg_comfort_bob(0.0f, 4.5f, true).sideways, 0.0f),
           "a fresh stride is not leaning");

    const BgBob full = bg_comfort_bob(0.7853982f, BG_COMFORT_BOB_SPEED, true); /* sin=0.707 */
    expect(full.height > 0.0f && full.height <= BG_COMFORT_BOB_HEIGHT,
           "a walking sway stays under the full height");
    expect(full.sideways > 0.0f && full.sideways <= BG_COMFORT_BOB_SIDE,
           "a walking sway stays under the full side");

    int bounded = 1;
    for (int i = 0; i < 200; ++i) {
        const float phase = (float)i * 0.11f;
        const BgBob bob = bg_comfort_bob(phase, BG_COMFORT_BOB_SPEED, true);
        if (fabsf(bob.height) > BG_COMFORT_BOB_HEIGHT + 0.0001f ||
            fabsf(bob.sideways) > BG_COMFORT_BOB_SIDE + 0.0001f) {
            bounded = 0;
        }
    }
    expect(bounded, "a whole stride stays inside the sway limits");

    const BgBob walk = bg_comfort_bob(0.7853982f, BG_COMFORT_BOB_SPEED, true);
    const BgBob slow = bg_comfort_bob(0.7853982f, BG_COMFORT_BOB_SPEED * 0.5f, true);
    const BgBob sprint = bg_comfort_bob(0.7853982f, BG_COMFORT_BOB_SPEED * 2.0f, true);
    expect(slow.height < walk.height, "a slower walk sways less");
    expect(sprint.height > walk.height, "a sprint sways more");
    expect(sprint.height <= BG_COMFORT_BOB_HEIGHT * 1.15f + 0.0001f,
           "even a sprint stays near the sway limit");
    const BgBob low = bg_comfort_bob(2.3561945f, BG_COMFORT_BOB_SPEED, true); /* sin=0.707 at 1.5 pi */
    expect(nearly(low.height, -bg_comfort_bob(0.7853982f, BG_COMFORT_BOB_SPEED, true).height),
           "the sway rises and falls with the stride");

    /* --- the stride clock --- */
    expect(bg_comfort_bob_advance(1.0f) > 0.0f, "walking a block advances the stride");
    expect(nearly(bg_comfort_bob_advance(2.0f), bg_comfort_bob_advance(1.0f) * 2.0f),
           "twice the walk is twice the stride");
    expect(nearly(bg_comfort_bob_advance(0.0f), 0.0f), "standing still does not advance");
    expect(nearly(bg_comfort_bob_advance(-3.0f), 0.0f), "a backwards step does not advance");

    /* --- the hurt jolt --- */
    const BgShake jolt = bg_comfort_shake(BG_COMFORT_SHAKE_SECONDS, true);
    expect(fabsf(jolt.pitch) > 0.0f || fabsf(jolt.yaw) > 0.0f, "a fresh jolt moves the view");
    expect(fabsf(jolt.pitch) <= BG_COMFORT_SHAKE_PITCH + 0.0001f, "the jolt stays in pitch range");
    expect(fabsf(jolt.yaw) <= BG_COMFORT_SHAKE_YAW + 0.0001f, "the jolt stays in yaw range");
    expect(nearly(bg_comfort_shake(BG_COMFORT_SHAKE_SECONDS, false).yaw, 0.0f),
           "the jolt is off when the switch is off");
    expect(nearly(bg_comfort_shake(0.0f, true).pitch, 0.0f), "a spent jolt is still");
    expect(nearly(bg_comfort_shake(-1.0f, true).yaw, 0.0f), "a negative jolt is still");
    const BgShake late = bg_comfort_shake(BG_COMFORT_SHAKE_SECONDS * 0.25f, true);
    expect(fabsf(late.pitch) < fabsf(jolt.pitch) && fabsf(late.yaw) < fabsf(jolt.yaw),
           "the jolt fades as it runs out");
    const BgShake over = bg_comfort_shake(BG_COMFORT_SHAKE_SECONDS * 9.0f, true);
    expect(fabsf(over.pitch) <= BG_COMFORT_SHAKE_PITCH + 0.0001f,
           "a jolt asked for too long is capped");

    int shake_bounded = 1;
    for (int i = 0; i <= 64; ++i) {
        const float left = BG_COMFORT_SHAKE_SECONDS * (float)i / 64.0f;
        const BgShake s = bg_comfort_shake(left, true);
        if (fabsf(s.pitch) > BG_COMFORT_SHAKE_PITCH + 0.0001f ||
            fabsf(s.yaw) > BG_COMFORT_SHAKE_YAW + 0.0001f) {
            shake_bounded = 0;
        }
    }
    expect(shake_bounded, "every moment of a jolt stays inside its limits");

    /* --- the hurt glow --- */
    expect(nearly(bg_comfort_flash_alpha(20, 0.0f, true), 0.0f), "full health does not glow");
    expect(nearly(bg_comfort_flash_alpha(BG_COMFORT_FLASH_HEALTH, 0.0f, true), 0.0f),
           "the glow starts below its health line");
    expect(nearly(bg_comfort_flash_alpha(1, 0.0f, false), 0.0f),
           "the glow is off when the switch is off");
    expect(bg_comfort_flash_alpha(BG_COMFORT_FLASH_HEALTH - 1, 0.0f, true) > 0.0f,
           "low health glows");
    expect(bg_comfort_flash_alpha(2, 0.0f, true) >
               bg_comfort_flash_alpha(BG_COMFORT_FLASH_HEALTH - 1, 0.0f, true),
           "worse health glows stronger");

    int glow_bounded = 1;
    float glow_peak = 0.0f;
    for (int i = 0; i < 400; ++i) {
        const float seconds = (float)i * 0.05f;
        const float alpha = bg_comfort_flash_alpha(1, seconds, true);
        if (alpha < 0.0f || alpha > BG_COMFORT_FLASH_MAX) {
            glow_bounded = 0;
        }
        if (alpha > glow_peak) {
            glow_peak = alpha;
        }
    }
    expect(glow_bounded, "the glow never leaves its alpha range");
    expect(glow_peak > BG_COMFORT_FLASH_MAX * 0.5f, "a dying player gets a visible glow");
    expect(!nearly(bg_comfort_flash_alpha(1, 0.0f, true),
                   bg_comfort_flash_alpha(1, 1.0f, true)),
           "the glow breathes rather than sitting still");
    expect(nearly(bg_comfort_flash_alpha(-4, 0.0f, true), 0.0f),
           "a nonsense health value does not glow");

    /* --- with everything off the game is still --- */
    BgComfort quiet;
    bg_comfort_defaults(&quiet);
    bg_comfort_toggle(&quiet, BG_COMFORT_BOB);
    bg_comfort_toggle(&quiet, BG_COMFORT_SHAKE);
    bg_comfort_toggle(&quiet, BG_COMFORT_FLASH);
    expect(nearly(bg_comfort_bob(2.0f, 7.0f, quiet.bob).height, 0.0f) &&
               nearly(bg_comfort_bob(2.0f, 7.0f, quiet.bob).sideways, 0.0f),
           "no bob with the switch off");
    expect(nearly(bg_comfort_shake(BG_COMFORT_SHAKE_SECONDS, quiet.shake).pitch, 0.0f) &&
               nearly(bg_comfort_shake(BG_COMFORT_SHAKE_SECONDS, quiet.shake).yaw, 0.0f),
           "no jolt with the switch off");
    expect(nearly(bg_comfort_flash_alpha(1, 0.5f, quiet.flash), 0.0f),
           "no glow with the switch off");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
