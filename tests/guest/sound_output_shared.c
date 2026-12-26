#include <stdint.h>
#include <stdio.h>
#include "qt_decls.h"

#pragma pack(push, 2)
typedef struct {
    uint16_t cmd;
    int16_t param1;
    int32_t param2;
} SndCommand;

typedef struct SndChannel SndChannel;
typedef void (*SndCallBackProc)(SndChannel *chan, SndCommand *cmd);
struct SndChannel {
    SndChannel *nextChan;
    void *firstMod;
    SndCallBackProc callBack;
    long userInfo;
    long wait;
    SndCommand cmdInProgress;
    short flags;
    short qLength;
    short qHead;
    short qTail;
    SndCommand queue[128];
};

typedef struct {
    char *samplePtr;
    uint32_t numChannels;
    uint32_t sampleRate;
    uint32_t loopStart;
    uint32_t loopEnd;
    uint8_t encode;
    uint8_t baseFrequency;
    uint32_t numFrames;
    uint8_t AIFFSampleRate[10];
    char *markerChunk;
    uint32_t format;
    uint32_t futureUse2;
    void *stateVars;
    void *leftOverSamples;
    short compressionID;
    uint16_t packetSize;
    uint16_t snthID;
    uint16_t sampleSize;
    uint8_t sampleArea[1];
} CmpSoundHeader;

typedef struct {
    long flags;
    OSType format;
    short numChannels;
    short sampleSize;
    UnsignedFixed sampleRate;
    long sampleCount;
    Byte *buffer;
    long reserved;
} SoundComponentData, *SoundComponentDataPtr;
#pragma pack(pop)

typedef struct OpaqueSoundSource *SoundSource;
typedef void *SoundParamBlockPtr;

short SndNewChannel(SndChannel **chan, short synth, long init, SndCallBackProc callback);
short SndDisposeChannel(SndChannel *chan, unsigned char quietNow);
short SndDoCommand(SndChannel *chan, const SndCommand *cmd, unsigned char noWait);
OSErr OpenMixerSoundComponent(SoundComponentDataPtr outputDescription, long outputFlags, ComponentInstance *mixer);
OSErr CloseMixerSoundComponent(ComponentInstance mixer);
ComponentResult SoundComponentGetSourceData(ComponentInstance ti, SoundComponentDataPtr *sourceData);
ComponentResult SoundComponentAddSource(ComponentInstance ti, SoundSource *sourceID);
ComponentResult SoundComponentRemoveSource(ComponentInstance ti, SoundSource sourceID);
ComponentResult SoundComponentStopSource(ComponentInstance ti, short count, SoundSource *sources);
ComponentResult SoundComponentPlaySourceBuffer(ComponentInstance ti, SoundSource sourceID, SoundParamBlockPtr pb,
                                               long actions);

enum {
    kUseOptionalOutputDevice = -1, bufferCmd = 81, cmpSH = 0xFE,
    kSoundComponentInitOutputDeviceSelect = 0x0001, kSoundComponentAddSourceSelect = 0x0101,
    kSoundComponentRemoveSourceSelect = 0x0102, kSoundComponentStopSourceSelect = 0x0106,
    kSoundComponentPlaySourceBufferSelect = 0x0108,
};

static ComponentInstance mixer;
static ComponentFunctionUPP init_upp, add_upp, remove_upp, stop_upp, play_upp;
static int sources_added;

static pascal ComponentResult DeviceInit(Handle storage, long actions)
{
    SoundComponentData out = {0, 'sowt', 2, 16, (UnsignedFixed)22050 << 16, 64, NULL, 0};
    printf("device init\n");
    return OpenMixerSoundComponent(&out, 0, &mixer);
}

static pascal ComponentResult DeviceAdd(Handle storage, SoundSource *source)
{
    printf("device add source %d\n", ++sources_added);
    return SoundComponentAddSource(mixer, source);
}

static pascal ComponentResult DeviceRemove(Handle storage, SoundSource source)
{
    printf("device remove source\n");
    return SoundComponentRemoveSource(mixer, source);
}

static pascal ComponentResult DeviceStop(Handle storage, short count, SoundSource *sources)
{
    printf("device stop source\n");
    return SoundComponentStopSource(mixer, count, sources);
}

static pascal ComponentResult DevicePlay(Handle storage, SoundSource source, SoundParamBlockPtr pb, long actions)
{
    return SoundComponentPlaySourceBuffer(mixer, source, pb, actions);
}

