/* Headless check: mob pacing. A hunt alternates a lunge with a recovery walk,
 * the pace survives any dt without stranding a mob in a dead part, and a fresh
 * mob starts spread across the cycle so a pack is never in lockstep. */
#include "mobpacing.h"

#include <math.h>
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

static int nearly(float a, float b) {
    return fabsf(a - b) < 0.0005f;
}

int main(void) {
    expect(BG_PACE_LUNGE_SECONDS > 0.0f && BG_PACE_RECOVER_SECONDS > 0.0f,
           "both parts of the pace last some time");
    expect(BG_PACE_RECOVER_SECONDS > 0.0f && BG_PACE_LUNGE_SPEED > 0.0f,
           "the speeds are positive");
    expect(BG_PACE_RECOVER_SPEED > 0.0f && BG_PACE_RECOVER_SPEED < BG_PACE_LUNGE_SPEED,
           "a recovery walk is slower than a lunge");

    /* --- the sign is the part --- */
    expect(bg_pace_lunging(1.0f), "a positive pace is a lunge");
    expect(bg_pace_lunging(0.0f), "a spent pace still counts as a lunge");
    expect(!bg_pace_lunging(-1.0f), "a negative pace is a recovery");
    expect(nearly(bg_pace_speed_factor(0.6f), BG_PACE_LUNGE_SPEED),
           "a lunging mob keeps full speed");
    expect(nearly(bg_pace_speed_factor(-0.6f), BG_PACE_RECOVER_SPEED),
           "a recovering mob keeps only its recovery speed");

    /* --- counting down inside one part changes nothing but the time --- */
    expect(nearly(bg_pace_tick(1.0f, 0.25f), 0.75f), "a lunge just shortens");
    expect(nearly(bg_pace_tick(-1.5f, 0.5f), -1.0f), "a recovery just shortens");
    expect(nearly(bg_pace_tick(0.6f, 0.0f), 0.6f), "no time leaves the pace alone");
    expect(nearly(bg_pace_tick(0.6f, -2.0f), 0.6f), "a negative step leaves the pace alone");

    /* --- crossing the end carries the leftover time into the next part --- */
    expect(nearly(bg_pace_tick(0.2f, 0.5f), -(BG_PACE_RECOVER_SECONDS - 0.3f)),
           "a spent lunge becomes a recovery with the rest carried over");
    expect(nearly(bg_pace_tick(-0.2f, 0.5f), BG_PACE_LUNGE_SECONDS - 0.3f),
           "a spent recovery becomes a lunge with the rest carried over");
    expect(nearly(bg_pace_tick(0.1f, 0.1f), -BG_PACE_RECOVER_SECONDS),
           "a part that ends exactly on the step flips with a whole part left");

    /* --- a huge step still leaves a usable pace --- */
    const float big = bg_pace_tick(1.0f, 10.0f);
    expect(big != 0.0f, "a huge step still leaves time on the clock");
    expect(fabsf(big) <= BG_PACE_RECOVER_SECONDS + 0.0005f,
           "a huge step lands inside a part");
    expect(bg_pace_speed_factor(big) > 0.0f, "a huge step still moves the mob");

    /* --- a corrupted pace recovers instead of sticking --- */
    const float nan_pace = bg_pace_tick(NAN, 0.016f);
    expect(!isnan(nan_pace) && nan_pace < 0.0f, "a broken pace comes back as a recovery");

    /* --- a fresh mob starts somewhere inside a part --- */
    for (int i = 0; i < 20; ++i) {
        const float draw = (float)i / 20.0f;
        const float pace = bg_pace_start(draw);
        const bool recover = draw >= 0.5f;
        const float length = recover ? BG_PACE_RECOVER_SECONDS : BG_PACE_LUNGE_SECONDS;
        expect(bg_pace_lunging(pace) != recover, "the draw picks the part");
        expect(fabsf(pace) > 0.0f && fabsf(pace) <= length,
               "a fresh pace sits inside its part");
        expect(fabsf(pace) >= length * 0.34f, "a fresh mob has part of its pace left");
    }
    expect(bg_pace_start(0.0f) > 0.0f && bg_pace_start(0.5f) < 0.0f,
           "the halves of the draw split lunge from recovery");
    const float fallback = bg_pace_start(1.5f);
    expect(fallback < 0.0f && fabsf(fallback) <= BG_PACE_RECOVER_SECONDS,
           "an out-of-range draw still makes a usable pace");
    expect(bg_pace_start(-0.2f) < 0.0f, "a negative draw still makes a usable pace");
    expect(!isnan(bg_pace_start(NAN)), "a broken draw still makes a usable pace");

    /* --- a whole chase: the pace keeps flipping and never stops moving --- */
    float pace = BG_PACE_LUNGE_SECONDS;
    const float dt = 1.0f / 60.0f;
    int flips = 0;
    int in_range = 1;
    int moving = 1;
    float total = 0.0f;
    int samples = 0;
    bool last_lunge = bg_pace_lunging(pace);
    /* Fifteen seconds, five whole paces, so the sampled average is comparable
     * with the cycle's own. */
    for (int step = 0; step < 900; ++step) {
        pace = bg_pace_tick(pace, dt);
        const bool lunge = bg_pace_lunging(pace);
        if (lunge != last_lunge) {
            ++flips;
            last_lunge = lunge;
        }
        const float limit = lunge ? BG_PACE_LUNGE_SECONDS : BG_PACE_RECOVER_SECONDS;
        if (fabsf(pace) <= 0.0f || fabsf(pace) > limit + 0.0005f) {
            in_range = 0;
        }
        const float speed = bg_pace_speed_factor(pace);
        if (speed <= 0.0f) {
            moving = 0;
        }
        total += speed;
        ++samples;
    }
    expect(in_range, "every step of a chase lands inside a part");
    expect(moving, "a chasing mob never stops dead between paces");
    expect(flips >= 8 && flips <= 12, "five whole paces hold ten flips");
    const float average = total / (float)samples;
    expect(average > BG_PACE_RECOVER_SPEED && average < BG_PACE_LUNGE_SPEED,
           "a paced chase averages slower than a flat sprint");

    /* --- recovering is a real slowdown over a cycle --- */
    const float cycle = BG_PACE_LUNGE_SECONDS + BG_PACE_RECOVER_SECONDS;
    const float expected =
        (BG_PACE_LUNGE_SPEED * BG_PACE_LUNGE_SECONDS +
         BG_PACE_RECOVER_SPEED * BG_PACE_RECOVER_SECONDS) / cycle;
    /* Sampling at 60 Hz makes this a step approximation, so allow a little. */
    expect(fabsf(average - expected) < 0.01f, "the average matches the cycle's own pace");
    expect(average < 0.85f, "pacing is a visible slowdown, not a rounding tweak");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
