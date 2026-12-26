// sdk: 10.6
// AUGraph connections and subgraphs, MusicDevice calls on the DLS synth, AudioComponentInstanceCanDo,
// AudioCodec decoding and encoding through the host's IMA4 codecs, AudioHardwareService queries and
// AudioDeviceRead. Expected values come from the same program built natively for the host, except
// that a CFStringRef property is 4 bytes and an AudioFormatInfo 48 for the guest (8 and 56 on the
// host); the i386-only section plays the synth through a graph with a default output, muted, and
// reads the capture statistics.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <AudioUnit/AudioCodec.h>
#include <CoreAudio/CoreAudio.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#if defined(__i386__)
#include "audio_check.h"
#endif

static void graphs(void)
{
    AUGraph graph = NULL;
    printf("new graph: %d\n", (int)NewAUGraph(&graph));
    AudioComponentDescription mixer = {kAudioUnitType_Mixer, kAudioUnitSubType_StereoMixer, kAudioUnitManufacturer_Apple, 0, 0};
    AudioComponentDescription out = {kAudioUnitType_Output, kAudioUnitSubType_GenericOutput, kAudioUnitManufacturer_Apple, 0, 0};
    AUNode a = 0, b = 0;
    AUGraphAddNode(graph, &mixer, &a);
    AUGraphAddNode(graph, &out, &b);
    printf("connect: %d\n", (int)AUGraphConnectNodeInput(graph, a, 0, b, 0));
    UInt32 count = 99;
    printf("connections: %d %u\n", (int)AUGraphGetNumberOfConnections(graph, &count), (unsigned)count);
    AUNode source = -1, dest = -1;
    UInt32 output = 99, input = 99;
    OSStatus s = AUGraphGetConnectionInfo(graph, 0, &source, &output, &dest, &input);
    printf("connection 0: %d source matches %d output %u dest matches %d input %u\n", (int)s, source == a,
           (unsigned)output, dest == b, (unsigned)input);
    printf("connection 7: %d\n", (int)AUGraphGetConnectionInfo(graph, 7, &source, &output, &dest, &input));
    count = 99;
    printf("node connections: %d %u\n", (int)AUGraphCountNodeConnections(graph, b, &count), (unsigned)count);
    AudioUnitNodeConnection list[4];
    memset(list, 0xee, sizeof(list));
    count = 4;
    s = AUGraphGetNodeConnections(graph, a, list, &count);
    printf("node connection list: %d %u source matches %d dest matches %d output %u input %u\n", (int)s,
           (unsigned)count, list[0].sourceNode == a, list[0].destNode == b, (unsigned)list[0].sourceOutputNumber,
           (unsigned)list[0].destInputNumber);
    AUNode sub = 0;
    printf("new subgraph node: %d\n", (int)AUGraphNewNodeSubGraph(graph, &sub));
    Boolean flag = 9;
    printf("subgraph node is subgraph: %d %d\n", (int)AUGraphIsNodeSubGraph(graph, sub, &flag), flag);
    flag = 9;
    printf("mixer node is subgraph: %d %d\n", (int)AUGraphIsNodeSubGraph(graph, a, &flag), flag);
    AUGraph inner = NULL, again = NULL;
    s = AUGraphGetNodeInfoSubGraph(graph, sub, &inner);
    printf("subgraph: %d %s\n", (int)s, inner ? "non-null" : "null");
    AUGraphGetNodeInfoSubGraph(graph, sub, &again);
    printf("subgraph is the same object twice: %s\n", inner == again ? "yes" : "no");
    AUNode innerNode = 0;
    printf("add to subgraph: %d\n", (int)AUGraphAddNode(inner, &mixer, &innerNode));
    count = 99;
    printf("subgraph nodes: %d %u\n", (int)AUGraphGetNodeCount(inner, &count), (unsigned)count);
    count = 99;
    printf("outer nodes: %d %u\n", (int)AUGraphGetNodeCount(graph, &count), (unsigned)count);
    printf("dispose: %d\n", (int)DisposeAUGraph(graph));
}

