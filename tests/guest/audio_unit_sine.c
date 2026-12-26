#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "audio_check.h"

static double phase;
static volatile unsigned rendered_frames;
static volatile unsigned callbacks;
static volatile unsigned notifies;
static volatile unsigned bad_lists;

static OSStatus render(void *refcon, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time, UInt32 bus,
                       UInt32 frames, AudioBufferList *io)
{
    if ((intptr_t)refcon != 0x1234 || bus != 0 || !io || io->mNumberBuffers != 2) {
        ++bad_lists;
        return noErr;
    }
    float *left = io->mBuffers[0].mData;
    float *right = io->mBuffers[1].mData;
    if (io->mBuffers[0].mDataByteSize < frames * 4 || !left || !right) {
        ++bad_lists;
        return noErr;
    }
    for (UInt32 i = 0; i < frames; ++i) {
        float v = (float)(0.25 * sin(phase));
        left[i] = v;
        right[i] = -v;
        phase += 2 * M_PI * 440.0 / 44100.0;
        if (phase > 2 * M_PI) phase -= 2 * M_PI;
    }
    ++callbacks;
    rendered_frames += frames;
    return noErr;
}

static OSStatus notify(void *refcon, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time, UInt32 bus,
                       UInt32 frames, AudioBufferList *io)
{
    if (*flags & kAudioUnitRenderAction_PostRender) ++notifies;
    return noErr;
}

int main(void)
{
    if (!audio_check_muted()) return 1;
    AudioComponentDescription desc = {kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput,
                                      kAudioUnitManufacturer_Apple, 0, 0};
    AudioComponent comp = AudioComponentFindNext(NULL, &desc);
    printf("default output found: %s\n", comp ? "yes" : "no");
    AudioComponentDescription got;
    AudioComponentGetDescription(comp, &got);
    printf("description matches: %s\n", got.componentSubType == kAudioUnitSubType_DefaultOutput ? "yes" : "no");
    AudioUnit unit = NULL;
    OSStatus s = AudioComponentInstanceNew(comp, &unit);
    printf("instance: %d\n", (int)s);

    AudioStreamBasicDescription format = {0};
    format.mSampleRate = 44100;
    format.mFormatID = kAudioFormatLinearPCM;
    format.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved;
    format.mBytesPerPacket = 4;
    format.mFramesPerPacket = 1;
    format.mBytesPerFrame = 4;
    format.mChannelsPerFrame = 2;
    format.mBitsPerChannel = 32;
    s = AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &format, sizeof(format));
    printf("set format: %d\n", (int)s);
    AudioStreamBasicDescription check;
    UInt32 size = sizeof(check);
    s = AudioUnitGetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &check, &size);
    printf("get format: %d rate %.0f channels %u size %u\n", (int)s, check.mSampleRate,
           (unsigned)check.mChannelsPerFrame, (unsigned)size);

    AURenderCallbackStruct cb = {render, (void *)0x1234};
    s = AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof(cb));
    printf("set callback: %d\n", (int)s);
    AURenderCallbackStruct back = {0, 0};
    size = sizeof(back);
    s = AudioUnitGetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &back, &size);
    printf("get callback: %d same %s\n", (int)s, back.inputProc == render && back.inputProcRefCon == (void *)0x1234 ? "yes" : "no");
    s = AudioUnitAddRenderNotify(unit, notify, NULL);
    printf("add notify: %d\n", (int)s);
    s = AudioUnitInitialize(unit);
    printf("initialize: %d\n", (int)s);
    s = AudioOutputUnitStart(unit);
    printf("start: %d\n", (int)s);
    for (int k = 0; k < 400 && rendered_frames < 22050; ++k) usleep(10000);
    s = AudioOutputUnitStop(unit);
    printf("stop: %d\n", (int)s);
    printf("rendered half a second: %s\n", rendered_frames >= 22050 ? "yes" : "no");
    printf("render notifies ran: %s\n", notifies > 0 ? "yes" : "no");
    printf("bad buffer lists: %u\n", bad_lists);
    AudioUnitRemoveRenderNotify(unit, notify, NULL);
    AudioUnitUninitialize(unit);
    s = AudioComponentInstanceDispose(unit);
    printf("dispose: %d\n", (int)s);
    audio_check_capture(440.0, 0.25, 2);
    return 0;
}
