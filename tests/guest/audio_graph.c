#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "audio_check.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#pragma clang diagnostic ignored "-Wnonnull"

typedef AudioComponentDescription ComponentDescription;
#define LEGACY(d) ((struct ComponentDescription *)(d))

struct tone {
    double phase;
    double step;
    float amplitude;
    unsigned frames;
    unsigned bad;
};

static struct tone graph_tone, connect_tone, offline_tone;
static unsigned graph_notifies;
static unsigned listener_calls;
static AudioUnit listened_unit;
static UInt32 listened_scope = 99;

static AudioStreamBasicDescription stereo_float(double rate)
{
    AudioStreamBasicDescription f = {0};
    f.mSampleRate = rate;
    f.mFormatID = kAudioFormatLinearPCM;
    f.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved;
    f.mBytesPerPacket = f.mBytesPerFrame = 4;
    f.mFramesPerPacket = 1;
    f.mChannelsPerFrame = 2;
    f.mBitsPerChannel = 32;
    return f;
}

static OSStatus render(void *refcon, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time, UInt32 bus,
                       UInt32 frames, AudioBufferList *io)
{
    struct tone *t = refcon;
    if (!io || io->mNumberBuffers != 2 || !io->mBuffers[0].mData || io->mBuffers[0].mDataByteSize < frames * 4) {
        ++t->bad;
        return noErr;
    }
    float *left = io->mBuffers[0].mData, *right = io->mBuffers[1].mData;
    for (UInt32 i = 0; i < frames; ++i) {
        float v = (float)(t->amplitude * sin(t->phase));
        left[i] = v;
        right[i] = -v;
        t->phase = fmod(t->phase + t->step, 2 * M_PI);
    }
    t->frames += frames;
    return noErr;
}

static OSStatus graph_notify(void *refcon, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time, UInt32 bus,
                             UInt32 frames, AudioBufferList *io)
{
    if ((intptr_t)refcon == 0x600d && (*flags & kAudioUnitRenderAction_PostRender)) ++graph_notifies;
    return noErr;
}

static void listener(void *refcon, AudioUnit unit, AudioUnitPropertyID id, AudioUnitScope scope,
                     AudioUnitElement element)
{
    if ((intptr_t)refcon == 0x42 && id == kAudioOutputUnitProperty_IsRunning) {
        ++listener_calls;
        listened_unit = unit;
        listened_scope = scope;
    }
}

static void wait_for(struct tone *t, unsigned frames)
{
    for (int k = 0; k < 400 && t->frames < frames; ++k) usleep(10000);
}

