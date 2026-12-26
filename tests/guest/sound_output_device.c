// sdk: 10.6
// A Sound Manager channel on a sound output device component of the program's own, whose Apple
// Mixer the program pulls by hand: what the Sound Manager asks the device, what the mixer
// answers, the exact samples each header format, volume and rate gives, and the order in which
// commands, callbacks and sounds follow each other. Nothing reaches an output device.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    freqDurationCmd = 40, freqCmd = 42, ampCmd = 43, timbreCmd = 44, getAmpCmd = 45, waveTableCmd = 60, rateCmd = 82,
    getRateCmd = 85, RATE = 0x56220000, MAX = 8000,
};

struct device {
    ComponentInstance mixer;
    SoundSource source;
};

static ComponentInstance mixer;
static SoundSource source_id;
static ComponentFunctionUPP upps[9];
static int trace = 1, callbacks, pulls, frames;
static short left[MAX], right[MAX], ramp[2000];

static const char *fourcc(OSType t)
{
    static char text[4][5];
    static int next;
    char *s = text[next++ & 3];
    for (int i = 0; i < 4; ++i) s[i] = (char)(t >> (24 - 8 * i));
    s[4] = 0;
    return t ? s : "0";
}

static pascal ComponentResult DeviceInit(Handle storage, long actions)
{
    struct device *g = *(struct device **)storage;
    SoundComponentData out = {0, k16BitNativeEndianFormat, 2, 16, RATE, 64, NULL, 0};
    OSErr err = OpenMixerSoundComponent(&out, 0, &g->mixer);
    mixer = g->mixer;
    printf("device init %lx, mixer opened %d\n", actions, err);
    return err;
}

static pascal ComponentResult DeviceAdd(Handle storage, SoundSource *source)
{
    struct device *g = *(struct device **)storage;
    ComponentResult err = SoundComponentAddSource(g->mixer, source);
    source_id = g->source = *source;
    printf("device add source %ld, source %d\n", err, *source != NULL);
    return err;
}

static pascal ComponentResult DeviceRemove(Handle storage, SoundSource source)
{
    struct device *g = *(struct device **)storage;
    printf("device remove source, same %d\n", source == g->source);
    return SoundComponentRemoveSource(g->mixer, source);
}

static pascal ComponentResult DeviceGetInfo(Handle storage, SoundSource source, OSType selector, void *info)
{
    struct device *g = *(struct device **)storage;
    return g->mixer ? SoundComponentGetInfo(g->mixer, source, selector, info) : siUnknownInfoType;
}

static pascal ComponentResult DeviceSetInfo(Handle storage, SoundSource source, OSType selector, void *info)
{
    struct device *g = *(struct device **)storage;
    if (trace && (selector == siVolume || selector == siRateMultiplier))
        printf("device set info %s %08lx, same %d\n", fourcc(selector), (long)info, source == g->source);
    return SoundComponentSetInfo(g->mixer, source, selector, info);
}

static pascal ComponentResult DeviceStart(Handle storage, short count, SoundSource *sources)
{
    struct device *g = *(struct device **)storage;
    printf("device start source %d, same %d\n", count, sources[0] == g->source);
    return SoundComponentStartSource(g->mixer, count, sources);
}

static pascal ComponentResult DeviceStop(Handle storage, short count, SoundSource *sources)
{
    struct device *g = *(struct device **)storage;
    if (trace) printf("device stop source %d, same %d\n", count, sources[0] == g->source);
    return SoundComponentStopSource(g->mixer, count, sources);
}

static pascal ComponentResult DevicePause(Handle storage, short count, SoundSource *sources)
{
    struct device *g = *(struct device **)storage;
    printf("device pause source %d, same %d\n", count, sources[0] == g->source);
    return SoundComponentPauseSource(g->mixer, count, sources);
}

static pascal ComponentResult DevicePlay(Handle storage, SoundSource source, SoundParamBlockPtr pb, long actions)
{
    struct device *g = *(struct device **)storage;
    if (trace)
        printf("device play: size %ld, %s %d channels %d bits %08lx Hz %ld samples, rate %lx, volume %x %x, quality %ld, "
               "routine %d, actions %ld, same %d\n",
               pb->recordSize, fourcc(pb->desc.format), pb->desc.numChannels, pb->desc.sampleSize, pb->desc.sampleRate,
               pb->desc.sampleCount, pb->rateMultiplier, pb->leftVolume, pb->rightVolume, pb->quality,
               pb->completionRtn || pb->moreRtn, actions, source == g->source);
    return SoundComponentPlaySourceBuffer(g->mixer, source, pb, actions);
}

