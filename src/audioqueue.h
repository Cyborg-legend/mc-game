#ifndef BLOCKFORGE_C_AUDIOQUEUE_H
#define BLOCKFORGE_C_AUDIOQUEUE_H

/* The blips waiting for the mixer thread. A blocking device write can take a
 * third of a second, so a frame must never wait on it; but a queue that only
 * counts entries can still run seconds behind after a burst of sounds. This one
 * is capped by how much audio is already waiting, measured in frames, so what
 * the player hears stays close to the moment they caused it.
 *
 * Nothing here touches a device, a thread or a clock: it is a ring of integers
 * and floats, so the headless `audioqueue` check covers all of it. */

#define BG_AUDIO_QUEUE_SLOTS 16

typedef struct {
    int sound;
    float gain;
    int frames;
} BgAudioJob;

typedef struct {
    BgAudioJob jobs[BG_AUDIO_QUEUE_SLOTS];
    int head;
    int count;
    int cap_frames;     /* most audio allowed to be waiting at once */
    int backlog_frames; /* frames already queued behind the device */
} BgAudioQueue;

/* Frames that fit in `max_ms` of audio at `rate`. 0 for a nonsense budget, so
 * a bad setting cannot turn into an unbounded queue. */
int bg_audio_queue_cap_frames(int rate, int max_ms);

/* An empty queue that accepts at most `cap_frames` of waiting audio. A cap of
 * zero or less accepts nothing, which is silent rather than unbounded. */
void bg_audio_queue_init(BgAudioQueue *queue, int cap_frames);

/* Queues one blip. Returns 1 when taken and 0 when dropped: no queue, nothing
 * to play, every slot busy, or the blip would push the backlog past the cap.
 * It is the newest blip that is dropped, because the sounds already waiting are
 * the ones closest to their own moment. */
int bg_audio_queue_push(BgAudioQueue *queue, int sound, float gain, int frames);

/* Takes the oldest blip into `out`. Returns 1 when there was one. */
int bg_audio_queue_pop(BgAudioQueue *queue, BgAudioJob *out);

/* Forgets everything waiting, e.g. when the device is closing. */
void bg_audio_queue_clear(BgAudioQueue *queue);

int bg_audio_queue_count(const BgAudioQueue *queue);
int bg_audio_queue_backlog(const BgAudioQueue *queue);
int bg_audio_queue_cap(const BgAudioQueue *queue);

#endif /* BLOCKFORGE_C_AUDIOQUEUE_H */