static pascal ComponentResult DeviceDispatch(ComponentParameters *params, Handle storage)
{
    switch (params->what) {
    case kComponentOpenSelect:
        return noErr;
    case kComponentCloseSelect:
        if (mixer) printf("device close, mixer closed %d\n", CloseMixerSoundComponent(mixer));
        mixer = NULL;
        return noErr;
    case kSoundComponentInitOutputDeviceSelect:
        return CallComponentFunctionWithStorage(storage, params, init_upp);
    case kSoundComponentAddSourceSelect:
        return CallComponentFunctionWithStorage(storage, params, add_upp);
    case kSoundComponentRemoveSourceSelect:
        return CallComponentFunctionWithStorage(storage, params, remove_upp);
    case kSoundComponentStopSourceSelect:
        return CallComponentFunctionWithStorage(storage, params, stop_upp);
    case kSoundComponentPlaySourceBufferSelect:
        return CallComponentFunctionWithStorage(storage, params, play_upp);
    default:
        return badComponentSelector;
    }
}

static void be_store(Byte *p, int16_t v)
{
    p[0] = (Byte)((uint16_t)v >> 8);
    p[1] = (Byte)v;
}

static CmpSoundHeader header(Byte *samples, const int16_t *values, uint32_t frames)
{
    CmpSoundHeader h;
    memset(&h, 0, sizeof(h));
    for (uint32_t i = 0; i < frames; ++i) be_store(samples + 2 * i, values[i]);
    h.samplePtr = (char *)samples;
    h.numChannels = 1;
    h.sampleRate = (uint32_t)22050 << 16;
    h.encode = cmpSH;
    h.baseFrequency = 60;
    h.numFrames = frames;
    h.format = 'twos';
    h.sampleSize = 16;
    return h;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    init_upp = NewComponentFunctionUPP((ProcPtr)DeviceInit, 0x3F0);
    add_upp = NewComponentFunctionUPP((ProcPtr)DeviceAdd, 0x3F0);
    remove_upp = NewComponentFunctionUPP((ProcPtr)DeviceRemove, 0x3F0);
    stop_upp = NewComponentFunctionUPP((ProcPtr)DeviceStop, 0xEF0);
    play_upp = NewComponentFunctionUPP((ProcPtr)DevicePlay, 0x3FF0);

    ComponentDescription cd = {'sdev', 'S32s', 'S32 ', 0, 0};
    Component device = RegisterComponent(&cd, NewComponentRoutineUPP(DeviceDispatch), 0, NULL, NULL, NULL);
    printf("registered %d\n", device != NULL);

    SndChannel *first = NULL, *second = NULL;
    printf("first channel %d\n", SndNewChannel(&first, kUseOptionalOutputDevice, (long)device, NULL));
    printf("second channel %d\n", SndNewChannel(&second, kUseOptionalOutputDevice, (long)device, NULL));
    if (!first || !second || !mixer) return 1;

    static const int16_t a[4] = {1000, 2000, 30000, -30000}, b[4] = {500, 500, 10000, -10000};
    static Byte sa[8], sb[8];
    CmpSoundHeader ha = header(sa, a, 4), hb = header(sb, b, 4);
    SndCommand ca = {bufferCmd, 0, (int32_t)(intptr_t)&ha}, cb = {bufferCmd, 0, (int32_t)(intptr_t)&hb};
    SndDoCommand(first, &ca, 0);
    SndDoCommand(second, &cb, 0);

    int16_t left[64];
    int silent = 1;
    long counts[2] = {-1, -1};
    for (int pull = 0; pull < 2; ++pull) {
        SoundComponentDataPtr data = NULL;
        if (SoundComponentGetSourceData(mixer, &data) || !data) return 1;
        counts[pull] = data->sampleCount;
        for (long f = 0; f < data->sampleCount && f < 64; ++f) {
            const int16_t *p = (const int16_t *)(data->buffer + 4 * f);
            int16_t l = p[0], r = p[1];
            if (pull == 0) left[f] = l;
            if (l != r || (f >= 4 && l)) silent = 0;
        }
    }
    printf("mixed %d %d %d %d, silence after %d, pulls %ld %ld\n", left[0], left[1], left[2], left[3], silent,
           counts[0], counts[1]);

    printf("dispose first %d\n", SndDisposeChannel(first, 0));
    printf("dispose second %d\n", SndDisposeChannel(second, 0));
    return 0;
}
