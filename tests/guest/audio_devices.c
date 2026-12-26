// sdk: 10.6
// The audio device of the HAL: who may be added as an IO procedure and what the errors are, its clock,
// property listeners of the hardware, device and object kinds (which are told of a change, how often and
// with which client data), and setting properties, among them the ones that cannot be set. The changes
// are to this program's own buffer size, which is put back. Nothing is played. The answers are Mac OS X
// 10.7.5's.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreAudio/CoreAudio.h>
#include <CoreAudio/HostTime.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static AudioDeviceID device;

static const char *result(OSStatus s)
{
    static char text[8][16];
    static unsigned next;
    char *t = text[next++ % 8];
    unsigned u = (unsigned)s;
    if (s > 0x20202020) snprintf(t, 16, "'%c%c%c%c'", u >> 24, u >> 16 & 255, u >> 8 & 255, u & 255);
    else snprintf(t, 16, "%d", (int)s);
    return t;
}

static volatile unsigned first_calls, second_calls;
static volatile int inputs, dirty, in_order = 1;
static double last_time;

static OSStatus first(AudioDeviceID d, const AudioTimeStamp *now, const AudioBufferList *in, const AudioTimeStamp *in_time,
                      AudioBufferList *out, const AudioTimeStamp *out_time, void *client)
{
    const float *samples = out->mBuffers[0].mData;
    UInt32 count = out->mBuffers[0].mDataByteSize / 4;
    for (UInt32 k = 0; k < count; ++k) dirty |= samples[k] != 0;
    double step = out_time->mSampleTime - last_time;
    if (first_calls && step * out->mBuffers[0].mNumberChannels < count) in_order = 0;
    last_time = out_time->mSampleTime;
    if (out_time->mHostTime <= now->mHostTime) in_order = 0;
    inputs = in ? (int)in->mNumberBuffers : -1;
    ++first_calls;
    return noErr;
}

static OSStatus second(AudioDeviceID d, const AudioTimeStamp *now, const AudioBufferList *in, const AudioTimeStamp *in_time,
                       AudioBufferList *out, const AudioTimeStamp *out_time, void *client)
{
    ++second_calls;
    return noErr;
}

static int running(void)
{
    UInt32 value = 9, size = sizeof(value);
    AudioDeviceGetProperty(device, 0, false, kAudioDevicePropertyDeviceIsRunning, &size, &value);
    return (int)value;
}

static void procedures(void)
{
    printf("unknown procedure: start %s stop %s remove %s\n", result(AudioDeviceStart(device, first)),
           result(AudioDeviceStop(device, first)), result(AudioDeviceRemoveIOProc(device, first)));
    printf("add %s again %s none %s, to no device %s\n", result(AudioDeviceAddIOProc(device, first, NULL)),
           result(AudioDeviceAddIOProc(device, first, (void *)1)), result(AudioDeviceAddIOProc(device, NULL, NULL)),
           result(AudioDeviceAddIOProc(99999, first, NULL)));
    AudioTimeStamp now;
    memset(&now, 0, sizeof(now));
    printf("time of a stopped device: %s\n", result(AudioDeviceGetCurrentTime(device, &now)));
    printf("start %s", result(AudioDeviceStart(device, first)));
    printf(" running %d, again %s, stop %s", running(), result(AudioDeviceStart(device, first)),
           result(AudioDeviceStop(device, first)));
    printf(" running %d, again %s\n", running(), result(AudioDeviceStop(device, first)));
    AudioDeviceAddIOProc(device, second, NULL);
    AudioDeviceStart(device, first);
    AudioDeviceStart(device, second);
    for (int k = 0; k < 200 && (first_calls < 5 || second_calls < 5); ++k) usleep(10000);
    printf("both run %d, buffers start silent %d, input buffers %d, times in order %d\n",
           first_calls >= 5 && second_calls >= 5, !dirty, inputs, in_order);
    printf("time: %s", result(AudioDeviceGetCurrentTime(device, &now)));
    printf(" flags %x\n", (unsigned)now.mFlags);
    AudioTimeStamp later = now, host;
    later.mSampleTime += 48000;
    later.mFlags = kAudioTimeStampSampleTimeValid;
    memset(&host, 0, sizeof(host));
    host.mFlags = kAudioTimeStampHostTimeValid;
    printf("translate a sample time: %s", result(AudioDeviceTranslateTime(device, &later, &host)));
    printf(" flags %x later %d\n", (unsigned)host.mFlags, host.mHostTime > now.mHostTime);
    printf("stop one %s", result(AudioDeviceStop(device, first)));
    usleep(50000);
    unsigned a = first_calls, b = second_calls;
    usleep(100000);
    printf(", it goes on %d, the other %d, running %d\n", first_calls != a, second_calls != b, running());
    printf("remove the running one %s", result(AudioDeviceRemoveIOProc(device, second)));
    usleep(50000);
    printf(" running %d, the other %s\n", running(), result(AudioDeviceRemoveIOProc(device, first)));
    AudioDeviceIOProcID id = NULL, other = NULL;
    printf("procedure id: %s", result(AudioDeviceCreateIOProcID(device, first, NULL, &id)));
    printf(" set %d, the same again %s\n", id != NULL, result(AudioDeviceCreateIOProcID(device, first, NULL, &other)));
    printf("start %s stop %s destroy %s, again %s\n", result(AudioDeviceStart(device, id)),
           result(AudioDeviceStop(device, id)), result(AudioDeviceDestroyIOProcID(device, id)),
           result(AudioDeviceDestroyIOProcID(device, id)));
    printf("the device alone: start %s", result(AudioDeviceStart(device, NULL)));
    printf(" running %d stop %s", running(), result(AudioDeviceStop(device, NULL)));
    printf(" running %d\n", running());
}

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static char heard[2048];
static volatile unsigned heard_count;