static AudioUnit synth_unit(void)
{
    AudioComponentDescription d = {kAudioUnitType_MusicDevice, kAudioUnitSubType_DLSSynth, kAudioUnitManufacturer_Apple,
                                   0, 0};
    AudioComponent comp = AudioComponentFindNext(NULL, &d);
    AudioUnit unit = NULL;
    if (comp) AudioComponentInstanceNew(comp, &unit);
    return unit;
}

static double render_peak(AudioUnit unit, int blocks)
{
    static float left[512], right[512];
    struct {
        UInt32 n;
        AudioBuffer b[2];
    } list;
    double peak = 0;
    AudioTimeStamp time;
    memset(&time, 0, sizeof(time));
    time.mFlags = kAudioTimeStampSampleTimeValid;
    for (int k = 0; k < blocks; ++k) {
        list.n = 2;
        list.b[0].mNumberChannels = 1;
        list.b[0].mDataByteSize = sizeof(left);
        list.b[0].mData = left;
        list.b[1].mNumberChannels = 1;
        list.b[1].mDataByteSize = sizeof(right);
        list.b[1].mData = right;
        AudioUnitRenderActionFlags flags = 0;
        if (AudioUnitRender(unit, &flags, &time, 0, 512, (AudioBufferList *)&list)) return -1;
        for (int i = 0; i < 512; ++i) {
            if (fabs(left[i]) > peak) peak = fabs(left[i]);
        }
        time.mSampleTime += 512;
    }
    return peak;
}

static void synth(void)
{
    AudioUnit unit = synth_unit();
    printf("synth: %s\n", unit ? "yes" : "no");
    if (!unit) return;
    printf("can do render: %d\n", AudioComponentInstanceCanDo(unit, kAudioUnitRenderSelect));
    printf("can do selector 999: %d\n", AudioComponentInstanceCanDo(unit, 999));
    printf("initialize: %d\n", (int)AudioUnitInitialize(unit));
    printf("silent before a note: %s\n", render_peak(unit, 4) == 0 ? "yes" : "no");
    printf("note on: %d\n", (int)MusicDeviceMIDIEvent(unit, 0x90, 60, 100, 0));
    printf("sounds after the note: %s\n", render_peak(unit, 8) > 0.01 ? "yes" : "no");
    printf("note off: %d\n", (int)MusicDeviceMIDIEvent(unit, 0x80, 60, 0, 0));
    printf("prepare instrument: %d\n", (int)MusicDevicePrepareInstrument(unit, 0));
    printf("release instrument: %d\n", (int)MusicDeviceReleaseInstrument(unit, 0));
    const UInt8 gm_on[] = {0xf0, 0x7e, 0x7f, 0x09, 0x01, 0xf7};
    printf("sysex: %d\n", (int)MusicDeviceSysEx(unit, gm_on, sizeof(gm_on)));
    MusicDeviceNoteParams params;
    params.argCount = 2;
    params.mPitch = 64;
    params.mVelocity = 90;
    NoteInstanceID note = 0xffffffff;
    OSStatus s = MusicDeviceStartNote(unit, kMusicNoteEvent_UseGroupInstrument, 0, &note, 0, &params);
    printf("start note: %d id set %s\n", (int)s, note != 0xffffffff ? "yes" : "no");
    printf("start note sounds: %s\n", render_peak(unit, 8) > 0.01 ? "yes" : "no");
    printf("stop note: %d\n", (int)MusicDeviceStopNote(unit, 0, note, 0));
    AudioComponentInstanceDispose(unit);
}

static void ima4_packet(unsigned char *p)
{
    p[0] = 0x00;
    p[1] = 0x10;
    for (int k = 0; k < 32; ++k) p[2 + k] = (unsigned char)((k * 37 + 0x41) & 0xff);
}

static AudioCodec open_codec(OSType type, OSType sub)
{
    AudioComponentDescription d = {type, sub, kAudioUnitManufacturer_Apple, 0, 0};
    AudioComponent comp = AudioComponentFindNext(NULL, &d);
    AudioCodec codec = NULL;
    if (comp) AudioComponentInstanceNew(comp, &codec);
    return codec;
}

