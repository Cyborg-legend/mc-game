#ifndef BLOCKFORGE_C_AUDIOSYNTH_H
#define BLOCKFORGE_C_AUDIOSYNTH_H

#include "audio.h"

/* The sound itself, with no device in sight: the same numbers go out of the
 * Windows wave mixer and the Linux ALSA one, so a headless check can listen to
 * the whole gain path — including that a muted mixer really writes silence. */

#define BG_AUDIO_RATE 22050
#define BG_AUDIO_SAMPLES (BG_AUDIO_RATE / 3) /* about a third of a second */

/* A gain as the mixer accepts it: NaN and anything at or below zero is
 * silence, anything above one is full, everything else passes through. */
float bg_audio_gain_clamp(float gain);

/* The attack and decay around a sound at `t` seconds of a `duration` long
 * blip. Zero before the start and past the end, so no sound clicks off. */
float bg_audio_envelope(float t, float duration);

/* One sample in -1..1 scaled by a gain and clamped into a 16-bit sample. A
 * broken sample or gain reads as silence rather than wrapping to a loud pop. */
short bg_audio_quantise(float value, float gain);

/* Fill `samples` mono samples of `sound` at `gain`, exactly as the device
 * will play them. Deterministic: the same arguments always give the same
 * bytes, and a sound outside the enum is silence. */
void bg_audio_synthesise(BgSound sound, float gain, short *out, int samples);

#endif /* BLOCKFORGE_C_AUDIOSYNTH_H */