static void hear(const char *who, long client, UInt32 id, const char *where)
{
    pthread_mutex_lock(&lock);
    if (id == kAudioDevicePropertyBufferFrameSize) {
        size_t used = strlen(heard);
        snprintf(heard + used, sizeof(heard) - used, " %s(%ld%s)", who, client, where);
        ++heard_count;
    }
    pthread_mutex_unlock(&lock);
}

static OSStatus hardware_listener(AudioHardwarePropertyID id, void *client) { return noErr; }

static OSStatus listener_a(AudioDeviceID d, UInt32 channel, Boolean input, AudioDevicePropertyID id, void *client)
{
    hear("a", (long)client, id, input ? " input" : "");
    return noErr;
}

static OSStatus listener_b(AudioDeviceID d, UInt32 channel, Boolean input, AudioDevicePropertyID id, void *client)
{
    hear("b", (long)client, id, input ? " input" : "");
    return noErr;
}

static OSStatus listener_o(AudioObjectID o, UInt32 count, const AudioObjectPropertyAddress *addresses, void *client)
{
    for (UInt32 k = 0; k < count; ++k) hear("o", (long)client, addresses[k].mSelector, "");
    return noErr;
}

static void change(const char *when, unsigned expected)
{
    static const UInt32 sizes[2] = {256, 320};
    static int turn;
    pthread_mutex_lock(&lock);
    heard[0] = 0;
    heard_count = 0;
    pthread_mutex_unlock(&lock);
    turn ^= 1;
    OSStatus s = AudioDeviceSetProperty(device, NULL, 0, false, kAudioDevicePropertyBufferFrameSize, 4, &sizes[turn]);
    for (int k = 0; k < 100 && heard_count < expected; ++k) usleep(10000);
    usleep(50000);
    UInt32 now = 0, size = sizeof(now);
    AudioDeviceGetProperty(device, 0, false, kAudioDevicePropertyBufferFrameSize, &size, &now);
    pthread_mutex_lock(&lock);
    printf("%s: %s took %d, heard%s\n", when, result(s), now == sizes[turn], heard_count ? heard : " nothing");
    pthread_mutex_unlock(&lock);
}