static void codecs(void)
{
    AudioCodec dec = open_codec(kAudioDecoderComponentType, kAudioFormatAppleIMA4);
    printf("ima4 decoder: %s\n", dec ? "yes" : "no");
    if (!dec) return;
    UInt32 size = 0;
    Boolean writable = 9;
    printf("name info: %d size %u\n", (int)AudioCodecGetPropertyInfo(dec, kAudioCodecPropertyNameCFString, &size, &writable),
           (unsigned)size);
    CFStringRef name = NULL;
    size = sizeof(name);
    OSStatus s = AudioCodecGetProperty(dec, kAudioCodecPropertyNameCFString, &size, &name);
    printf("name: %d size %u is a string %s\n", (int)s, (unsigned)size,
           name && CFGetTypeID(name) == CFStringGetTypeID() ? "yes" : "no");
    if (name) CFRelease(name);
    printf("format info size: %d %u\n", (int)AudioCodecGetPropertyInfo(dec, kAudioCodecPropertyFormatInfo, &size, NULL),
           (unsigned)size);
    AudioFormatInfo info;
    memset(&info, 0, sizeof(info));
    info.mASBD.mFormatID = kAudioFormatAppleIMA4;
    info.mASBD.mSampleRate = 44100;
    info.mASBD.mChannelsPerFrame = 1;
    size = sizeof(info);
    s = AudioCodecGetProperty(dec, kAudioCodecPropertyFormatInfo, &size, &info);
    printf("format info: %d size %u bytes/packet %u frames/packet %u\n", (int)s, (unsigned)size,
           (unsigned)info.mASBD.mBytesPerPacket, (unsigned)info.mASBD.mFramesPerPacket);
    AudioStreamBasicDescription in = {44100, kAudioFormatAppleIMA4, 0, 34, 64, 0, 1, 0, 0};
    AudioStreamBasicDescription pcm = {44100, kAudioFormatLinearPCM,
                                       kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 2, 1, 2, 1, 16, 0};
    printf("initialize: %d\n", (int)AudioCodecInitialize(dec, &in, &pcm, NULL, 0));
    UInt32 is_init = 9;
    size = sizeof(is_init);
    printf("is initialized: %d %u\n", (int)AudioCodecGetProperty(dec, kAudioCodecPropertyIsInitialized, &size, &is_init),
           (unsigned)is_init);
    unsigned char packets[3 * 34];
    for (int k = 0; k < 3; ++k) ima4_packet(packets + 34 * k);
    UInt32 bytes = sizeof(packets), count = 3;
    s = AudioCodecAppendInputData(dec, packets, &bytes, &count, NULL);
    printf("append: %d bytes %u packets %u\n", (int)s, (unsigned)bytes, (unsigned)count);
    SInt16 samples[256];
    memset(samples, 0, sizeof(samples));
    bytes = sizeof(samples);
    count = 128;
    UInt32 status = 99;
    s = AudioCodecProduceOutputPackets(dec, samples, &bytes, &count, NULL, &status);
    printf("produce: %d bytes %u packets %u status %u\n", (int)s, (unsigned)bytes, (unsigned)count, (unsigned)status);
    printf("samples:");
    for (int k = 0; k < 8; ++k) printf(" %d", samples[k]);
    printf(" ... %d %d\n", samples[63], samples[127]);
    printf("reset: %d\n", (int)AudioCodecReset(dec));
    printf("uninitialize: %d\n", (int)AudioCodecUninitialize(dec));
    AudioComponentInstanceDispose(dec);

    AudioCodec enc = open_codec(kAudioEncoderComponentType, kAudioFormatAppleIMA4);
    printf("ima4 encoder: %s\n", enc ? "yes" : "no");
    if (!enc) return;
    printf("encoder initialize: %d\n", (int)AudioCodecInitialize(enc, &pcm, &in, NULL, 0));
    SInt16 sine[640];
    for (int k = 0; k < 640; ++k) sine[k] = (SInt16)(8000 * sin(k * 0.05));
    bytes = sizeof(sine);
    count = 640;
    s = AudioCodecAppendInputData(enc, sine, &bytes, &count, NULL);
    printf("encoder append: %d bytes %u packets %u\n", (int)s, (unsigned)bytes, (unsigned)count);
    unsigned char coded[34 * 12];
    bytes = sizeof(coded);
    count = 12;
    status = 99;
    s = AudioCodecProduceOutputPackets(enc, coded, &bytes, &count, NULL, &status);
    printf("encoder produce: %d bytes %u packets %u status %u first %02x %02x\n", (int)s, (unsigned)bytes,
           (unsigned)count, (unsigned)status, coded[0], coded[1]);
    UInt32 settable = 0;
    Boolean w = 0;
    s = AudioCodecGetPropertyInfo(enc, kAudioCodecPropertySettings, &settable, &w);
    printf("settings info: %d size %u\n", (int)s, (unsigned)settable);
    AudioComponentInstanceDispose(enc);
}

