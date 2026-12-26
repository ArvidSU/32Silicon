// sdk: 10.6
// A playing AudioQueue from start to stop: priming, pausing and going on, what the queue's clock and its
// IsRunning property say at each step, buffers handed back by a reset and by both kinds of stop, and the
// errors of buffers, properties and formats. The buffers are silent. The answers are Mac OS X 10.7.5's.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { FRAMES = 4410 };

static AudioQueueRef queue;
static AudioQueueBufferRef buffers[4];
static volatile unsigned done, started, stopped;

static void returned(void *user, AudioQueueRef q, AudioQueueBufferRef b) { ++done; }

static void running_changed(void *user, AudioQueueRef q, AudioQueuePropertyID id)
{
    UInt32 running = 9, size = sizeof(running);
    AudioQueueGetProperty(q, id, &running, &size);
    if (running) ++started;
    else ++stopped;
}

static int is_running(void)
{
    UInt32 running = 9, size = sizeof(running);
    AudioQueueGetProperty(queue, kAudioQueueProperty_IsRunning, &running, &size);
    return (int)running;
}

static int now(double *samples)
{
    AudioTimeStamp time;
    memset(&time, 0, sizeof(time));
    int s = (int)AudioQueueGetCurrentTime(queue, NULL, &time, NULL);
    *samples = time.mSampleTime;
    return s;
}

static void clock_says(const char *when)
{
    double samples = -1;
    int s = now(&samples);
    printf("%s: running %d time %d%s\n", when, is_running(), s, samples < 0 ? " negative" : "");
}

static void enqueue_all(void)
{
    done = 0;
    for (int k = 0; k < 3; ++k) AudioQueueEnqueueBuffer(queue, buffers[k], 0, NULL);
}

static void wait_done(unsigned wanted)
{
    for (int k = 0; k < 200 && done < wanted; ++k) usleep(10000);
}

static void playing(void)
{
    clock_says("fresh");
    printf("fresh: pause %d stop %d reset %d flush %d\n", (int)AudioQueuePause(queue), (int)AudioQueueStop(queue, true),
           (int)AudioQueueReset(queue), (int)AudioQueueFlush(queue));
    printf("prime an empty queue: %d\n", (int)AudioQueuePrime(queue, 0, NULL));
    enqueue_all();
    printf("prime: %d\n", (int)AudioQueuePrime(queue, 1000, NULL));
    clock_says("primed");
    printf("start: %d running %d\n", (int)AudioQueueStart(queue, NULL), is_running());
    double first = -1, second = -1;
    for (int k = 0; k < 200 && (now(&first) || first <= 0); ++k) usleep(10000);
    usleep(30000);
    printf("time while playing: %d", now(&second));
    printf(" goes on %d\n", second > first);
    printf("start again: %d\n", (int)AudioQueueStart(queue, NULL));
    printf("pause: %d again %d running %d\n", (int)AudioQueuePause(queue), (int)AudioQueuePause(queue), is_running());
    usleep(30000);
    now(&first);
    usleep(50000);
    printf("time while paused: %d", now(&second));
    printf(" stands still %d\n", second == first);
    printf("go on: %d\n", (int)AudioQueueStart(queue, NULL));
    wait_done(3);
    printf("buffers returned %u, a drained queue is running %d\n", done, is_running());

    enqueue_all();
    printf("stop after the buffers: %d running %d\n", (int)AudioQueueStop(queue, false), is_running());
    for (int k = 0; k < 200 && !stopped; ++k) usleep(10000);
    printf("then: returned %u started %u stopped %u\n", done, started, stopped);
    clock_says("stopped");
    printf("stop again: %d\n", (int)AudioQueueStop(queue, true));

    enqueue_all();
    AudioQueueStart(queue, NULL);
    usleep(50000);
    printf("stop now: %d", (int)AudioQueueStop(queue, true));
    printf(" returned %u running %d\n", done, is_running());
    enqueue_all();
    printf("reset: %d", (int)AudioQueueReset(queue));
    wait_done(3);
    printf(" returned %u\n", done);
}

static void property(const char *name, AudioQueuePropertyID id)
{
    char value[256];
    UInt32 size = 999, large = sizeof(value), small = 1;
    int s = (int)AudioQueueGetPropertySize(queue, id, &size);
    if (s) size = 0;
    printf("%s: size %d %u, room for more", name, s, (unsigned)size);
    s = (int)AudioQueueGetProperty(queue, id, value, &large);
    printf(" %d %u, for less %d, set %d\n", s, s ? 0 : (unsigned)large, (int)AudioQueueGetProperty(queue, id, value, &small),
           (int)AudioQueueSetProperty(queue, id, value, 4));
}

static void errors(void)
{
    AudioQueueBufferRef b = buffers[3];
    b->mAudioDataByteSize = 0;
    printf("enqueue an empty buffer: %d\n", (int)AudioQueueEnqueueBuffer(queue, b, 0, NULL));
    property("is running", kAudioQueueProperty_IsRunning);
    property("sample rate", kAudioQueueDeviceProperty_SampleRate);
    property("channels", kAudioQueueDeviceProperty_NumberChannels);
    property("description", kAudioQueueProperty_StreamDescription);
    property("cookie", kAudioQueueProperty_MagicCookie);
    property("level", kAudioQueueProperty_CurrentLevelMeter);
    property("metering", kAudioQueueProperty_EnableLevelMetering);
    property("unknown", 'zzzz');
    Float32 value = -1;
    printf("unknown parameter: get %d set %d\n", (int)AudioQueueGetParameter(queue, 0, &value),
           (int)AudioQueueSetParameter(queue, 0, 1));
    printf("free: %d\n", (int)AudioQueueFreeBuffer(queue, b));
}

int main(void)
{
    AudioStreamBasicDescription format = {44100, kAudioFormatLinearPCM,
                                          kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 4, 1, 4, 2, 16, 0};
    printf("without a callback: %d\n", (int)AudioQueueNewOutput(&format, NULL, NULL, NULL, NULL, 0, &queue));
    AudioStreamBasicDescription unknown = format;
    unknown.mFormatID = 'zzzz';
    printf("an unknown format: %d\n", (int)AudioQueueNewOutput(&unknown, returned, NULL, NULL, NULL, 0, &queue));
    printf("new: %d\n", (int)AudioQueueNewOutput(&format, returned, NULL, NULL, NULL, 0, &queue));
    AudioQueueAddPropertyListener(queue, kAudioQueueProperty_IsRunning, running_changed, NULL);
    for (int k = 0; k < 4; ++k) {
        AudioQueueAllocateBuffer(queue, FRAMES * 4, &buffers[k]);
        memset(buffers[k]->mAudioData, 0, FRAMES * 4);
        buffers[k]->mAudioDataByteSize = FRAMES * 4;
    }
    playing();
    errors();
    printf("dispose: %d\n", (int)AudioQueueDispose(queue, true));
    return 0;
}