static pascal ComponentResult DeviceDispatch(ComponentParameters *params, Handle storage)
{
    static const short selectors[9] = {
        kSoundComponentInitOutputDeviceSelect, kSoundComponentAddSourceSelect, kSoundComponentRemoveSourceSelect,
        kSoundComponentGetInfoSelect, kSoundComponentSetInfoSelect, kSoundComponentStartSourceSelect,
        kSoundComponentStopSourceSelect, kSoundComponentPauseSourceSelect, kSoundComponentPlaySourceBufferSelect,
    };
    if (params->what == kComponentOpenSelect) {
        SetComponentInstanceStorage((ComponentInstance)params->params[0], NewHandleClear(sizeof(struct device)));
        return noErr;
    }
    if (params->what == kComponentCloseSelect) {
        struct device *g = storage ? *(struct device **)storage : NULL;
        if (g && g->mixer) printf("device close, mixer closed %d\n", CloseMixerSoundComponent(g->mixer));
        if (storage) DisposeHandle(storage);
        return noErr;
    }
    for (int i = 0; i < 9; ++i)
        if (params->what == selectors[i]) return CallComponentFunctionWithStorage(storage, params, upps[i]);
    return badComponentSelector;
}

static void channel_callback(SndChannelPtr chan, SndCommand *cmd)
{
    callbacks++;
    printf("callback %d %d %ld in pull %d\n", cmd->cmd, cmd->param1, cmd->param2, pulls);
}

static OSErr command(SndChannelPtr chan, unsigned short cmd, short param1, long param2)
{
    SndCommand c = {cmd, param1, param2};
    OSErr err = SndDoCommand(chan, &c, false);
    if (err) printf("command %d: %d\n", cmd, err);
    return err;
}

static OSErr immediate(SndChannelPtr chan, unsigned short cmd, short param1, long param2)
{
    SndCommand c = {cmd, param1, param2};
    return SndDoImmediate(chan, &c);
}

static unsigned long asked(SndChannelPtr chan, unsigned short cmd)
{
    unsigned long value = 0;
    OSErr err = immediate(chan, cmd, 0, (long)&value);
    if (err) printf("asking %d: %d\n", cmd, err);
    return value;
}

static int pull(int most)
{
    int n = 0;
    frames = 0;
    for (; n < most; ++n) {
        SoundComponentDataPtr data = NULL;
        pulls++;
        ComponentResult err = SoundComponentGetSourceData(mixer, &data);
        if (err || !data) {
            printf("pull error %ld\n", err);
            break;
        }
        if (!data->sampleCount) break;
        const short *in = (const short *)data->buffer;
        for (long f = 0; f < data->sampleCount && frames < MAX; ++f, ++frames) {
            left[frames] = in[data->numChannels * f];
            right[frames] = in[data->numChannels * f + data->numChannels - 1];
        }
    }
    return n;
}

static void heard(const char *label, int count)
{
    int same = 1;
    for (int f = 0; f < frames; ++f) same &= left[f] == right[f];
    printf("%s: %d frames,", label, frames);
    for (int f = 0; f < count && f < frames; ++f) printf(" %d", left[f]);
    if (!same) printf(" and");
    for (int f = 0; f < count && f < frames && !same; ++f) printf(" %d", right[f]);
    printf("\n");
}

static void status(const char *label, SndChannelPtr chan)
{
    SCStatus s;
    memset(&s, 0xee, sizeof(s));
    OSErr err = SndChannelStatus(chan, sizeof(s), &s);
    printf("%s: status %d busy %d paused %d, queue %d %d, in progress %d\n", label, err, s.scChannelBusy,
           s.scChannelPaused, chan->qHead, chan->qTail, chan->cmdInProgress.cmd);
}

