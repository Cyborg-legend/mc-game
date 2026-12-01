#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "audio.h"
#include "audioqueue.h"
#include "audiosynth.h"

#include <stdlib.h>
#include <string.h>

/* The mixer is deliberately tiny: short mono blips queued on the system sound
 * device. Windows uses waveOut from winmm; Linux talks to ALSA through
 * dlopen, so there is no build dependency and no development package needed.
 * Anything else stays silent. */

#define AUDIO_VOICES 16

/* The player's volume, applied to every sample on the way out. */
static float g_gain = 1.0f;

void audio_set_gain(float gain) {
    g_gain = bg_audio_gain_clamp(gain);
}

#ifdef _WIN32

#include <windows.h>
#include <mmsystem.h>

#define AUDIO_RATE BG_AUDIO_RATE
#define AUDIO_SAMPLES BG_AUDIO_SAMPLES

static HWAVEOUT g_device;
static WAVEHDR g_headers[AUDIO_VOICES];
static short *g_buffers[AUDIO_VOICES];
static int g_next_voice;
static int g_ready;

void audio_init(void) {
    WAVEFORMATEX format;
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = AUDIO_RATE;
    format.wBitsPerSample = 16;
    format.nBlockAlign = (WORD)(format.nChannels * format.wBitsPerSample / 8);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    format.cbSize = 0;

    if (waveOutOpen(&g_device, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        g_device = NULL;
        return;
    }

    for (int i = 0; i < AUDIO_VOICES; ++i) {
        g_buffers[i] = (short *)calloc(AUDIO_SAMPLES, sizeof(short));
        if (!g_buffers[i]) {
            audio_shutdown();
            return;
        }
        memset(&g_headers[i], 0, sizeof(g_headers[i]));
        g_headers[i].lpData = (LPSTR)g_buffers[i];
        g_headers[i].dwBufferLength = (DWORD)(AUDIO_SAMPLES * sizeof(short));
        if (waveOutPrepareHeader(g_device, &g_headers[i], sizeof(WAVEHDR)) !=
            MMSYSERR_NOERROR) {
            audio_shutdown();
            return;
        }
    }
    g_next_voice = 0;
    g_ready = 1;
}

void audio_shutdown(void) {
    if (g_device) {
        waveOutReset(g_device);
        for (int i = 0; i < AUDIO_VOICES; ++i) {
            if (g_headers[i].lpData) {
                waveOutUnprepareHeader(g_device, &g_headers[i], sizeof(WAVEHDR));
            }
        }
        waveOutClose(g_device);
        g_device = NULL;
    }
    for (int i = 0; i < AUDIO_VOICES; ++i) {
        free(g_buffers[i]);
        g_buffers[i] = NULL;
        memset(&g_headers[i], 0, sizeof(g_headers[i]));
    }
    g_ready = 0;
}

void audio_play(BgSound sound) {
    if (!g_ready || !g_device || g_gain <= 0.0f || sound < 0 || sound >= BG_SOUND_COUNT) {
        return;
    }
    const int voice = g_next_voice;
    g_next_voice = (g_next_voice + 1) % AUDIO_VOICES;
    if ((g_headers[voice].dwFlags & WHDR_INQUEUE) &&
        !(g_headers[voice].dwFlags & WHDR_DONE)) {
        return; /* Still sounding; drop this one rather than stutter. */
    }
    WAVEHDR *header = &g_headers[voice];
    waveOutUnprepareHeader(g_device, header, sizeof(WAVEHDR));
    bg_audio_synthesise(sound, g_gain, g_buffers[voice], AUDIO_SAMPLES);
    header->dwBufferLength = (DWORD)(AUDIO_SAMPLES * sizeof(short));
    header->dwFlags = 0;
    if (waveOutPrepareHeader(g_device, header, sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
        waveOutWrite(g_device, header, sizeof(WAVEHDR));
    }
}

#elif defined(__linux__)

#include <dlfcn.h>
#include <pthread.h>

#define AUDIO_SAMPLES BG_AUDIO_SAMPLES

/* ALSA is loaded at runtime: a missing libasound means a silent game, not a
 * failure to start, and no -lasound is needed to build. The handful of entry
 * points below are all the mixer uses, and they are declared by hand so no
 * alsa headers (and no libasound-dev package) are required. */

typedef struct snd_pcm snd_pcm_t;

typedef struct {
    void *library;
    int (*pcm_open)(snd_pcm_t **pcm, const char *name, int stream, int mode);
    int (*pcm_set_params)(snd_pcm_t *pcm, int format, int access,
                          unsigned int channels, unsigned int rate,
                          int soft_resample, unsigned int latency);
    long (*pcm_writei)(snd_pcm_t *pcm, const void *buffer, unsigned long frames);
    int (*pcm_recover)(snd_pcm_t *pcm, int error, int silent);
    int (*pcm_drain)(snd_pcm_t *pcm);
    int (*pcm_close)(snd_pcm_t *pcm);
} AlsaApi;

/* Values from alsa/pcm.h; the ABI has kept them stable since 1.0. */
enum {
    ALSA_STREAM_PLAYBACK = 0,
    ALSA_FORMAT_S16_LE = 2,
    ALSA_ACCESS_RW_INTERLEAVED = 3,
    ALSA_LATENCY_US = 120000
};

static AlsaApi g_alsa;
static snd_pcm_t *g_pcm;

/* One mixer thread drains this queue, so a blocking device write never stalls
 * the frame that made the sound. Each entry keeps the gain it was played at,
 * so a volume change applies from the next sound onward.
 *
 * The queue is capped by how much audio is already waiting, not just by its
 * slots: sixteen entries would be five seconds of blips after a burst of
 * mining, and a sound that late is worse than one that never played. */
#define AUDIO_MAX_LATENCY_MS 400

static BgAudioQueue g_queue;

static pthread_t g_thread;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_wake = PTHREAD_COND_INITIALIZER;
static int g_stopping;
static int g_running;
static int g_ready;

static short g_samples[AUDIO_SAMPLES];

static int alsa_load(void) {
    g_alsa.library = dlopen("libasound.so.2", RTLD_LAZY | RTLD_LOCAL);
    if (!g_alsa.library) {
        g_alsa.library = dlopen("libasound.so", RTLD_LAZY | RTLD_LOCAL);
    }
    if (!g_alsa.library) {
        return 0;
    }

    int missing = 0;
#define ALSA_SYMBOL(field, name)                                              \
    do {                                                                      \
        *(void **)(&g_alsa.field) = dlsym(g_alsa.library, name);              \
        if (!g_alsa.field) {                                                  \
            missing = 1;                                                      \
        }                                                                     \
    } while (0)
    ALSA_SYMBOL(pcm_open, "snd_pcm_open");
    ALSA_SYMBOL(pcm_set_params, "snd_pcm_set_params");
    ALSA_SYMBOL(pcm_writei, "snd_pcm_writei");
    ALSA_SYMBOL(pcm_recover, "snd_pcm_recover");
    ALSA_SYMBOL(pcm_drain, "snd_pcm_drain");
    ALSA_SYMBOL(pcm_close, "snd_pcm_close");
#undef ALSA_SYMBOL

    if (missing) {
        dlclose(g_alsa.library);
        memset(&g_alsa, 0, sizeof(g_alsa));
        return 0;
    }
    return 1;
}

static void alsa_unload(void) {
    if (g_alsa.library) {
        dlclose(g_alsa.library);
    }
    memset(&g_alsa, 0, sizeof(g_alsa));
}

static int alsa_write_all(const short *samples, int count) {
    int written = 0;
    int attempts = 0;
    while (written < count && attempts < 8) {
        const long frames = g_alsa.pcm_writei(g_pcm, samples + written,
                                              (unsigned long)(count - written));
        if (frames < 0) {
            /* Underrun or a suspended device: let ALSA repair it and retry. */
            if (g_alsa.pcm_recover(g_pcm, (int)frames, 1) != 0) {
                return 0;
            }
            ++attempts;
            continue;
        }
        if (frames == 0) {
            ++attempts;
            continue;
        }
        written += (int)frames;
    }
    return written == count;
}

static void *audio_thread(void *unused) {
    (void)unused;
    for (;;) {
        BgAudioJob job;
        pthread_mutex_lock(&g_lock);
        while (!g_stopping && bg_audio_queue_count(&g_queue) == 0) {
            pthread_cond_wait(&g_wake, &g_lock);
        }
        if (bg_audio_queue_count(&g_queue) == 0) {
            /* Only a shutdown can empty the queue while this holds the lock. */
            pthread_mutex_unlock(&g_lock);
            break;
        }
        bg_audio_queue_pop(&g_queue, &job);
        pthread_mutex_unlock(&g_lock);

        bg_audio_synthesise((BgSound)job.sound, job.gain, g_samples, AUDIO_SAMPLES);
        alsa_write_all(g_samples, AUDIO_SAMPLES);
    }
    return NULL;
}

void audio_init(void) {
    if (!alsa_load()) {
        return;
    }
    if (g_alsa.pcm_open(&g_pcm, "default", ALSA_STREAM_PLAYBACK, 0) < 0 || !g_pcm) {
        g_pcm = NULL;
        alsa_unload();
        return;
    }
    if (g_alsa.pcm_set_params(g_pcm, ALSA_FORMAT_S16_LE, ALSA_ACCESS_RW_INTERLEAVED,
                              1, BG_AUDIO_RATE, 1, ALSA_LATENCY_US) < 0) {
        g_alsa.pcm_close(g_pcm);
        g_pcm = NULL;
        alsa_unload();
        return;
    }

    bg_audio_queue_init(&g_queue, bg_audio_queue_cap_frames(BG_AUDIO_RATE, AUDIO_MAX_LATENCY_MS));
    g_stopping = 0;
    if (pthread_create(&g_thread, NULL, audio_thread, NULL) != 0) {
        g_alsa.pcm_close(g_pcm);
        g_pcm = NULL;
        alsa_unload();
        return;
    }
    g_running = 1;
    g_ready = 1;
}

void audio_shutdown(void) {
    if (g_running) {
        pthread_mutex_lock(&g_lock);
        g_stopping = 1;
        pthread_cond_signal(&g_wake);
        pthread_mutex_unlock(&g_lock);
        pthread_join(g_thread, NULL);
        g_running = 0;
    }
    if (g_pcm) {
        if (g_alsa.pcm_drain) {
            g_alsa.pcm_drain(g_pcm);
        }
        g_alsa.pcm_close(g_pcm);
        g_pcm = NULL;
    }
    alsa_unload();
    g_ready = 0;
    bg_audio_queue_clear(&g_queue);
}

void audio_play(BgSound sound) {
    if (!g_ready || g_gain <= 0.0f || sound < 0 || sound >= BG_SOUND_COUNT) {
        return;
    }
    pthread_mutex_lock(&g_lock);
    if (!g_stopping && bg_audio_queue_push(&g_queue, (int)sound, g_gain, AUDIO_SAMPLES)) {
        pthread_cond_signal(&g_wake);
    }
    /* When the queue is full or too far behind the blip is dropped: a late
     * sound is worse than a missing one, and the frame never waits on the
     * device. */
    pthread_mutex_unlock(&g_lock);
}

#else

void audio_init(void) {
}

void audio_shutdown(void) {
}

void audio_play(BgSound sound) {
    (void)sound;
}

#endif
