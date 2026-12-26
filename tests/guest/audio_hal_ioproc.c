#include <CoreAudio/CoreAudio.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "audio_check.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

struct tone {
    double phase;
    double step;
    float amplitude;
    unsigned frames;
    unsigned calls;
    unsigned bad;
    UInt32 channels;
};

static struct tone tones[2];
static AudioStreamBasicDescription device_format;

static OSStatus play(AudioObjectID device, const AudioTimeStamp *now, const AudioBufferList *input,
                     const AudioTimeStamp *input_time, AudioBufferList *output, const AudioTimeStamp *output_time,
                     void *client)
{
    struct tone *t = &tones[(intptr_t)client == 0x77 ? 0 : 1];
    if (!now || !output || !output_time || !(output_time->mFlags & kAudioTimeStampSampleTimeValid) ||
        !input || ((intptr_t)client != 0x77 && (intptr_t)client != 0x88)) {
        ++t->bad;
        return noErr;
    }
    for (UInt32 b = 0; b < output->mNumberBuffers; ++b) {
        float *samples = output->mBuffers[b].mData;
        UInt32 channels = output->mBuffers[b].mNumberChannels;
        UInt32 frames = output->mBuffers[b].mDataByteSize / (4 * channels);
        double phase = t->phase;
        for (UInt32 i = 0; i < frames; ++i) {
            float v = (float)(t->amplitude * sin(phase));
            for (UInt32 c = 0; c < channels; ++c) {
                samples[i * channels + c] = v;
                if (b == 0 && c == 1) samples[i * channels + c] = -v;
            }
            phase += t->step;
        }
        if (b == output->mNumberBuffers - 1) {
            t->phase = fmod(phase, 2 * M_PI);
            t->frames += frames;
        }
    }
    ++t->calls;
    return noErr;
}

static OSStatus listener(AudioDeviceID device, UInt32 channel, Boolean input, AudioDevicePropertyID id, void *client)
{
    return noErr;
}

static void wait_for(struct tone *t, unsigned frames)
{
    for (int k = 0; k < 400 && t->frames < frames; ++k) usleep(10000);
}

