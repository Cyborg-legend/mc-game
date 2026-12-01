/* Headless check: the mixer's capped queue. A burst of sounds must not build a
 * backlog that plays seconds late, the oldest blip must be the next one heard,
 * each blip must keep the gain it was queued at, and the backlog must return to
 * zero as the queue drains. */
#include "audioqueue.h"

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

int main(void) {
    const int blip = 7350; /* BG_AUDIO_SAMPLES: a third of a second at 22050 Hz */

    /* --- the latency budget --- */
    expect(bg_audio_queue_cap_frames(22050, 400) == 8820, "400 ms at 22050 Hz is 8820 frames");
    expect(bg_audio_queue_cap_frames(48000, 500) == 24000, "half a second at 48 kHz");
    expect(bg_audio_queue_cap_frames(22050, 1000) == 22050, "a second is the sample rate");
    expect(bg_audio_queue_cap_frames(22050, 0) == 0, "a zero budget holds nothing");
    expect(bg_audio_queue_cap_frames(22050, -5) == 0, "a negative budget holds nothing");
    expect(bg_audio_queue_cap_frames(0, 400) == 0, "a zero rate has no frames");
    expect(bg_audio_queue_cap_frames(-22050, 400) == 0, "a negative rate has no frames");
    expect(bg_audio_queue_cap_frames(22050, 100000) > 0, "a huge budget stays positive");

    /* --- an empty queue --- */
    BgAudioQueue queue;
    bg_audio_queue_init(&queue, bg_audio_queue_cap_frames(22050, 400));
    expect(bg_audio_queue_count(&queue) == 0, "a fresh queue is empty");
    expect(bg_audio_queue_backlog(&queue) == 0, "a fresh queue has no backlog");
    expect(bg_audio_queue_cap(&queue) == 8820, "the queue keeps its cap");
    BgAudioJob job;
    expect(bg_audio_queue_pop(&queue, &job) == 0, "popping an empty queue does nothing");

    /* --- one waiting blip is allowed, a second one is not --- */
    expect(bg_audio_queue_push(&queue, 1, 0.5f, blip) == 1, "one blip fits the budget");
    expect(bg_audio_queue_count(&queue) == 1, "the blip is waiting");
    expect(bg_audio_queue_backlog(&queue) == blip, "the backlog is one blip");
    expect(bg_audio_queue_push(&queue, 2, 0.5f, blip) == 0, "a second blip would play late");
    expect(bg_audio_queue_count(&queue) == 1, "the refused blip was not stored");
    expect(bg_audio_queue_backlog(&queue) == blip, "the refused blip added no backlog");

    /* --- a burst cannot pile up --- */
    for (int i = 0; i < 20; ++i) {
        (void)bg_audio_queue_push(&queue, 3, 1.0f, blip);
    }
    expect(bg_audio_queue_count(&queue) == 1, "twenty spammed sounds still leave one waiting");
    expect(bg_audio_queue_backlog(&queue) <= bg_audio_queue_cap(&queue),
           "the backlog never passes the cap");

    /* --- what comes out is what went in, oldest first --- */
    bg_audio_queue_clear(&queue);
    expect(bg_audio_queue_push(&queue, 4, 0.25f, 1000) == 1, "first of three");
    expect(bg_audio_queue_push(&queue, 5, 0.50f, 1000) == 1, "second of three");
    expect(bg_audio_queue_push(&queue, 6, 1.00f, 1000) == 1, "third of three");
    expect(bg_audio_queue_backlog(&queue) == 3000, "three thousand frames are waiting");
    expect(bg_audio_queue_pop(&queue, &job) == 1, "the oldest blip comes out first");
    expect(job.sound == 4, "oldest sound id");
    expect(job.frames == 1000, "oldest frame count");
    expect(job.gain > 0.24f && job.gain < 0.26f, "the first blip kept its own gain");
    expect(bg_audio_queue_backlog(&queue) == 2000, "the backlog shrinks by what was taken");
    expect(bg_audio_queue_pop(&queue, &job) == 1 && job.sound == 5, "then the second");
    expect(job.gain > 0.49f && job.gain < 0.51f, "the second kept its gain too");
    expect(bg_audio_queue_backlog(&queue) == 1000, "two thousand frames became one");
    expect(bg_audio_queue_pop(&queue, &job) == 1 && job.sound == 6, "then the third");
    expect(bg_audio_queue_pop(&queue, &job) == 0, "and then it is empty");
    expect(bg_audio_queue_backlog(&queue) == 0, "a drained queue has no backlog");

    /* --- the cap is exact, not a slot count --- */
    bg_audio_queue_init(&queue, blip * 2);
    expect(bg_audio_queue_push(&queue, 0, 1.0f, blip) == 1, "exactly half the cap fits");
    expect(bg_audio_queue_push(&queue, 1, 1.0f, blip) == 1, "exactly the cap fits");
    expect(bg_audio_queue_push(&queue, 2, 1.0f, blip) == 0, "one frame past the cap is refused");
    expect(bg_audio_queue_backlog(&queue) == blip * 2, "the backlog is exactly at the cap");

    /* --- the slot count is a second, independent limit --- */
    bg_audio_queue_init(&queue, blip * 1000);
    int taken = 0;
    for (int i = 0; i < BG_AUDIO_QUEUE_SLOTS; ++i) {
        if (bg_audio_queue_push(&queue, i, 1.0f, 1)) {
            ++taken;
        }
    }
    expect(taken == BG_AUDIO_QUEUE_SLOTS, "every slot can be filled");
    expect(bg_audio_queue_push(&queue, 99, 1.0f, 1) == 0, "a full queue drops the blip");
    expect(bg_audio_queue_count(&queue) == BG_AUDIO_QUEUE_SLOTS, "the full queue did not change");

    /* --- nonsense in, refusal out --- */
    bg_audio_queue_init(&queue, blip);
    expect(bg_audio_queue_push(NULL, 0, 1.0f, blip) == 0, "no queue takes nothing");
    expect(bg_audio_queue_push(&queue, -1, 1.0f, blip) == 0, "a negative sound is refused");
    expect(bg_audio_queue_push(&queue, 0, 1.0f, 0) == 0, "zero frames is refused");
    expect(bg_audio_queue_push(&queue, 0, 1.0f, -blip) == 0, "negative frames is refused");
    expect(bg_audio_queue_count(&queue) == 0, "none of that was stored");
    expect(bg_audio_queue_pop(&queue, NULL) == 0, "no destination, no pop");
    expect(bg_audio_queue_pop(NULL, &job) == 0, "no queue, no pop");

    /* --- a zero cap is silence, never an unbounded queue --- */
    bg_audio_queue_init(&queue, 0);
    expect(bg_audio_queue_cap(&queue) == 0, "a zero cap stays zero");
    expect(bg_audio_queue_push(&queue, 0, 1.0f, blip) == 0, "a zero cap accepts nothing");
    bg_audio_queue_init(&queue, -5000);
    expect(bg_audio_queue_cap(&queue) == 0, "a negative cap becomes zero");

    /* --- clearing drops the backlog, not just the entries --- */
    bg_audio_queue_init(&queue, blip * 4);
    (void)bg_audio_queue_push(&queue, 0, 1.0f, blip);
    (void)bg_audio_queue_push(&queue, 1, 1.0f, blip);
    bg_audio_queue_clear(&queue);
    expect(bg_audio_queue_count(&queue) == 0, "clear empties the queue");
    expect(bg_audio_queue_backlog(&queue) == 0, "clear empties the backlog");
    expect(bg_audio_queue_push(&queue, 2, 1.0f, blip) == 1, "and the queue still works after");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
