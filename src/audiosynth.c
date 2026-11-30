#include "audiosynth.h"

#include <math.h>

/* The sounds are synthesised from a square/saw blend plus a little noise, all
 * from an integer LCG, so every build and every check hears the same bytes. */

float bg_audio_gain_clamp(float gain) {
    /* Written as a positive test so NaN falls through to silence. */
    if (!(gain > 0.0f)) {
        return 0.0f;
    }
    return gain > 1.0f ? 1.0f : gain;
}

float bg_audio_envelope(float t, float duration) {
    if (!(duration > 0.0f) || !(t >= 0.0f)) {
        return 0.0f;
    }
    const float attack = t < 0.008f ? t / 0.008f : 1.0f;
    const float decay = 1.0f - t / duration;
    return attack * (decay > 0.0f ? decay * decay : 0.0f);
}

short bg_audio_quantise(float value, float gain) {
    if (value != value) {
        return 0;
    }
    /* The gain goes through the same clamp the settings use, so a negative or
     * broken gain is silence rather than an inverted wave. */
    const float limited = bg_audio_gain_clamp(gain);
    if (limited == 0.0f) {
        return 0;
    }
    float scaled = value * limited;
    if (scaled > 1.0f) {
        scaled = 1.0f;
    } else if (scaled < -1.0f) {
        scaled = -1.0f;
    }
    return (short)(scaled * 32767.0f);
}

void bg_audio_synthesise(BgSound sound, float gain, short *out, int samples) {
    if (!out || samples <= 0) {
        return;
    }
    if (sound < 0 || sound >= BG_SOUND_COUNT) {
        for (int i = 0; i < samples; ++i) {
            out[i] = 0;
        }
        return;
    }

    const float duration = (float)samples / (float)BG_AUDIO_RATE;
    unsigned int noise = 0x12345u + (unsigned int)sound * 7919u;
    float phase = 0.0f;
    float frequency = 220.0f;
    float noise_mix = 0.15f;
    float level = 0.28f;

    switch (sound) {
        case BG_SOUND_PLACE: frequency = 180.0f; noise_mix = 0.35f; level = 0.22f; break;
        case BG_SOUND_BREAK: frequency = 120.0f; noise_mix = 0.75f; level = 0.24f; break;
        case BG_SOUND_HIT:   frequency = 260.0f; noise_mix = 0.45f; level = 0.26f; break;
        case BG_SOUND_HURT:  frequency = 150.0f; noise_mix = 0.25f; level = 0.32f; break;
        case BG_SOUND_CRAFT: frequency = 520.0f; noise_mix = 0.05f; level = 0.20f; break;
        case BG_SOUND_RIFT:  frequency = 90.0f;  noise_mix = 0.30f; level = 0.30f; break;
        case BG_SOUND_PICKUP: frequency = 700.0f; noise_mix = 0.02f; level = 0.16f; break;
        case BG_SOUND_CLICK: frequency = 440.0f; noise_mix = 0.0f;  level = 0.12f; break;
        case BG_SOUND_BOSS:  frequency = 62.0f;  noise_mix = 0.40f; level = 0.34f; break;
        case BG_SOUND_WIN:   frequency = 330.0f; noise_mix = 0.0f;  level = 0.26f; break;
        case BG_SOUND_RUMBLE: frequency = 48.0f; noise_mix = 0.55f; level = 0.30f; break;
        default: break;
    }

    for (int i = 0; i < samples; ++i) {
        const float t = (float)i / (float)BG_AUDIO_RATE;
        const float env = bg_audio_envelope(t, duration);
        float sweep = frequency;
        if (sound == BG_SOUND_RIFT || sound == BG_SOUND_BOSS ||
            sound == BG_SOUND_RUMBLE) {
            sweep = frequency * (1.0f - t * 0.8f);
        } else if (sound == BG_SOUND_PICKUP || sound == BG_SOUND_CRAFT) {
            sweep = frequency * (1.0f + t * 1.6f);
        } else if (sound == BG_SOUND_WIN) {
            sweep = frequency * (1.0f + sinf(t * 12.0f) * 0.25f);
        }
        phase += sweep / (float)BG_AUDIO_RATE;
        if (phase > 1.0f) {
            phase -= 1.0f;
        }
        noise = noise * 1664525u + 1013904223u;
        const float hiss = ((float)((noise >> 9) & 0xFFFFu) / 32768.0f) - 1.0f;
        const float tone = (phase < 0.5f ? 1.0f : -1.0f) * 0.6f +
                           (phase * 2.0f - 1.0f) * 0.4f;
        const float value = (tone * (1.0f - noise_mix) + hiss * noise_mix) *
                            env * level;
        out[i] = bg_audio_quantise(value, gain);
    }
}
