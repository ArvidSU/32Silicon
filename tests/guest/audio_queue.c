// sdk: 10.6
// AudioQueue output in offline rendering mode (buffers, callbacks on a run loop and on a dispatch
// queue, parameters, properties, listeners, timelines, trimming and packet descriptions). The i386-only part plays
// a queue through the device, muted, and reads the capture statistics, and records from an input
// queue fed by S32_SOUND_INPUT naming a file this program writes; its expected values follow from
// the file's samples and AudioQueue.h.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <dispatch/dispatch.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#if defined(__i386__)
#include "audio_check.h"
#endif

static const AudioStreamBasicDescription stereo = {
    44100, kAudioFormatLinearPCM, kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked, 8, 1, 8, 2, 32, 0};

static unsigned done_buffers, wrong_user;
static AudioQueueRef current;

static void fill_sine(AudioQueueBufferRef b, unsigned frames, double amplitude, unsigned *phase)
{
    float *p = b->mAudioData;
    for (unsigned i = 0; i < frames; ++i, ++*phase) {
        float v = (float)(amplitude * sin(2 * M_PI * 440.0 * *phase / 44100.0));
        p[2 * i] = v;
        p[2 * i + 1] = -v;
    }
    b->mAudioDataByteSize = frames * 8;
}

static void output_done(void *user, AudioQueueRef q, AudioQueueBufferRef b)
{
    if (user != (void *)0x600d || q != current) ++wrong_user;
    ++done_buffers;
}

static unsigned running_changes;

static void running_listener(void *user, AudioQueueRef q, AudioQueuePropertyID id)
{
    if (user == (void *)0x1157 && id == kAudioQueueProperty_IsRunning) ++running_changes;
}

static double render(AudioQueueRef q, AudioQueueBufferRef cap, AudioTimeStamp *ts, unsigned blocks, UInt32 *bytes)
{
    double peak = 0;
    for (unsigned k = 0; k < blocks; ++k) {
        if (AudioQueueOfflineRender(q, ts, cap, 1024)) return -1;
        const float *o = cap->mAudioData;
        for (UInt32 i = 0; i < cap->mAudioDataByteSize / 4; ++i)
            if (fabs(o[i]) > peak) peak = fabs(o[i]);
        ts->mSampleTime += 1024;
        *bytes = cap->mAudioDataByteSize;
    }
    return peak;
}