int main(void)
{
    if (!audio_check_muted()) return 1;
    UInt32 size = 0;
    OSStatus s = AudioHardwareGetPropertyInfo(kAudioHardwarePropertyDevices, &size, NULL);
    printf("devices listed: %s\n", !s && size >= 4 && size % 4 == 0 ? "yes" : "no");

    AudioDeviceID device = 0;
    size = sizeof(device);
    s = AudioHardwareGetProperty(kAudioHardwarePropertyDefaultOutputDevice, &size, &device);
    printf("default output device: %s\n", !s && device && size == 4 ? "yes" : "no");

    size = sizeof(device_format);
    s = AudioDeviceGetProperty(device, 0, 0, kAudioDevicePropertyStreamFormat, &size, &device_format);
    printf("stream format is float pcm: %s\n",
           !s && size == 40 && device_format.mFormatID == kAudioFormatLinearPCM &&
           (device_format.mFormatFlags & kAudioFormatFlagIsFloat) && device_format.mBitsPerChannel == 32 ? "yes" : "no");

    s = AudioDeviceGetPropertyInfo(device, 0, 0, kAudioDevicePropertyStreamConfiguration, &size, NULL);
    unsigned char config[1024];
    UInt32 config_size = sizeof(config);
    OSStatus s2 = AudioDeviceGetProperty(device, 0, 0, kAudioDevicePropertyStreamConfiguration, &config_size, config);
    AudioBufferList *list = (AudioBufferList *)config;
    printf("stream configuration uses the i386 layout: %s\n",
           !s && !s2 && list->mNumberBuffers >= 1 && size == 4 + 12 * list->mNumberBuffers && config_size == size &&
           list->mBuffers[0].mNumberChannels >= 1 ? "yes" : "no");

    char name[256] = "";
    size = sizeof(name);
    s = AudioDeviceGetProperty(device, 0, 0, kAudioDevicePropertyDeviceName, &size, name);
    printf("device name: %s\n", !s && name[0] && strlen(name) + 1 == size ? "yes" : "no");

    AudioObjectPropertyAddress address = {kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal,
                                          kAudioObjectPropertyElementMain};
    CFStringRef cfname = NULL;
    s = AudioObjectGetPropertyDataSize(device, &address, 0, NULL, &size);
    printf("object name size: %d %u\n", (int)s, (unsigned)size);
    size = sizeof(cfname);
    s = AudioObjectGetPropertyData(device, &address, 0, NULL, &size, &cfname);
    printf("object name is a handle: %s\n", !s && size == 4 && cfname ? "yes" : "no");

    address.mSelector = kAudioDevicePropertyNominalSampleRate;
    Float64 rate = 0;
    size = sizeof(rate);
    s = AudioObjectGetPropertyData(device, &address, 0, NULL, &size, &rate);
    printf("nominal rate matches the stream: %s\n", !s && rate == device_format.mSampleRate ? "yes" : "no");
    printf("has buffer frame size: %s\n",
           AudioObjectHasProperty(device, &(AudioObjectPropertyAddress){kAudioDevicePropertyBufferFrameSize,
                                                                         kAudioObjectPropertyScopeGlobal, 0}) ? "yes" : "no");

    Float64 frequency = AudioGetHostClockFrequency();
    UInt64 before = AudioGetCurrentHostTime();
    usleep(20000);
    UInt64 after = AudioGetCurrentHostTime();
    UInt64 nanos = AudioConvertHostTimeToNanos(after - before);
    printf("host clock runs: %s\n", frequency > 0 && nanos > 15000000 && nanos < 500000000 ? "yes" : "no");
    printf("host time round trip: %s\n",
           llabs((long long)AudioConvertNanosToHostTime(AudioConvertHostTimeToNanos(after)) - (long long)after) <= 2
           ? "yes" : "no");

    s = AudioDeviceAddPropertyListener(device, 0, 0, kAudioDevicePropertyDeviceIsRunning, listener, (void *)0x99);
    printf("add listener: %d\n", (int)s);

    tones[0] = (struct tone){0, 2 * M_PI * 660.0 / device_format.mSampleRate, 0.2f, 0, 0, 0, 0};
    tones[1] = (struct tone){0, 2 * M_PI * 880.0 / device_format.mSampleRate, 0.1f, 0, 0, 0, 0};
    AudioDeviceIOProcID id = NULL;
    s = AudioDeviceCreateIOProcID(device, play, (void *)0x77, &id);
    printf("create proc id: %d %s\n", (int)s, id ? "set" : "null");
    s = AudioDeviceStart(device, id);
    printf("start: %d\n", (int)s);
    wait_for(&tones[0], (unsigned)device_format.mSampleRate / 2);
    s = AudioDeviceStop(device, id);
    printf("stop: %d\n", (int)s);
    s = AudioDeviceDestroyIOProcID(device, id);
    printf("destroy: %d\n", (int)s);
    printf("new-style proc rendered: %s, bad calls %u\n",
           tones[0].frames >= device_format.mSampleRate / 2 ? "yes" : "no", tones[0].bad);

    s = AudioDeviceAddIOProc(device, play, (void *)0x88);
    printf("add legacy proc: %d\n", (int)s);
    s = AudioDeviceStart(device, play);
    printf("start legacy: %d\n", (int)s);
    wait_for(&tones[1], (unsigned)device_format.mSampleRate / 2);
    s = AudioDeviceStop(device, play);
    printf("stop legacy: %d\n", (int)s);
    s = AudioDeviceRemoveIOProc(device, play);
    printf("remove legacy: %d\n", (int)s);
    printf("legacy proc rendered: %s, bad calls %u\n",
           tones[1].frames >= device_format.mSampleRate / 2 ? "yes" : "no", tones[1].bad);
    s = AudioDeviceRemovePropertyListener(device, 0, 0, kAudioDevicePropertyDeviceIsRunning, listener);
    printf("remove listener: %d\n", (int)s);

    audio_check_capture_tap(1, 660, 0.2, 1);
    audio_check_capture_tap(2, 880, 0.1, 1);
    return 0;
}