int main(void)
{
    if (!audio_check_muted()) return 1;
    AUGraph graph = NULL;
    OSStatus s = NewAUGraph(&graph);
    printf("new graph: %d\n", (int)s);
    ComponentDescription out_desc = {kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput,
                                     kAudioUnitManufacturer_Apple, 0, 0};
    ComponentDescription mix_desc = {kAudioUnitType_Mixer, kAudioUnitSubType_MultiChannelMixer,
                                     kAudioUnitManufacturer_Apple, 0, 0};
    AUNode out_node = 0, mix_node = 0;
    s = AUGraphNewNode(graph, LEGACY(&out_desc), 0, NULL, &out_node);
    printf("new node: %d\n", (int)s);
    s = AUGraphAddNode(graph, &mix_desc, &mix_node);
    printf("add node: %d\n", (int)s);
    UInt32 count = 0;
    AUGraphGetNodeCount(graph, &count);
    printf("node count: %u\n", (unsigned)count);
    s = AUGraphOpen(graph);
    printf("open: %d\n", (int)s);
    AudioUnit mixer = NULL, output = NULL;
    ComponentDescription got;
    UInt32 class_size = 99;
    s = AUGraphGetNodeInfo(graph, mix_node, LEGACY(&got), &class_size, NULL, &mixer);
    printf("get node info: %d %s class data %u\n", (int)s,
           got.componentSubType == kAudioUnitSubType_MultiChannelMixer && mixer ? "mixer" : "?", (unsigned)class_size);
    s = AUGraphNodeInfo(graph, out_node, NULL, &output);
    printf("node info: %d %s\n", (int)s, output ? "unit" : "none");

    UInt32 buses = 1;
    s = AudioUnitSetProperty(mixer, kAudioUnitProperty_ElementCount, kAudioUnitScope_Input, 0, &buses, sizeof(buses));
    printf("bus count: %d\n", (int)s);
    AudioStreamBasicDescription format = stereo_float(44100);
    s = AudioUnitSetProperty(mixer, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &format, sizeof(format));
    printf("mixer format: %d\n", (int)s);

    graph_tone = (struct tone){0, 2 * M_PI * 550 / 44100, 0.3f, 0, 0};
    AURenderCallbackStruct cb = {render, &graph_tone};
    s = AUGraphSetNodeInputCallback(graph, mix_node, 0, &cb);
    printf("node input callback: %d\n", (int)s);
    s = AUGraphConnectNodeInput(graph, mix_node, 0, out_node, 0);
    printf("connect: %d\n", (int)s);
    s = AUGraphAddRenderNotify(graph, graph_notify, (void *)0x600d);
    printf("graph notify: %d\n", (int)s);
    UInt32 interactions = 0;
    AUGraphGetNumberOfInteractions(graph, &interactions);
    printf("interactions: %u\n", (unsigned)interactions);
    s = AUGraphInitialize(graph);
    printf("initialize: %d\n", (int)s);
    s = AudioUnitSetParameter(mixer, kMultiChannelMixerParam_Volume, kAudioUnitScope_Input, 0, 0.5f, 0);
    printf("set volume: %d\n", (int)s);
    AudioUnitParameterValue volume = 0;
    s = AudioUnitGetParameter(mixer, kMultiChannelMixerParam_Volume, kAudioUnitScope_Input, 0, &volume);
    printf("get volume: %d %.2f\n", (int)s, volume);
    s = AudioUnitSetParameter(mixer, kMultiChannelMixerParam_Volume, kAudioUnitScope_Output, 0, 1.0f, 0);
    printf("set output volume: %d\n", (int)s);
    s = AUGraphStart(graph);
    printf("start: %d\n", (int)s);
    Boolean running = 0;
    AUGraphIsRunning(graph, &running);
    printf("running: %d\n", running);
    wait_for(&graph_tone, 22050);
    s = AUGraphStop(graph);
    printf("stop: %d\n", (int)s);
    printf("graph rendered: %s, notifies: %s, bad %u\n", graph_tone.frames >= 22050 ? "yes" : "no",
           graph_notifies ? "yes" : "no", graph_tone.bad);
    s = AUGraphRemoveRenderNotify(graph, graph_notify, (void *)0x600d);
    printf("remove graph notify: %d\n", (int)s);
    AUGraphUninitialize(graph);
    AUGraphClose(graph);
    s = DisposeAUGraph(graph);
    printf("dispose graph: %d\n", (int)s);

    ComponentDescription conv_desc = {kAudioUnitType_FormatConverter, kAudioUnitSubType_AUConverter,
                                      kAudioUnitManufacturer_Apple, 0, 0};
    AudioUnit converter = NULL;
    s = AudioComponentInstanceNew(AudioComponentFindNext(NULL, &conv_desc), &converter);
    printf("converter unit: %d\n", (int)s);
    AudioUnitSetProperty(converter, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &format, sizeof(format));
    AudioUnitSetProperty(converter, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &format, sizeof(format));
    offline_tone = (struct tone){0, 2 * M_PI * 1000 / 44100, 0.5f, 0, 0};
    cb = (AURenderCallbackStruct){render, &offline_tone};
    AudioUnitSetProperty(converter, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof(cb));
    s = AudioUnitInitialize(converter);
    printf("converter initialize: %d\n", (int)s);
    static float left[512], right[512];
    struct {
        UInt32 n;
        AudioBuffer b[2];
    } list = {2, {{1, sizeof(left), left}, {1, sizeof(right), right}}};
    AudioUnitRenderActionFlags flags = 0;
    AudioTimeStamp time = {0};
    time.mFlags = kAudioTimeStampSampleTimeValid;
    s = AudioUnitRender(converter, &flags, &time, 0, 512, (AudioBufferList *)&list);
    int exact = 1;
    for (int i = 0; i < 512; ++i) {
        float v = (float)(0.5 * sin(2 * M_PI * 1000 / 44100 * i));
        exact &= fabsf(left[i] - v) < 1e-5f && fabsf(right[i] + v) < 1e-5f;
    }
    printf("offline render: %d frames %u exact %s\n", (int)s, offline_tone.frames, exact ? "yes" : "no");
    AudioUnitUninitialize(converter);

    AudioUnit out = NULL;
    s = AudioComponentInstanceNew(AudioComponentFindNext(NULL, &out_desc), &out);
    connect_tone = (struct tone){0, 2 * M_PI * 330 / 44100, 0.2f, 0, 0};
    cb = (AURenderCallbackStruct){render, &connect_tone};
    AudioUnitSetProperty(converter, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof(cb));
    AudioUnitInitialize(converter);
    AudioUnitConnection connection = {converter, 0, 0};
    s = AudioUnitSetProperty(out, kAudioUnitProperty_MakeConnection, kAudioUnitScope_Input, 0, &connection,
                             sizeof(connection));
    printf("make connection: %d\n", (int)s);
    AudioUnitConnection back = {0};
    UInt32 size = sizeof(back);
    s = AudioUnitGetProperty(out, kAudioUnitProperty_MakeConnection, kAudioUnitScope_Input, 0, &back, &size);
    printf("get connection: %d\n", (int)s);
    s = AudioUnitAddPropertyListener(out, kAudioOutputUnitProperty_IsRunning, listener, (void *)0x42);
    printf("add listener: %d\n", (int)s);
    s = AudioUnitInitialize(out);
    printf("output initialize: %d\n", (int)s);
    s = AudioOutputUnitStart(out);
    printf("output start: %d, listener called: %u\n", (int)s, listener_calls);
    wait_for(&connect_tone, 22050);
    s = AudioOutputUnitStop(out);
    printf("output stop: %d, connected source rendered: %s\n", (int)s, connect_tone.frames >= 22050 ? "yes" : "no");
    printf("listener called: %u with the unit: %s scope %u\n", listener_calls, listened_unit == out ? "yes" : "no",
           (unsigned)listened_scope);
    s = AudioUnitRemovePropertyListenerWithUserData(out, kAudioOutputUnitProperty_IsRunning, listener, (void *)0x42);
    printf("remove listener: %d\n", (int)s);
    AudioUnitUninitialize(out);
    AudioComponentInstanceDispose(out);
    AudioUnitUninitialize(converter);
    AudioComponentInstanceDispose(converter);

    audio_check_capture_tap(1, 550, 0.15, 1);
    audio_check_capture_tap(2, 330, 0.2, 1);
    return 0;
}