static void offline(void)
{
    AudioQueueRef q = NULL;
    OSStatus s = AudioQueueNewOutput(&stereo, output_done, (void *)0x600d, CFRunLoopGetCurrent(), kCFRunLoopCommonModes,
                                     0, &q);
    current = q;
    printf("new output: %d\n", (int)s);
    AudioChannelLayout layout = {kAudioChannelLayoutTag_Stereo, 0, 0};
    printf("offline format: %d\n", (int)AudioQueueSetOfflineRenderFormat(q, &stereo, &layout));
    AudioQueueBufferRef b[3];
    unsigned phase = 0;
    for (int k = 0; k < 3; ++k) {
        s = AudioQueueAllocateBuffer(q, 4096 * 8, &b[k]);
        if (k == 0)
            printf("allocate: %d capacity %u data %s pd capacity %u\n", (int)s, (unsigned)b[k]->mAudioDataBytesCapacity,
                   b[k]->mAudioData ? "set" : "null", (unsigned)b[k]->mPacketDescriptionCapacity);
        fill_sine(b[k], 4096, 0.5, &phase);
    }
    printf("enqueue: %d\n", (int)AudioQueueEnqueueBuffer(q, b[0], 0, NULL));
    AudioQueueEnqueueBuffer(q, b[1], 0, NULL);
    AudioQueueEnqueueBuffer(q, b[2], 0, NULL);
    printf("listener: %d\n", (int)AudioQueueAddPropertyListener(q, kAudioQueueProperty_IsRunning, running_listener,
                                                                  (void *)0x1157));
    Float32 volume = -1;
    printf("get volume: %d %.2f\n", (int)AudioQueueGetParameter(q, kAudioQueueParam_Volume, &volume), volume);
    printf("start: %d\n", (int)AudioQueueStart(q, NULL));
    AudioQueueBufferRef cap;
    AudioQueueAllocateBuffer(q, 1024 * 8, &cap);
    AudioTimeStamp ts;
    memset(&ts, 0, sizeof(ts));
    ts.mFlags = kAudioTimeStampSampleTimeValid;
    printf("render 0: %d\n", (int)AudioQueueOfflineRender(q, &ts, cap, 0));
    UInt32 bytes = 0;
    double peak = render(q, cap, &ts, 4, &bytes);
    printf("rendered peak %.3f bytes %u\n", peak, (unsigned)bytes);
    const float *o = cap->mAudioData;
    printf("second channel inverted: %s\n", o[20] == -o[21] && o[20] != 0 ? "yes" : "no");
    printf("set volume: %d\n", (int)AudioQueueSetParameter(q, kAudioQueueParam_Volume, 0.5f));
    render(q, cap, &ts, 1, &bytes);
    peak = render(q, cap, &ts, 3, &bytes);
    printf("rendered peak after volume %.2f\n", peak);
    render(q, cap, &ts, 6, &bytes);
    for (int k = 0; k < 100 && done_buffers < 3; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
    printf("buffers done %u wrong %u\n", done_buffers, wrong_user);
    AudioTimeStamp now = {0};
    Boolean disc = 9;
    s = AudioQueueGetCurrentTime(q, NULL, &now, &disc);
    printf("current time: %d sample %.0f discontinuity %d\n", (int)s, now.mSampleTime, disc);
    AudioQueueTimelineRef tl = NULL;
    printf("timeline: %d\n", (int)AudioQueueCreateTimeline(q, &tl));
    disc = 9;
    s = AudioQueueGetCurrentTime(q, tl, &now, &disc);
    printf("timeline time: %d discontinuity %d\n", (int)s, disc);
    printf("dispose timeline: %d\n", (int)AudioQueueDisposeTimeline(q, tl));
    AudioStreamBasicDescription f;
    UInt32 size = sizeof(f);
    s = AudioQueueGetProperty(q, kAudioQueueProperty_StreamDescription, &f, &size);
    printf("stream description: %d size %u rate %.0f channels %u\n", (int)s, (unsigned)size, f.mSampleRate,
           (unsigned)f.mChannelsPerFrame);
    UInt32 running = 9;
    size = sizeof(running);
    printf("is running: %d %u\n", (int)AudioQueueGetProperty(q, kAudioQueueProperty_IsRunning, &running, &size),
           (unsigned)running);
    size = 0;
    printf("current device size: %d %u\n", (int)AudioQueueGetPropertySize(q, kAudioQueueProperty_CurrentDevice, &size),
           (unsigned)size);
    UInt32 one = 1;
    printf("metering: %d\n",
           (int)AudioQueueSetProperty(q, kAudioQueueProperty_EnableLevelMetering, &one, sizeof(one)));
    size = 0;
    printf("meter size: %d %u\n", (int)AudioQueueGetPropertySize(q, kAudioQueueProperty_CurrentLevelMeter, &size),
           (unsigned)size);
    printf("bogus property: %d\n", (int)AudioQueueGetPropertySize(q, 'bogs', &size));
    printf("free a queued buffer: %d\n", (int)AudioQueueFreeBuffer(q, cap) == 0 ? 0 : 1);
    printf("stop: %d\n", (int)AudioQueueStop(q, true));
    for (int k = 0; k < 10 && running_changes < 2; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
    printf("running changes: %u\n", running_changes);
    printf("remove listener: %d\n",
           (int)AudioQueueRemovePropertyListener(q, kAudioQueueProperty_IsRunning, running_listener, (void *)0x1157));
    printf("dispose: %d\n", (int)AudioQueueDispose(q, true));
}

static void trimmed(void)
{
    AudioQueueRef q = NULL;
    AudioQueueNewOutput(&stereo, output_done, (void *)0x600d, NULL, NULL, 0, &q);
    AudioQueueBufferRef b, cap;
    AudioQueueAllocateBuffer(q, 2048 * 8, &b);
    float *p = b->mAudioData;
    for (int i = 0; i < 2048; ++i) p[2 * i] = p[2 * i + 1] = i < 100 ? 0.9f : 0.25f;
    b->mAudioDataByteSize = 2048 * 8;
    AudioQueueSetOfflineRenderFormat(q, &stereo, NULL);
    AudioQueueParameterEvent half = {kAudioQueueParam_Volume, 1.0f};
    AudioTimeStamp actual;
    memset(&actual, 0, sizeof(actual));
    OSStatus s = AudioQueueEnqueueBufferWithParameters(q, b, 0, NULL, 100, 0, 1, &half, NULL, &actual);
    printf("enqueue with parameters: %d\n", (int)s);
    AudioQueueStart(q, NULL);
    AudioQueueAllocateBuffer(q, 1024 * 8, &cap);
    AudioTimeStamp ts;
    memset(&ts, 0, sizeof(ts));
    ts.mFlags = kAudioTimeStampSampleTimeValid;
    AudioQueueOfflineRender(q, &ts, cap, 0);
    UInt32 bytes = 0;
    double peak = render(q, cap, &ts, 1, &bytes);
    printf("trimmed peak %.3f\n", peak);
    AudioQueueStop(q, true);
    AudioQueueDispose(q, true);

    AudioStreamBasicDescription ima4 = {44100, kAudioFormatAppleIMA4, 0, 34, 64, 0, 1, 0, 0};
    s = AudioQueueNewOutput(&ima4, output_done, (void *)0x600d, NULL, NULL, 0, &q);
    printf("ima4 queue: %d\n", (int)s);
    AudioStreamBasicDescription mono = {44100, kAudioFormatLinearPCM,
                                        kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 2, 1, 2, 1, 16, 0};
    AudioQueueSetOfflineRenderFormat(q, &mono, NULL);
    AudioQueueBufferRef pb;
    s = AudioQueueAllocateBufferWithPacketDescriptions(q, 34 * 40, 40, &pb);
    printf("allocate with descriptions: %d capacity %u descriptions %s\n", (int)s, (unsigned)pb->mPacketDescriptionCapacity,
           pb->mPacketDescriptions ? "set" : "null");
    unsigned char *d = pb->mAudioData;
    for (int k = 0; k < 40; ++k) {
        d[34 * k] = 0;
        d[34 * k + 1] = 0x20;
        for (int j = 0; j < 32; ++j) d[34 * k + 2 + j] = (unsigned char)(0x17 + j * 11);
        pb->mPacketDescriptions[k].mStartOffset = 34 * k;
        pb->mPacketDescriptions[k].mVariableFramesInPacket = 0;
        pb->mPacketDescriptions[k].mDataByteSize = 34;
    }
    pb->mAudioDataByteSize = 34 * 40;
    pb->mPacketDescriptionCount = 40;
    printf("enqueue described packets: %d\n", (int)AudioQueueEnqueueBuffer(q, pb, 0, NULL));
    AudioQueueStart(q, NULL);
    AudioQueueAllocateBuffer(q, 1024 * 2, &cap);
    memset(&ts, 0, sizeof(ts));
    ts.mFlags = kAudioTimeStampSampleTimeValid;
    AudioQueueOfflineRender(q, &ts, cap, 0);
    int nonzero = 0;
    for (int k = 0; k < 3; ++k) {
        s = AudioQueueOfflineRender(q, &ts, cap, 1024);
        ts.mSampleTime += 1024;
        const SInt16 *pcm = cap->mAudioData;
        for (UInt32 i = 0; i < cap->mAudioDataByteSize / 2; ++i) nonzero += pcm[i] != 0;
    }
    printf("decoded render: %d bytes %u nonzero %s\n", (int)s, (unsigned)cap->mAudioDataByteSize, nonzero ? "yes" : "no");
    UInt32 prepared = 0;
    AudioQueueStop(q, true);
    AudioQueueDispose(q, true);
    (void)prepared;
}

static void dispatched(void)
{
    dispatch_queue_t callbacks = dispatch_queue_create("aq", NULL);
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    __block unsigned seen = 0;
    __block AudioQueueRef expected = NULL;
    __block int same_queue = 0;
    AudioQueueRef q = NULL;
    OSStatus s = AudioQueueNewOutputWithDispatchQueue(&q, &stereo, 0, callbacks, ^(AudioQueueRef inAQ, AudioQueueBufferRef b) {
        same_queue = inAQ == expected;
        ++seen;
        dispatch_semaphore_signal(done);
    });
    expected = q;
    printf("dispatch queue output: %d\n", (int)s);
    AudioQueueBufferRef b, cap;
    unsigned phase = 0;
    AudioQueueSetOfflineRenderFormat(q, &stereo, NULL);
    AudioQueueAllocateBuffer(q, 1024 * 8, &b);
    fill_sine(b, 1024, 0.3, &phase);
    AudioQueueEnqueueBuffer(q, b, 0, NULL);
    AudioQueueStart(q, NULL);
    AudioQueueAllocateBuffer(q, 1024 * 8, &cap);
    AudioTimeStamp ts;
    memset(&ts, 0, sizeof(ts));
    ts.mFlags = kAudioTimeStampSampleTimeValid;
    AudioQueueOfflineRender(q, &ts, cap, 0);
    UInt32 bytes;
    double peak = render(q, cap, &ts, 2, &bytes);
    long timed_out = dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 2000000000LL));
    printf("dispatch callback %s same queue %s timed out %s peak %.2f\n", seen ? "yes" : "no", same_queue ? "yes" : "no",
           timed_out ? "yes" : "no", peak);
    AudioQueueStop(q, true);
    AudioQueueDispose(q, true);
}

