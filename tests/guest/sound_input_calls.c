// sdk: 10.6
// The Sound Input Manager with no device open, a sound input component of the program's own, the state of the Sound Manager and
// what a converter can be told

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static int calls[0x200];

static pascal ComponentResult input_entry(ComponentParameters *p, Handle storage)
{
    if (p->what >= 0 && p->what < 0x200) calls[p->what]++;
    switch (p->what) {
    case kComponentOpenSelect:
    case kComponentCloseSelect:
        return noErr;
    case kSndInputReadAsyncSelect: return 101;
    case kSndInputReadSyncSelect: return 102;
    case kSndInputPauseRecordingSelect: return 103;
    case kSndInputResumeRecordingSelect: return 104;
    case kSndInputStopRecordingSelect: return 105;
    case kSndInputGetStatusSelect:
        *(short *)p->params[2] = 1;
        *(unsigned long *)p->params[1] = 2;
        *(unsigned long *)p->params[0] = 3;
        return 106;
    case kSndInputGetDeviceInfoSelect:
    case kSndInputSetDeviceInfoSelect: return 107 + (p->what == kSndInputSetDeviceInfoSelect);
    case kSndInputInitHardwareSelect: return 109;
    }
    return badComponentSelector;
}

static void tell(const char *what, SoundConverter sc, OSType selector, void *info)
{
    printf("%s %d\n", what, SoundConverterSetInfo(sc, selector, info));
}

int main(void)
{
    long bad = 0x7654321;
    short status = -9, meter = -9;
    unsigned long total = 9, recorded = 9, total_ms = 9, recorded_ms = 9;
    NumVersion v = SPBVersion();
    printf("version of the input manager %x\n", *(unsigned *)&v);
    printf("pause %d", SPBPauseRecording(bad));
    printf(" resume %d", SPBResumeRecording(bad));
    printf(" stop %d", SPBStopRecording(bad));
    printf(" close %d", SPBCloseDevice(bad));
    short on = 1;
    printf(" set %d", SPBSetDeviceInfo(bad, siLevelMeterOnOff, &on));
    printf(" get %d", SPBGetDeviceInfo(bad, siLevelMeterOnOff, &on));
    printf(" status %d\n", SPBGetRecordingStatus(bad, &status, &meter, &total, &recorded, &total_ms, &recorded_ms));
    printf("pause none %d resume none %d set none %d\n", SPBPauseRecording(0), SPBResumeRecording(0), SPBSetDeviceInfo(0, siLevelMeterOnOff, &on));
    printf("bytes %d milliseconds %d\n", SPBBytesToMilliseconds(bad, (long *)&total), SPBMillisecondsToBytes(bad, (long *)&total));
    printf("sign out %d %d\n", SPBSignOutDevice(0), SPBSignOutDevice(-77));

    SMStatus state;
    memset(&state, 0x55, sizeof(state));
    printf("sound manager %d", SndManagerStatus(sizeof(state), &state));
    printf(" max load %d channels %d load %d\n", state.smMaxCPULoad, state.smNumChannels, state.smCurCPULoad);
    SndChannelPtr channel = NULL;
    printf("channel %d", SndNewChannel(&channel, sampledSynth, initMono, NULL));
    memset(&state, 0x55, sizeof(state));
    printf(" status %d", SndManagerStatus(sizeof(state), &state));
    printf(" max load %d channels %d\n", state.smMaxCPULoad, state.smNumChannels);
    memset(&state, 0x55, sizeof(state));
    printf("short record %d", SndManagerStatus(2, &state));
    printf(" %x %x %x\n", (unsigned short)state.smMaxCPULoad, (unsigned short)state.smNumChannels, (unsigned short)state.smCurCPULoad);
    memset(&state, 0x55, sizeof(state));
    printf("empty record %d %x\n", SndManagerStatus(0, &state), (unsigned short)state.smMaxCPULoad);
    SndDisposeChannel(channel, true);

    SoundComponentData in = {0, k16BitNativeEndianFormat, 1, 16, 22050 << 16, 0, NULL, 0}, out = {0, k16BitNativeEndianFormat, 2, 16, rate44khz, 0, NULL, 0};
    SoundConverter sc = NULL;
    printf("converter %d\n", SoundConverterOpen(&in, &out, &sc));
    UInt32 value = 1;
    Boolean yes = true;
    tell("client accepts variable bit rate", sc, siClientAcceptsVBR, (void *)1);
    tell("decompression parameters", sc, siDecompressionParams, &value);
    tell("compression factor", sc, siCompressionFactor, &value);
    tell("sample rate converter quality", sc, siSampleRate, &value);
    tell("high quality", sc, 'hiqu', &yes);
    tell("no such selector", sc, 'zzzz', &value);
    tell("nothing", sc, siClientAcceptsVBR, NULL);
    SoundConverterClose(sc);
    static const OSType formats[] = {kMPEGLayer3Format, kIMACompression, kMACE6Compression, kULawCompression, k8BitOffsetBinaryFormat};
    for (int i = 0; i < 5; ++i) {
        in.format = formats[i];
        in.sampleRate = rate44khz;
        sc = NULL;
        printf("%.4s converter %d", (char *)&(UInt32){CFSwapInt32HostToBig(formats[i])}, SoundConverterOpen(&in, &out, &sc));
        printf(" variable %d", sc ? SoundConverterSetInfo(sc, siClientAcceptsVBR, (void *)1) : -1);
        if (i) printf(" parameters %d", sc ? SoundConverterSetInfo(sc, siDecompressionParams, &value) : -1);
        UnsignedFixed rate = rate22khz;
        printf(" rate %d\n", sc ? SoundConverterSetInfo(sc, siSampleRate, &rate) : -1);
        if (sc) SoundConverterClose(sc);
    }

    ComponentDescription d = {kSoundInputDeviceType, 'S32i', 'S32 ', 0, 0};
    Component c = RegisterComponent(&d, NewComponentRoutineUPP(input_entry), 0, NULL, NULL, NULL);
    ComponentInstance ci = OpenComponent(c);
    SndInputCmpParam param;
    memset(&param, 0, sizeof(param));
    printf("read %d", (int)SndInputReadAsync(ci, &param));
    printf(" %d", (int)SndInputReadSync(ci, &param));
    printf(" pause %d", (int)SndInputPauseRecording(ci));
    printf(" resume %d", (int)SndInputResumeRecording(ci));
    printf(" stop %d", (int)SndInputStopRecording(ci));
    status = 0, total = 0, recorded = 0;
    printf(" status %d", (int)SndInputGetStatus(ci, &status, &total, &recorded));
    printf(" %d %d %d", status, (int)total, (int)recorded);
    printf(" get %d set %d", (int)SndInputGetDeviceInfo(ci, siSampleRate, &value), (int)SndInputSetDeviceInfo(ci, siSampleRate, &value));
    printf(" init %d\n", (int)SndInputInitHardware(ci));
    ComponentInstance other = NULL;
    SoundComponentDataPtr actual = NULL;
    printf("sound component calls %d", (int)SoundComponentGetSource(ci, NULL, &other));
    printf(" %d", (int)SoundComponentSetSource(ci, NULL, NULL));
    printf(" %d", (int)SoundComponentSetOutput(ci, &in, &actual));
    printf(" %d\n", (int)SoundComponentInitOutputDevice(ci, 0));
    CloseComponent(ci);
    printf("no instance %d %d\n", (int)SndInputPauseRecording(NULL), (int)SoundComponentSetSource(NULL, NULL, NULL));
    return 0;
}