static void services(void)
{
    AudioObjectPropertyAddress where = {kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal,
                                        kAudioObjectPropertyElementMaster};
    printf("service has default output: %d\n", AudioHardwareServiceHasProperty(kAudioObjectSystemObject, &where));
    UInt32 size = 0;
    OSStatus s = AudioHardwareServiceGetPropertyDataSize(kAudioObjectSystemObject, &where, 0, NULL, &size);
    printf("service default output size: %d %u\n", (int)s, (unsigned)size);
    Boolean settable = 9;
    s = AudioHardwareServiceIsPropertySettable(kAudioObjectSystemObject, &where, &settable);
    printf("service default output settable: %d %d\n", (int)s, settable);
    AudioObjectPropertyAddress bogus = {'bogs', kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMaster};
    printf("service has bogus property: %d\n", AudioHardwareServiceHasProperty(kAudioObjectSystemObject, &bogus));
    AudioObjectPropertyAddress volume = {kAudioHardwareServiceDeviceProperty_VirtualMasterVolume,
                                         kAudioDevicePropertyScopeOutput, kAudioObjectPropertyElementMaster};
    Float32 level = -1;
    size = sizeof(level);
    s = AudioHardwareServiceGetPropertyData(0x7ffffff0, &volume, 0, NULL, &size, &level);
    printf("service volume of an unknown device: %s\n", s ? "error" : "ok");
    AudioDeviceID device = 0;
    struct {
        UInt32 n;
        AudioBuffer b[1];
    } list = {1, {{1, 0, NULL}}};
    AudioTimeStamp when;
    memset(&when, 0, sizeof(when));
    s = AudioDeviceRead(kAudioDeviceUnknown, &when, (AudioBufferList *)&list);
    printf("read from an unknown device: %s\n", s ? "error" : "ok");
    (void)device;
}

#if defined(__i386__)
static void played_synth(void)
{
    if (!audio_check_muted()) return;
    AUGraph graph = NULL;
    NewAUGraph(&graph);
    AudioComponentDescription synth_d = {kAudioUnitType_MusicDevice, kAudioUnitSubType_DLSSynth, kAudioUnitManufacturer_Apple,
                                    0, 0};
    AudioComponentDescription out_d = {kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput, kAudioUnitManufacturer_Apple,
                                  0, 0};
    AUNode synth_node, out_node;
    AUGraphAddNode(graph, &synth_d, &synth_node);
    AUGraphAddNode(graph, &out_d, &out_node);
    AUGraphConnectNodeInput(graph, synth_node, 0, out_node, 0);
    AUGraphOpen(graph);
    AUGraphInitialize(graph);
    AudioUnit unit = NULL;
    AUGraphNodeInfo(graph, synth_node, NULL, &unit);
    printf("played synth start: %d\n", (int)AUGraphStart(graph));
    MusicDeviceMIDIEvent(unit, 0x90, 69, 120, 0);
    usleep(600000);
    MusicDeviceMIDIEvent(unit, 0x80, 69, 0, 0);
    printf("played synth stop: %d\n", (int)AUGraphStop(graph));
    DisposeAUGraph(graph);
    audio_check_taps("played synth");
}
#endif

int main(void)
{
    graphs();
    synth();
    codecs();
    services();
#if defined(__i386__)
    played_synth();
#endif
    return 0;
}