#if defined(__i386__)
static unsigned played;

static void replay(void *user, AudioQueueRef q, AudioQueueBufferRef b)
{
    unsigned *phase = user;
    fill_sine(b, 4096, 0.25, phase);
    AudioQueueEnqueueBuffer(q, b, 0, NULL);
    ++played;
}

static void device(void)
{
    if (!audio_check_muted()) return;
    static unsigned phase;
    AudioQueueRef q = NULL;
    OSStatus s = AudioQueueNewOutput(&stereo, replay, &phase, NULL, NULL, 0, &q);
    printf("device queue: %d\n", (int)s);
    for (int k = 0; k < 3; ++k) {
        AudioQueueBufferRef b;
        AudioQueueAllocateBuffer(q, 4096 * 8, &b);
        fill_sine(b, 4096, 0.25, &phase);
        AudioQueueEnqueueBuffer(q, b, 0, NULL);
    }
    printf("device start: %d\n", (int)AudioQueueStart(q, NULL));
    usleep(700000);
    printf("device stop: %d\n", (int)AudioQueueStop(q, true));
    printf("device buffers recycled: %s\n", played >= 3 ? "yes" : "no");
    AudioQueueDispose(q, true);
    audio_check_taps("device queue");
}

static unsigned recorded, record_wrong;
static SInt16 first_samples[4];
static double last_sample_time = -1;

