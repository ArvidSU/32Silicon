// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <AudioToolbox/DefaultAudioOutput.h>
#include <AudioUnit/AudioUnit.h>
#include <CoreAudio/AudioHardwarePlugIn.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "audio_check.h"

static volatile unsigned callbacks, wrong;

/* version 1 units, the ones these functions open, take one buffer and the flags by value */
struct input_callback {
    OSStatus (*proc)(void *refcon, AudioUnitRenderActionFlags flags, const AudioTimeStamp *time, UInt32 bus, AudioBuffer *data);
    void *refcon;
};
enum { INPUT_CALLBACK_PROPERTY = 7 };

static OSStatus render(void *refcon, AudioUnitRenderActionFlags flags, const AudioTimeStamp *time, UInt32 bus, AudioBuffer *data)
{
    if (refcon != (void *)0x1234 || bus || !data || !data->mDataByteSize) ++wrong;
    else memset(data->mData, 0, data->mDataByteSize);
    ++callbacks;
    return noErr;
}

static const char *code(UInt32 v)
{
    static char text[5];
    for (int k = 0; k < 4; ++k) text[k] = (char)(v >> (24 - 8 * k));
    return text;
}

static void play(const char *name, OSStatus opened, AudioUnit unit)
{
    printf("%s: %d, unit %d\n", name, (int)opened, unit != NULL);
    ComponentDescription desc = {0};
    printf("%s: info %d", name, (int)GetComponentInfo((Component)unit, &desc, NULL, NULL, NULL));
    printf(" type %s", code(desc.componentType));
    printf(" subtype %s", code(desc.componentSubType));
    printf(" from %s\n", code(desc.componentManufacturer));

    AudioStreamBasicDescription format = {0};
    UInt32 size = sizeof(format);
    OSStatus s = AudioUnitGetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &format, &size);
    printf("%s: format %d: %s flags %x size %d, %d channels, %d bytes a frame\n", name, (int)s, code(format.mFormatID),
           (int)format.mFormatFlags, (int)size, (int)format.mChannelsPerFrame, (int)format.mBytesPerFrame);
    struct input_callback callback = {render, (void *)0x1234};
    printf("%s: callback %d\n", name, (int)AudioUnitSetProperty(unit, INPUT_CALLBACK_PROPERTY,
                                                        kAudioUnitScope_Input, 0, &callback, sizeof(callback)));
    callbacks = 0;
    printf("%s: initialize %d\n", name, (int)AudioUnitInitialize(unit));
    printf("%s: start %d\n", name, (int)AudioOutputUnitStart(unit));
    for (int k = 0; k < 100 && callbacks < 3; ++k) usleep(20000);
    printf("%s: rendered %d wrong %d\n", name, callbacks >= 3, wrong);
    printf("%s: stop %d\n", name, (int)AudioOutputUnitStop(unit));
    printf("%s: uninitialize %d\n", name, (int)AudioUnitUninitialize(unit));
    printf("%s: close %d\n", name, (int)CloseComponent(unit));
}

int main(void)
{
    if (!audio_check_muted()) return 1;
    AudioUnit unit = NULL;
    OSStatus s = OpenDefaultAudioOutput(&unit);
    play("default", s, unit);
    ComponentDescription old = {'aunt', 'out ', 'def ', 0, 0};
    Component found = FindNextComponent(NULL, &old);
    printf("version 1 default output %d\n", found != NULL);
    unit = NULL;
    s = OpenAComponent(found, &unit);
    play("found", s, unit);
    unit = NULL;
    s = OpenSystemSoundAudioOutput(&unit);
    play("system", s, unit);
    return 0;
}
