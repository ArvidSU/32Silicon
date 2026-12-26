// A program that keeps only 4096 frames queued, in sixteen small buffers that it refills every 10 ms, as Source
// engine games do. The host must take a few buffers at a time, so that the queue never runs dry. The buffers are
// silent, so the test runs without muting or capture: both need a tap, which takes 4096 frames at once.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { FRAMES = 256, IN_FLIGHT = 16, BUFFERS = 128 };

static volatile unsigned done;

static void returned(void *user, AudioQueueRef q, AudioQueueBufferRef b) { ++done; }

int main(void)
{
    AudioStreamBasicDescription format = {44100, kAudioFormatLinearPCM, 12, 4, 1, 4, 2, 16, 0};
    AudioQueueRef queue;
    AudioQueueBufferRef buffers[BUFFERS];
    unsigned sent = 0, dry = 0;
    printf("new: %d\n", (int)AudioQueueNewOutput(&format, returned, NULL, NULL, NULL, 0, &queue));
    for (int k = 0; k < BUFFERS; ++k) {
        AudioQueueAllocateBuffer(queue, FRAMES * 4, &buffers[k]);
        buffers[k]->mAudioDataByteSize = FRAMES * 4;
        memset(buffers[k]->mAudioData, 0, FRAMES * 4);
    }
    for (; sent < IN_FLIGHT; ++sent) AudioQueueEnqueueBuffer(queue, buffers[sent], 0, NULL);
    printf("start: %d\n", (int)AudioQueueStart(queue, NULL));
    for (int k = 0; k < 300; ++k) {
        usleep(10000);
        unsigned back = done;
        if (back == sent) ++dry;
        for (; sent - back < IN_FLIGHT; ++sent) AudioQueueEnqueueBuffer(queue, buffers[sent % BUFFERS], 0, NULL);
    }
    printf("played: %s\n", done > 300 ? "yes" : "no");
    // a busy Mac may miss a refill or two; with a tap the queue is empty about ten times a second
    printf("kept filled: %s\n", dry < 5 ? "yes" : "no");
    AudioQueueDispose(queue, true);
    return 0;
}
