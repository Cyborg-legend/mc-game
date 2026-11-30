/* Headless check: the synthesis and gain path every backend plays. The mixer
 * gain must reach the samples — silence stays silence, the sound gets louder
 * as the level climbs, nothing clips past full scale, and the same sound at
 * the same gain is the same bytes on every machine. */
#include "audiosynth.h"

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
    return fabsf(a - b) < 0.00005f;
}

static short buffer[BG_AUDIO_SAMPLES];

/* The loudest sample in the buffer, as a positive number. */
static int peak(const short *samples, int count) {
    int loudest = 0;
    for (int i = 0; i < count; ++i) {
        const int value = samples[i] < 0 ? -samples[i] : samples[i];
        if (value > loudest) {
            loudest = value;
        }
    }
    return loudest;
}

static int all_silent(const short *samples, int count) {
    for (int i = 0; i < count; ++i) {
        if (samples[i] != 0) {
            return 0;
        }
    }
    return 1;
}

int main(void) {
    /* --- the gain the mixer accepts --- */
    expect(nearly(bg_audio_gain_clamp(0.5f), 0.5f), "a gain in range passes through");
    expect(nearly(bg_audio_gain_clamp(1.0f), 1.0f), "full gain stays full");
    expect(nearly(bg_audio_gain_clamp(0.0f), 0.0f), "zero gain is silence");
    expect(nearly(bg_audio_gain_clamp(-0.5f), 0.0f), "a negative gain is silence");
    expect(nearly(bg_audio_gain_clamp(4.0f), 1.0f), "a gain above full clamps to full");
    expect(nearly(bg_audio_gain_clamp(NAN), 0.0f), "a broken gain is silence, not a shout");
    expect(nearly(bg_audio_gain_clamp(INFINITY), 1.0f), "an endless gain clamps to full");

    /* --- envelope --- */
    expect(nearly(bg_audio_envelope(0.0f, 0.3f), 0.0f), "a sound starts from silence");
    expect(bg_audio_envelope(0.004f, 0.3f) > 0.0f, "it rises during the attack");
    expect(bg_audio_envelope(0.004f, 0.3f) < 0.6f, "the attack is a ramp, not a jump");
    expect(bg_audio_envelope(0.008f, 0.3f) > 0.9f,
           "it is near full just after the attack");
    expect(bg_audio_envelope(0.15f, 0.3f) < bg_audio_envelope(0.05f, 0.3f),
           "then it decays");
    expect(bg_audio_envelope(0.3f, 0.3f) <= 0.0f, "the end is silent");
    expect(nearly(bg_audio_envelope(0.4f, 0.3f), 0.0f), "past the end stays silent");
    expect(nearly(bg_audio_envelope(-0.1f, 0.3f), 0.0f), "before the start is silent");
    expect(nearly(bg_audio_envelope(0.1f, 0.0f), 0.0f), "no duration, no sound");
    expect(nearly(bg_audio_envelope(0.1f, -0.3f), 0.0f), "a broken duration is silent");
    expect(nearly(bg_audio_envelope(NAN, 0.3f), 0.0f), "a broken time is silent");

    /* --- samples --- */
    expect(bg_audio_quantise(0.5f, 1.0f) == 16383, "half scale is half a sample");
    expect(bg_audio_quantise(0.0f, 1.0f) == 0, "no wave, no sample");
    expect(bg_audio_quantise(1.0f, 1.0f) == 32767, "full scale is the top sample");
    expect(bg_audio_quantise(-1.0f, 1.0f) == -32767, "the bottom is symmetric");
    expect(bg_audio_quantise(3.0f, 1.0f) == 32767, "a wave past full clips instead of wrapping");
    expect(bg_audio_quantise(-3.0f, 1.0f) == -32767, "so does a deep trough");
    expect(bg_audio_quantise(2.0f, 2.0f) == 32767, "gain can push a wave into clipping");
    expect(bg_audio_quantise(0.5f, 0.0f) == 0, "no gain, no sample");
    expect(bg_audio_quantise(0.5f, -1.0f) == 0, "a negative gain does not invert the wave");
    expect(bg_audio_quantise(NAN, 1.0f) == 0, "a broken wave is silence");
    expect(bg_audio_quantise(0.5f, NAN) == 0, "a broken gain is silence");

    /* --- whole sounds --- */
    int every_sound_sounds = 1;
    for (int sound = 0; sound < BG_SOUND_COUNT; ++sound) {
        bg_audio_synthesise((BgSound)sound, 1.0f, buffer, BG_AUDIO_SAMPLES);
        if (peak(buffer, BG_AUDIO_SAMPLES) == 0) {
            every_sound_sounds = 0;
        }
    }
    expect(every_sound_sounds, "every sound produces something at full gain");

    bg_audio_synthesise(BG_SOUND_CLICK, 1.0f, buffer, BG_AUDIO_SAMPLES);
    expect(buffer[0] == 0, "a sound begins at silence, so it cannot click on");

    int in_range = 1;
    for (int sound = 0; sound < BG_SOUND_COUNT; ++sound) {
        for (int half = 0; half < 2; ++half) {
            bg_audio_synthesise((BgSound)sound, half ? 1.0f : 0.5f, buffer,
                                BG_AUDIO_SAMPLES);
            for (int i = 0; i < BG_AUDIO_SAMPLES; ++i) {
                if (buffer[i] < -32767 || buffer[i] > 32767) {
                    in_range = 0;
                }
            }
        }
    }
    expect(in_range, "no sound at any gain can leave the sample range");

    /* --- the gain really reaches the samples --- */
    int quieter = 1;
    int louder = 1;
    int silent = 1;
    for (int sound = 0; sound < BG_SOUND_COUNT; ++sound) {
        bg_audio_synthesise((BgSound)sound, 0.0f, buffer, BG_AUDIO_SAMPLES);
        if (!all_silent(buffer, BG_AUDIO_SAMPLES)) {
            silent = 0;
        }

        bg_audio_synthesise((BgSound)sound, 0.5f, buffer, BG_AUDIO_SAMPLES);
        const int half = peak(buffer, BG_AUDIO_SAMPLES);
        bg_audio_synthesise((BgSound)sound, 1.0f, buffer, BG_AUDIO_SAMPLES);
        const int full = peak(buffer, BG_AUDIO_SAMPLES);
        bg_audio_synthesise((BgSound)sound, 0.25f, buffer, BG_AUDIO_SAMPLES);
        const int quarter = peak(buffer, BG_AUDIO_SAMPLES);

        if (!(quarter < half && half < full)) {
            louder = 0;
        }
        if ((double)half > (double)full * 0.55 || (double)half < (double)full * 0.45) {
            quieter = 0;
        }
    }
    expect(silent, "zero gain writes silence for every sound");
    expect(louder, "each step up the gain is louder than the last");
    expect(quieter, "half gain is about half the peak, not nearly full");

    /* A tiny gain still only quietens: nothing below the sample rounds up. */
    bg_audio_synthesise(BG_SOUND_BOSS, 0.0001f, buffer, BG_AUDIO_SAMPLES);
    expect(peak(buffer, BG_AUDIO_SAMPLES) <= 2, "an almost silent gain is almost silent");

    /* --- determinism --- */
    static short first[BG_AUDIO_SAMPLES];
    static short second[BG_AUDIO_SAMPLES];
    bg_audio_synthesise(BG_SOUND_RIFT, 0.7f, first, BG_AUDIO_SAMPLES);
    bg_audio_synthesise(BG_SOUND_RIFT, 0.7f, second, BG_AUDIO_SAMPLES);
    expect(memcmp(first, second, sizeof(first)) == 0,
           "the same sound at the same gain is the same bytes");

    /* --- edges --- */
    bg_audio_synthesise(BG_SOUND_PLACE, 1.0f, buffer, 0);
    expect(1, "zero samples is not an error");
    memset(buffer, 1, sizeof(buffer));
    bg_audio_synthesise(BG_SOUND_PLACE, 1.0f, NULL, BG_AUDIO_SAMPLES);
    expect(1, "nowhere to write is not an error");

    memset(buffer, 1, sizeof(buffer));
    bg_audio_synthesise((BgSound)BG_SOUND_COUNT, 1.0f, buffer, 64);
    expect(all_silent(buffer, 64), "a sound outside the list is silence");
    bg_audio_synthesise((BgSound)-1, 1.0f, buffer, 64);
    expect(all_silent(buffer, 64), "a negative sound is silence");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