static void listeners(void)
{
    enum { SIZE = kAudioDevicePropertyBufferFrameSize, OUTPUT = kAudioHardwarePropertyDefaultOutputDevice };
    printf("hardware listener: add %s again %s unknown %s, remove %s again %s\n",
           result(AudioHardwareAddPropertyListener(OUTPUT, hardware_listener, NULL)),
           result(AudioHardwareAddPropertyListener(OUTPUT, hardware_listener, NULL)),
           result(AudioHardwareAddPropertyListener('zzzz', hardware_listener, NULL)),
           result(AudioHardwareRemovePropertyListener(OUTPUT, hardware_listener)),
           result(AudioHardwareRemovePropertyListener(OUTPUT, hardware_listener)));
    printf("device listener: add %s again %s another %s input %s, no device %s\n",
           result(AudioDeviceAddPropertyListener(device, 0, false, SIZE, listener_a, (void *)1)),
           result(AudioDeviceAddPropertyListener(device, 0, false, SIZE, listener_a, (void *)2)),
           result(AudioDeviceAddPropertyListener(device, 0, false, SIZE, listener_b, (void *)3)),
           result(AudioDeviceAddPropertyListener(device, 0, true, SIZE, listener_b, (void *)4)),
           result(AudioDeviceAddPropertyListener(99999, 0, false, SIZE, listener_b, NULL)));
    change("two device listeners", 3);
    printf("remove a: %s again %s\n", result(AudioDeviceRemovePropertyListener(device, 0, false, SIZE, listener_a)),
           result(AudioDeviceRemovePropertyListener(device, 0, false, SIZE, listener_a)));
    change("b is left", 2);
    AudioDeviceRemovePropertyListener(device, 0, false, SIZE, listener_b);
    AudioDeviceRemovePropertyListener(device, 0, true, SIZE, listener_b);
    change("none is left", 0);

    AudioObjectPropertyAddress global = {SIZE, kAudioObjectPropertyScopeGlobal, 0};
    AudioObjectPropertyAddress output = {SIZE, kAudioDevicePropertyScopeOutput, 0};
    AudioObjectPropertyAddress any = {kAudioObjectPropertySelectorWildcard, kAudioObjectPropertyScopeWildcard,
                                      kAudioObjectPropertyElementWildcard};
    printf("object listener: add %s again %s other client %s output scope %s everything %s, no object %s\n",
           result(AudioObjectAddPropertyListener(device, &global, listener_o, (void *)1)),
           result(AudioObjectAddPropertyListener(device, &global, listener_o, (void *)1)),
           result(AudioObjectAddPropertyListener(device, &global, listener_o, (void *)2)),
           result(AudioObjectAddPropertyListener(device, &output, listener_o, (void *)3)),
           result(AudioObjectAddPropertyListener(device, &any, listener_o, (void *)4)),
           result(AudioObjectAddPropertyListener(99999, &global, listener_o, NULL)));
    change("object listeners", 3);
    printf("remove: %s wrong client %s\n", result(AudioObjectRemovePropertyListener(device, &global, listener_o, (void *)1)),
           result(AudioObjectRemovePropertyListener(device, &global, listener_o, (void *)9)));
    change("client 1 is gone", 2);
    AudioObjectRemovePropertyListener(device, &global, listener_o, (void *)2);
    AudioObjectRemovePropertyListener(device, &output, listener_o, (void *)3);
    AudioObjectRemovePropertyListener(device, &any, listener_o, (void *)4);
}

static void setting(void)
{
    AudioObjectPropertyAddress output = {kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal, 0};
    AudioObjectPropertyAddress devices = {kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, 0};
    AudioObjectPropertyAddress unknown = {'zzzz', kAudioObjectPropertyScopeGlobal, 0};
    AudioObjectPropertyAddress frames = {kAudioDevicePropertyBufferFrameSize, kAudioObjectPropertyScopeGlobal, 0};
    printf("set the devices %s, an unknown property %s, half an id %s\n",
           result(AudioObjectSetPropertyData(kAudioObjectSystemObject, &devices, 0, NULL, 4, &device)),
           result(AudioObjectSetPropertyData(kAudioObjectSystemObject, &unknown, 0, NULL, 4, &device)),
           result(AudioObjectSetPropertyData(kAudioObjectSystemObject, &output, 0, NULL, 1, &device)));
    UInt32 value = 512, size = sizeof(value);
    printf("set the buffer size of an object: %s", result(AudioObjectSetPropertyData(device, &frames, 0, NULL, 4, &value)));
    value = 0;
    AudioObjectGetPropertyData(device, &frames, 0, NULL, &size, &value);
    printf(" to %u\n", (unsigned)value);
    printf("device: one byte %s, unknown %s, the latency %s, no device %s\n",
           result(AudioDeviceSetProperty(device, NULL, 0, false, kAudioDevicePropertyBufferFrameSize, 1, &value)),
           result(AudioDeviceSetProperty(device, NULL, 0, false, 'zzzz', 4, &value)),
           result(AudioDeviceSetProperty(device, NULL, 0, false, kAudioDevicePropertyLatency, 4, &value)),
           result(AudioDeviceSetProperty(99999, NULL, 0, false, kAudioDevicePropertyBufferFrameSize, 4, &value)));
    Float64 rate = 0;
    size = 1;
    printf("get: one byte %s", result(AudioDeviceGetProperty(device, 0, false, kAudioDevicePropertyNominalSampleRate, &size,
                                                             &rate)));
    printf(" leaves %u", (unsigned)size);
    size = sizeof(rate);
    printf(", unknown %s", result(AudioDeviceGetProperty(device, 0, false, 'zzzz', &size, &rate)));
    printf(" leaves %u\n", (unsigned)size);
}

int main(void)
{
    UInt32 size = sizeof(device), before = 0;
    AudioHardwareGetProperty(kAudioHardwarePropertyDefaultOutputDevice, &size, &device);
    AudioDeviceGetProperty(device, 0, false, kAudioDevicePropertyBufferFrameSize, &size, &before);
    procedures();
    listeners();
    setting();
    printf("put back: %s\n",
           result(AudioDeviceSetProperty(device, NULL, 0, false, kAudioDevicePropertyBufferFrameSize, 4, &before)));
    return 0;
}