static ExtSoundHeader extended(short *samples, long count)
{
    ExtSoundHeader h;
    memset(&h, 0, sizeof(h));
    h.samplePtr = (Ptr)samples;
    h.numChannels = 1;
    h.sampleRate = RATE;
    h.encode = extSH;
    h.baseFrequency = kMiddleC;
    h.numFrames = count;
    h.sampleSize = 16;
    return h;
}

static unsigned long checksum(void)
{
    unsigned long sum = 0;
    for (int f = 0; f < frames; ++f) sum = sum * 31 + (unsigned short)left[f] + 7 * (unsigned short)right[f];
    return sum;
}

static void compressed_sound(SndChannelPtr chan)
{
    static unsigned char packets[600];
    unsigned long seed = 1;
    for (int i = 0; i < 600; ++i) packets[i] = (unsigned char)((seed = seed * 1103515245 + 12345) >> 16);
    static const struct {
        const char *label;
        OSType format;
        short id, bits, channels;
        int frames;
    } sounds[] = {
        {"3:1", 0, threeToOne, 8, 1, 100},        {"3:1 by format", 'MAC3', fixedCompression, 16, 1, 100},
        {"3:1 stereo", 0, threeToOne, 8, 2, 100}, {"6:1", 0, sixToOne, 8, 1, 100},
        {"6:1 by format", 'MAC6', fixedCompression, 8, 1, 100}, {"6:1 stereo", 0, sixToOne, 8, 2, 100},
    };
    CmpSoundHeader c;
    memset(&c, 0, sizeof(c));
    c.sampleRate = RATE;
    c.encode = cmpSH;
    c.baseFrequency = kMiddleC;
    for (unsigned i = 0; i < sizeof(sounds) / sizeof(sounds[0]); ++i) {
        c.samplePtr = (Ptr)packets;
        c.numChannels = sounds[i].channels;
        c.numFrames = sounds[i].frames;
        c.format = sounds[i].format;
        c.compressionID = sounds[i].id;
        c.sampleSize = sounds[i].bits;
        trace = 1;
        if (command(chan, bufferCmd, 0, (long)&c)) continue;
        trace = 0;
        pull(40);
        printf("%s: %d frames %08lx, %d %d %d %d\n", sounds[i].label, frames, checksum(), left[200], left[201], right[200],
               right[599]);
    }
    c.numChannels = 1;
    c.compressionID = threeToOne;
    c.numFrames = 50;
    CmpSoundHeader rest = c;
    rest.samplePtr = (Ptr)packets + 100;
    command(chan, bufferCmd, 0, (long)&c);
    command(chan, bufferCmd, 0, (long)&rest);
    pull(40);
    printf("in two buffers: %d frames %08lx, %d %d\n", frames, checksum(), left[200], left[400]);
    StateBlock state;
    LeftOverBlock over;
    memset(&state, 0, sizeof(state));
    memset(&over, 0, sizeof(over));
    c.stateVars = rest.stateVars = &state;
    c.leftOverSamples = rest.leftOverSamples = &over;
    command(chan, bufferCmd, 0, (long)&c);
    command(chan, bufferCmd, 0, (long)&rest);
    pull(40);
    int used = 0;
    for (int i = 0; i < stateBlockSize; ++i) used += state.stateVar[i] != 0;
    printf("in two buffers with a state: %d frames %08lx, %d %d, state used %d\n", frames, checksum(), left[200], left[400],
           used > 0);

    static const unsigned short between[4] = {quietCmd, flushCmd, volumeCmd, bufferCmd};
    ExtSoundHeader plain = extended(ramp, 10);
    for (int i = 0; i < 4; ++i) {
        immediate(chan, between[i], 0, between[i] == bufferCmd ? (long)&plain : 0x01000100);
        pull(40);
        command(chan, bufferCmd, 0, (long)&rest);
        pull(40);
        printf("after command %d: %d frames %08lx, %d %d\n", between[i], frames, checksum(), left[10], left[299]);
    }

    Handle snd = NewHandleClear(700);
    short length = 0;
    int err = SetupSndHeader((SndListHandle)snd, 1, RATE, 8, 'MAC3', kMiddleC, 200, &length);
    memcpy(*snd + length, packets, 200);
    printf("resource: %d, play %d", err, SndPlay(chan, (SndListHandle)snd, true));
    pull(40);
    printf(", %d frames %08lx\n", frames, checksum());
    DisposeHandle(snd);

    FSRef folder, file;
    HFSUniStr255 name = {8, {'m', 'a', 'c', 'e', '.', 'a', 'i', 'f'}};
    short ref = 0;
    long bytes = 400, frame_count = 0, offset = 0;
    SoundComponentData info;
    static unsigned char read[400];
    HFSUniStr255 fork;
    FSGetDataForkName(&fork);
    FSFindFolder(kUserDomain, kTemporaryFolderType, true, &folder);
    if (!FSMakeFSRefUnicode(&folder, name.length, name.unicode, 0, &file)) FSDeleteObject(&file);
    FSCreateFileUnicode(&folder, name.length, name.unicode, 0, NULL, &file, NULL);
    FSOpenFork(&file, fork.length, fork.unicode, fsRdWrPerm, &ref);
    err = SetupAIFFHeader(ref, 2, RATE, 8, 'MAC6', bytes, 200);
    FSWrite(ref, &bytes, packets);
    SetFPos(ref, fsFromStart, 0);
    printf("file: %d, parse %d", err, ParseAIFFHeader(ref, &info, (unsigned long *)&frame_count, (unsigned long *)&offset));
    SetFPos(ref, fsFromStart, offset);
    bytes = sizeof(read);
    FSRead(ref, &bytes, read);
    FSCloseFork(ref);
    FSDeleteObject(&file);
    memset(&c, 0, sizeof(c));
    c.samplePtr = (Ptr)read;
    c.sampleRate = info.sampleRate;
    c.encode = cmpSH;
    c.numChannels = info.numChannels;
    c.numFrames = frame_count;
    c.format = info.format;
    c.compressionID = fixedCompression;
    c.sampleSize = info.sampleSize;
    command(chan, bufferCmd, 0, (long)&c);
    pull(40);
    printf(", %s %ld packets, %d frames %08lx\n", fourcc(info.format), frame_count, frames, checksum());
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    static const ProcPtr procs[9] = {(ProcPtr)DeviceInit,    (ProcPtr)DeviceAdd,   (ProcPtr)DeviceRemove,
                                     (ProcPtr)DeviceGetInfo, (ProcPtr)DeviceSetInfo, (ProcPtr)DeviceStart,
                                     (ProcPtr)DeviceStop,    (ProcPtr)DevicePause, (ProcPtr)DevicePlay};
    static const ProcInfoType infos[9] = {0x3F0, 0x3F0, 0x3F0, 0x3FF0, 0x3FF0, 0xEF0, 0xEF0, 0xEF0, 0x3FF0};
    for (int i = 0; i < 9; ++i) upps[i] = NewComponentFunctionUPP(procs[i], infos[i]);
    for (int i = 0; i < 2000; ++i) ramp[i] = (short)(i + 1);

    ComponentDescription cd = {kSoundOutputDeviceType, 'S32t', 'S32 ', 0, 0};
    Component device = RegisterComponent(&cd, NewComponentRoutineUPP(DeviceDispatch), 0, NULL, NULL, NULL);
    printf("registered %d\n", device != NULL);

    SndChannelPtr chan = NULL;
    printf("no device %d\n", SndNewChannel(&chan, kUseOptionalOutputDevice, 0, NULL));
    printf("not a device %d\n", SndNewChannel(&chan, kUseOptionalOutputDevice, 0x12345, NULL));
    OSErr err = SndNewChannel(&chan, kUseOptionalOutputDevice, (long)device, NewSndCallBackUPP(channel_callback));
    printf("new channel %d, channel %d\n", err, chan != NULL);
    if (err || !chan || !mixer) return 1;
    status("new", chan);

    SoundComponentDataPtr data = NULL;
    err = SoundComponentGetSourceData(mixer, &data);
    printf("nothing to play: %d, %s %d channels %d bits %08lx Hz %ld samples\n", err, fourcc(data->format),
           data->numChannels, data->sampleSize, data->sampleRate, data->sampleCount);
    unsigned long value = 0;
    printf("mixer: volume %ld", SoundComponentGetInfo(mixer, source_id, siVolume, &value));
    printf(" %08lx, without a source %ld", value, SoundComponentGetInfo(mixer, NULL, siVolume, &value));
    printf(", sample rate %ld\n", SoundComponentGetInfo(mixer, source_id, siSampleRate, &value));

    printf("-- one buffer\n");
    ExtSoundHeader h = extended(ramp, 100);
    command(chan, bufferCmd, 0, (long)&h);
    command(chan, callBackCmd, 7, 1);
    status("playing", chan);
    printf("callbacks before pulling %d\n", callbacks);
    int n = pull(8);
    printf("pulls with sound %d\n", n);
    heard("one buffer", 4);
    printf("last sample %d\n", left[frames - 1]);
    status("played", chan);

    printf("-- two buffers\n");
    h.numFrames = 5;
    command(chan, bufferCmd, 0, (long)&h);
    ExtSoundHeader second = extended(ramp + 50, 5);
    command(chan, bufferCmd, 0, (long)&second);
    command(chan, callBackCmd, 8, 2);
    pull(8);
    heard("two buffers", 12);
    h.numFrames = 0;
    command(chan, bufferCmd, 0, (long)&h);
    command(chan, callBackCmd, 9, 3);
    status("an empty buffer", chan);
    pull(8);
    heard("empty", 1);

    trace = 0;
    printf("-- formats\n");
    static unsigned char bytes[128];
    for (int i = 0; i < 128; ++i) bytes[i] = (unsigned char)(i * 4 + 1);
    static const struct {
        const char *label;
        OSType format;
        short id, bits;
        int frames;
    } formats[] = {
        {"'NONE' 16", 'NONE', fixedCompression, 16, 4}, {"'NONE' 16 not compressed", 'NONE', notCompressed, 16, 4},
        {"'NONE' 8", 'NONE', fixedCompression, 8, 4},   {"'twos' 16", 'twos', fixedCompression, 16, 4},
        {"'twos' 8", 'twos', fixedCompression, 8, 4},   {"'sowt' 16", 'sowt', fixedCompression, 16, 4},
        {"'sowt' 8", 'sowt', fixedCompression, 8, 4},   {"'raw ' 8", 'raw ', fixedCompression, 8, 4},
        {"'raw ' 16 not compressed", 'raw ', notCompressed, 16, 4},
        {"'in24'", 'in24', fixedCompression, 16, 4},    {"'in32'", 'in32', fixedCompression, 16, 4},
        {"'ulaw'", 'ulaw', fixedCompression, 16, 4},    {"'alaw'", 'alaw', fixedCompression, 16, 4},
        {"'ima4'", 'ima4', fixedCompression, 16, 1},    {"'zzzz'", 'zzzz', fixedCompression, 16, 4},
        {"compression 7", 'NONE', 7, 16, 4},
    };
    CmpSoundHeader c;
    for (unsigned i = 0; i < sizeof(formats) / sizeof(formats[0]); ++i) {
        memset(&c, 0, sizeof(c));
        c.samplePtr = (Ptr)bytes;
        c.numChannels = 1;
        c.sampleRate = RATE;
        c.encode = cmpSH;
        c.baseFrequency = kMiddleC;
        c.numFrames = formats[i].frames;
        c.format = formats[i].format;
        c.compressionID = formats[i].id;
        c.sampleSize = formats[i].bits;
        if (command(chan, bufferCmd, 0, (long)&c)) printf("  %s\n", formats[i].label);
        else pull(8), heard(formats[i].label, 6);
    }
    SoundHeader s = {(Ptr)bytes, 4, RATE, 0, 0, stdSH, kMiddleC, {0}};
    command(chan, bufferCmd, 0, (long)&s);
    pull(8);
    heard("standard header", 6);
    h.numFrames = 3;
    h.numChannels = 2;
    command(chan, bufferCmd, 0, (long)&h);
    pull(8);
    heard("stereo", 6);
    h.numChannels = 3;
    command(chan, bufferCmd, 0, (long)&h);
    h.numChannels = 1;
    h.encode = 0x20;
    command(chan, bufferCmd, 0, (long)&h);
    printf("at once: unknown encode %d\n", immediate(chan, bufferCmd, 0, (long)&h));
    h.encode = extSH;

    printf("-- volume\n");
    trace = 1;
    command(chan, volumeCmd, 0, 0x00400080);
    h.numFrames = 6;
    command(chan, bufferCmd, 0, (long)&h);
    pull(8);
    heard("half and a quarter", 6);
    printf("volume %08lx\n", asked(chan, getVolumeCmd));
    command(chan, volumeCmd, 0, 0x01000100);
    immediate(chan, ampCmd, 128, 0);
    command(chan, bufferCmd, 0, (long)&second);
    pull(8);
    heard("amplitude 128", 5);
    printf("volume %08lx, amplitude %lx\n", asked(chan, getVolumeCmd), asked(chan, getAmpCmd));
    immediate(chan, ampCmd, 0, 0);
    immediate(chan, ampCmd, 300, 0);
    printf("amplitude %lx\n", asked(chan, getAmpCmd));
    immediate(chan, ampCmd, 255, 0);
    static short loud[4] = {30000, -30000, 20000, -20000};
    ExtSoundHeader l = extended(loud, 4);
    command(chan, volumeCmd, 0, 0x01000200);
    command(chan, bufferCmd, 0, (long)&l);
    pull(8);
    heard("twice as loud on the left", 4);
    command(chan, volumeCmd, 0, 0x01000100);
    trace = 0;

    printf("-- rates\n");
    static const UnsignedFixed rates[] = {rate11025hz, rate22khz, rate44khz, rate48khz};
    h.numFrames = 1000;
    for (int i = 0; i < 4; ++i) {
        h.sampleRate = rates[i];
        command(chan, bufferCmd, 0, (long)&h);
        pull(200);
        double wanted = 1000 * 22050.0 / (rates[i] / 65536.0);
        printf("1000 samples at %lu Hz: about %.0f frames %d\n", rates[i] >> 16, wanted,
               frames > wanted - 25 && frames < wanted + 25);
    }
    h.sampleRate = RATE;
    trace = 1;
    immediate(chan, rateMultiplierCmd, 0, 0x20000);
    command(chan, bufferCmd, 0, (long)&h);
    printf("rate multiplier %lx, rate %lx\n", asked(chan, getRateMultiplierCmd), asked(chan, getRateCmd));
    pull(1);
    immediate(chan, rateMultiplierCmd, 0, 0x10000);
    pull(200);
    printf("twice as fast for one pull: about 872 frames %d\n", frames > 850 && frames < 890);
    command(chan, bufferCmd, 0, (long)&h);
    immediate(chan, rateCmd, 0, 0x20000);
    printf("rate %lx, rate multiplier %lx\n", asked(chan, getRateCmd), asked(chan, getRateMultiplierCmd));
    immediate(chan, rateCmd, 0, 0);
    n = pull(3);
    printf("rate 0: %d pulls with %d frames, rate %lx\n", n, frames, asked(chan, getRateCmd));
    status("rate 0", chan);
    immediate(chan, quietCmd, 0, 0);
    command(chan, bufferCmd, 0, (long)&second);
    printf("rate of the next buffer %lx\n", asked(chan, getRateCmd));
    pull(8);
    trace = 0;

    printf("-- at once over another\n");
    pulls = 0;
    h.numFrames = 100;
    command(chan, bufferCmd, 0, (long)&h);
    command(chan, callBackCmd, 10, 0);
    pull(1);
    immediate(chan, bufferCmd, 0, (long)&second);
    pull(8);
    heard("the second instead", 5);
    pulls = 0;
    immediate(chan, callBackCmd, 11, 0);
    command(chan, callBackCmd, 12, 0);

    printf("-- quiet\n");
    h.numFrames = 100;
    command(chan, bufferCmd, 0, (long)&h);
    command(chan, callBackCmd, 13, 0);
    command(chan, bufferCmd, 0, (long)&second);
    command(chan, callBackCmd, 14, 0);
    command(chan, bufferCmd, 0, (long)&second);
    pull(1);
    printf("quiet %d\n", immediate(chan, quietCmd, 0, 0));
    pull(8);
    printf("frames after quiet %d, queue from %d to %d\n", frames, chan->qHead, chan->qTail);
    command(chan, nullCmd, 0, 0);
    pull(8);
    heard("another command goes on", 5);

    printf("-- flush\n");
    command(chan, bufferCmd, 0, (long)&h);
    command(chan, callBackCmd, 15, 0);
    immediate(chan, flushCmd, 0, 0);
    status("flushed", chan);
    pull(8);
    heard("flush lets the sound end", 1);

    printf("-- pause\n");
    command(chan, bufferCmd, 0, (long)&h);
    command(chan, callBackCmd, 16, 0);
    immediate(chan, pauseCmd, 0, 0);
    pull(8);
    heard("pause lets the sound end", 1);
    status("paused", chan);
    printf("resume\n");
    immediate(chan, resumeCmd, 0, 0);
    status("resumed", chan);

    printf("-- notes\n");
    trace = 1;
    h.loopStart = 20;
    h.loopEnd = 60;
    command(chan, soundCmd, 0, (long)&h);
    status("a voice", chan);
    command(chan, freqCmd, 0, kMiddleC);
    trace = 0;
    pull(4);
    printf("looping note: %d frames, %d %d %d\n", frames, left[59], left[60], left[100]);
    immediate(chan, quietCmd, 0, 0);
    command(chan, bufferCmd, 0, (long)&h);
    pull(4);
    printf("a buffer does not loop: %d frames\n", frames);
    h.loopStart = h.loopEnd = 0;
    command(chan, soundCmd, 0, (long)&h);
    command(chan, freqCmd, 0, kMiddleC + 12);
    pull(4);
    printf("an octave up: %d frames\n", frames);

    printf("-- other commands\n");
    static const short others[] = {nullCmd, 1, 2, 6, availableCmd, versionCmd, 26, timbreCmd, waveTableCmd, 61, 90, 200};
    for (unsigned i = 0; i < sizeof(others) / sizeof(others[0]); ++i) {
        long reply[2] = {0x55555555, 0x55555555};
        err = immediate(chan, others[i], 0, (long)reply);
        printf("command %d: %d, replies %d\n", others[i], err, reply[0] != 0x55555555);
    }
    static ScheduledSoundHeader scheduled;
    scheduled.u.extHeader = second;
    scheduled.flags = kScheduledSoundDoCallBack;
    scheduled.callBackParam1 = 17;
    scheduled.callBackParam2 = 18;
    command(chan, scheduledSoundCmd, 0, (long)&scheduled);
    pull(8);
    heard("scheduled sound", 5);
    SCStatus st;
    printf("short status %d, no channel %d\n", SndChannelStatus(chan, 10, &st), SndChannelStatus(NULL, sizeof(st), &st));

    printf("-- sound resources\n");
    for (int k = 0; k < 6; ++k) {
        Handle snd = NewHandleClear(200);
        short *p = (short *)*snd, format = k < 3 ? 1 : 2, at = format == 1 ? 5 : 2;
        p[0] = format;
        if (format == 1) p[1] = 1, p[2] = 5, p[4] = 0x80;
        p[at] = k % 3 ? 2 : 1;
        SndCommand *cmd = (SndCommand *)(p + at + 1);
        long offset = (at + 1) * 2 + p[at] * sizeof(SndCommand);
        cmd[0].cmd = (k % 3 == 2 ? bufferCmd : soundCmd) | 0x8000;
        cmd[0].param2 = offset;
        if (p[at] == 2) {
            cmd[1].cmd = k % 3 == 2 ? callBackCmd : freqCmd;
            cmd[1].param1 = 20 + k;
            cmd[1].param2 = kMiddleC + 12;
        }
        SoundHeader *header = (SoundHeader *)(*snd + offset);
        *header = s;
        header->samplePtr = NULL;
        header->length = 10;
        memcpy(header->sampleArea, bytes, 10);
        err = SndPlay(chan, (SndListHandle)snd, true);
        pull(8);
        printf("format %d with commands %d %d: %d", format, cmd[0].cmd & 0x7fff, p[at] > 1 ? cmd[1].cmd : 0, err);
        heard("", 5);
        immediate(chan, flushCmd, 0, 0);
        immediate(chan, quietCmd, 0, 0);
        DisposeHandle(snd);
    }

    printf("-- MACE\n");
    compressed_sound(chan);

    printf("-- a full queue\n");
    command(chan, bufferCmd, 0, (long)&h);
    SndCommand nothing = {nullCmd, 0, 0};
    for (n = 0; n < 1000 && !(err = SndDoCommand(chan, &nothing, true)); ++n) {}
    printf("%d commands fit, then %d\n", n, err);
    trace = 1;
    printf("dispose %d\n", SndDisposeChannel(chan, true));
    return 0;
}
