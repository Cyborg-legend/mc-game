#include "audioqueue.h"

int bg_audio_queue_cap_frames(int rate, int max_ms) {
    if (rate <= 0 || max_ms <= 0) {
        return 0;
    }
    /* Whole milliseconds, so the cap is the same on every machine. */
    const long long frames = (long long)rate * (long long)max_ms / 1000ll;
    if (frames <= 0) {
        return 0;
    }
    if (frames > 0x7fffffffll) {
        return 0x7fffffff;
    }
    return (int)frames;
}

void bg_audio_queue_init(BgAudioQueue *queue, int cap_frames) {
    if (!queue) {
        return;
    }
    queue->head = 0;
    queue->count = 0;
    queue->cap_frames = cap_frames > 0 ? cap_frames : 0;
    queue->backlog_frames = 0;
}

int bg_audio_queue_push(BgAudioQueue *queue, int sound, float gain, int frames) {
    if (!queue || frames <= 0 || sound < 0) {
        return 0;
    }
    if (queue->count >= BG_AUDIO_QUEUE_SLOTS) {
        return 0;
    }
    /* The cap is checked before the slot count: a queue that would play this
     * blip too late is refused even when there is room to store it. */
    if (queue->cap_frames <= 0 || queue->backlog_frames + frames > queue->cap_frames) {
        return 0;
    }
    const int tail = (queue->head + queue->count) % BG_AUDIO_QUEUE_SLOTS;
    queue->jobs[tail].sound = sound;
    queue->jobs[tail].gain = gain;
    queue->jobs[tail].frames = frames;
    ++queue->count;
    queue->backlog_frames += frames;
    return 1;
}

int bg_audio_queue_pop(BgAudioQueue *queue, BgAudioJob *out) {
    if (!queue || !out || queue->count <= 0) {
        return 0;
    }
    *out = queue->jobs[queue->head];
    queue->head = (queue->head + 1) % BG_AUDIO_QUEUE_SLOTS;
    --queue->count;
    queue->backlog_frames -= out->frames;
    if (queue->backlog_frames < 0) {
        queue->backlog_frames = 0;
    }
    return 1;
}

void bg_audio_queue_clear(BgAudioQueue *queue) {
    if (!queue) {
        return;
    }
    queue->head = 0;
    queue->count = 0;
    queue->backlog_frames = 0;
}

int bg_audio_queue_count(const BgAudioQueue *queue) {
    return queue ? queue->count : 0;
}

int bg_audio_queue_backlog(const BgAudioQueue *queue) {
    return queue ? queue->backlog_frames : 0;
}

int bg_audio_queue_cap(const BgAudioQueue *queue) {
    return queue ? queue->cap_frames : 0;
}