static void record(void *user, AudioQueueRef q, AudioQueueBufferRef b, const AudioTimeStamp *t, UInt32 n,
                   const AudioStreamPacketDescription *d)
{
    if (user != (void *)0x5ec || b->mAudioDataByteSize != 2048 || !t || !(t->mFlags & kAudioTimeStampSampleTimeValid))
        ++record_wrong;
    if (recorded == 0) memcpy(first_samples, b->mAudioData, sizeof(first_samples));
    if (t) {
        if (t->mSampleTime <= last_sample_time) ++record_wrong;
        last_sample_time = t->mSampleTime;
    }
    ++recorded;
    AudioQueueEnqueueBuffer(q, b, 0, NULL);
}

static void input(void)
{
    AudioStreamBasicDescription mono = {22050, kAudioFormatLinearPCM,
                                        kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 2, 1, 2, 1, 16, 0};
    AudioQueueRef q = NULL;
    unsetenv("S32_SOUND_INPUT");
    printf("input without a device: %d\n", (int)AudioQueueNewInput(&mono, record, (void *)0x5ec, NULL, NULL, 0, &q));
    char path[1100];
    snprintf(path, sizeof(path), "%s/voice.wav", getenv("HOME"));
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    AudioFileID file;
    AudioFileCreateWithURL(url, kAudioFileWAVEType, &mono, kAudioFileFlags_EraseFile, &file);
    static SInt16 samples[22050];
    for (int i = 0; i < 22050; ++i) samples[i] = (SInt16)(1000 + i % 500);
    UInt32 packets = 22050;
    AudioFileWritePackets(file, false, sizeof(samples), NULL, 0, &packets, samples);
    AudioFileClose(file);
    CFRelease(url);
    setenv("S32_SOUND_INPUT", path, 1);
    OSStatus s = AudioQueueNewInput(&mono, record, (void *)0x5ec, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode, 0, &q);
    printf("input from a file: %d\n", (int)s);
    if (s) return;
    CFStringRef device = NULL;
    UInt32 size = sizeof(device);
    s = AudioQueueGetProperty(q, kAudioQueueProperty_CurrentDevice, &device, &size);
    char name[64] = "";
    if (device) CFStringGetCString(device, name, sizeof(name), kCFStringEncodingUTF8);
    printf("input device: %d size %u \"%s\"\n", (int)s, (unsigned)size, name);
    Float64 rate = 0;
    size = sizeof(rate);
    AudioQueueGetProperty(q, kAudioQueueDeviceProperty_SampleRate, &rate, &size);
    printf("input device rate: %.0f\n", rate);
    UInt32 one = 1;
    AudioQueueSetProperty(q, kAudioQueueProperty_EnableLevelMetering, &one, 4);
    for (int k = 0; k < 3; ++k) {
        AudioQueueBufferRef b;
        AudioQueueAllocateBuffer(q, 2048, &b);
        AudioQueueEnqueueBuffer(q, b, 0, NULL);
    }
    printf("input start: %d\n", (int)AudioQueueStart(q, NULL));
    for (int k = 0; k < 40 && recorded < 4; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    printf("recorded %s wrong %u first %d %d %d\n", recorded >= 4 ? "yes" : "no", record_wrong, first_samples[0],
           first_samples[1], first_samples[2]);
    AudioQueueLevelMeterState meter = {0, 0};
    size = sizeof(meter);
    s = AudioQueueGetProperty(q, kAudioQueueProperty_CurrentLevelMeter, &meter, &size);
    printf("input meter: %d size %u peak above 0.03 %s\n", (int)s, (unsigned)size, meter.mPeakPower > 0.03 ? "yes" : "no");
    AudioTimeStamp now;
    Boolean disc = 9;
    s = AudioQueueGetCurrentTime(q, NULL, &now, &disc);
    printf("input time: %d advancing %s\n", (int)s, now.mSampleTime > 0 ? "yes" : "no");
    printf("input stop: %d\n", (int)AudioQueueStop(q, true));
    printf("input dispose: %d\n", (int)AudioQueueDispose(q, true));
    unsetenv("S32_SOUND_INPUT");
}
#endif

int main(void)
{
    offline();
    trimmed();
    dispatched();
#if defined(__i386__)
    device();
    input();
#endif
    return 0;
}
