// sdk: 10.6
// MusicPlayer.h's standard MIDI file calls and AUMIDIController.h. Expected results come from
// the MacOSX10.6.sdk headers: MusicPlayer.h (MusicSequenceLoadSMFData, MusicSequenceSaveSMF and
// "inResolution ... pass in zero to use default (480 PPQ, normally)", MusicSequenceGetTrackCount
// "exclude the tempo track", MusicSequenceGetSecondsForBeats "uses the sequence's tempo events",
// MIDINoteMessage) and AUMIDIController.h (inVirtualDestinationName "null to create no virtual
// destination", MapEventToParameter, UnmapAudioUnit "will remove any mapping held by this
// controller to the specified audio unit"), and from the Standard MIDI File format the files
// are written in (MThd/MTrk chunks, variable-length deltas, FF 51 tempo, FF 2F end of track).
// The control-to-parameter scaling is Mac OS X 10.7.5's. Nothing is played: no graph is started.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <AudioToolbox/AUMIDIController.h>
#include <CoreServices/CoreServices.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const unsigned char smf[] = {
    'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0x01, 0xe0,
    'M', 'T', 'r', 'k', 0, 0, 0, 20,
    0x00, 0xff, 0x51, 0x03, 0x07, 0xa1, 0x20,
    0x00, 0x90, 0x3c, 0x64,
    0x83, 0x60, 0x80, 0x3c, 0x40,
    0x00, 0xff, 0x2f, 0x00,
};

static void describe(const char *label, MusicSequence seq)
{
    UInt32 tracks = 99;
    OSStatus s = seq ? MusicSequenceGetTrackCount(seq, &tracks) : -1;
    printf("%s: track count %d (%u)\n", label, (int)s, (unsigned)tracks);
    MusicTrack track = NULL;
    if (!seq || MusicSequenceGetIndTrack(seq, 0, &track) || !track) {
        printf("%s: no first track\n", label);
        return;
    }
    MusicEventIterator it = NULL;
    if (NewMusicEventIterator(track, &it) || !it) {
        printf("%s: no iterator\n", label);
        return;
    }
    Boolean has = false;
    MusicEventIteratorHasCurrentEvent(it, &has);
    MusicTimeStamp when = -1;
    MusicEventType type = 0;
    const void *data = NULL;
    UInt32 size = 0;
    if (has && MusicEventIteratorGetEventInfo(it, &when, &type, &data, &size) == noErr && data &&
        type == kMusicEventType_MIDINoteMessage) {
        const MIDINoteMessage *note = data;
        printf("%s: first event at %.2f note channel %u note %u velocity %u release %u duration %.2f\n", label,
               when, note->channel, note->note, note->velocity, note->releaseVelocity, note->duration);
    } else {
        printf("%s: first event has %d type %u\n", label, has, (unsigned)type);
    }
    MusicEventIteratorNextEvent(it);
    has = true;
    MusicEventIteratorHasCurrentEvent(it, &has);
    printf("%s: one event: %s\n", label, has ? "no" : "yes");
    DisposeMusicEventIterator(it);
    Float64 seconds = -1;
    MusicSequenceGetSecondsForBeats(seq, 2.0, &seconds);
    printf("%s: two beats last %.3f s\n", label, seconds);
}

static void set_param(AudioUnit unit, Float32 value)
{
    AudioUnitSetParameter(unit, kMultiChannelMixerParam_Volume, kAudioUnitScope_Input, 0, value, 0);
}

static Float32 get_param(AudioUnit unit)
{
    Float32 value = -1;
    AudioUnitGetParameter(unit, kMultiChannelMixerParam_Volume, kAudioUnitScope_Input, 0, &value);
    return value;
}

static OSStatus send(AUMIDIControllerRef ctl, Byte status, Byte data1, Byte data2)
{
    MIDIPacketList list;
    memset(&list, 0, sizeof(list));
    list.numPackets = 1;
    list.packet[0].timeStamp = 0;
    list.packet[0].length = 3;
    list.packet[0].data[0] = status;
    list.packet[0].data[1] = data1;
    list.packet[0].data[2] = data2;
    return AUMIDIControllerHandleMIDI(ctl, &list);
}

int main(void)
{
    const char *tmp = getenv("TMPDIR");
    char path[1024];
    snprintf(path, sizeof(path), "%s%sscp-music.mid", tmp ? tmp : "/tmp/", tmp && tmp[strlen(tmp) - 1] == '/' ? "" : "/");
    unlink(path);

    MusicSequence seq = NULL;
    OSStatus s = NewMusicSequence(&seq);
    printf("new sequence: %d %s\n", (int)s, seq ? "made" : "none");
    CFDataRef data = CFDataCreate(NULL, smf, sizeof(smf));
    s = seq ? MusicSequenceLoadSMFData(seq, data) : -1;
    printf("load SMF data: %d\n", (int)s);
    describe("loaded", seq);

    FILE *f = fopen(path, "wb");
    if (f) fclose(f);
    FSSpec spec;
    memset(&spec, 0, sizeof(spec));
    FSRef ref;
    Boolean dir = false;
    s = FSPathMakeRef((const UInt8 *)path, &ref, &dir);
    if (s == noErr) s = FSGetCatalogInfo(&ref, kFSCatInfoNone, NULL, NULL, &spec, NULL);
    printf("spec for the file: %d\n", (int)s);
    s = seq ? MusicSequenceSaveSMF(seq, &spec, 0) : -1;
    printf("save SMF: %d\n", (int)s);
    unsigned char head[22] = {0};
    f = fopen(path, "rb");
    size_t got = f ? fread(head, 1, sizeof(head), f) : 0;
    if (f) fclose(f);
    printf("saved file starts with MThd: %s, division %d\n", got >= 14 && !memcmp(head, "MThd", 4) ? "yes" : "no",
           got >= 14 ? head[12] << 8 | head[13] : -1);

    MusicSequence again = NULL;
    NewMusicSequence(&again);
    s = again ? MusicSequenceLoadSMF(again, &spec) : -1;
    printf("load SMF: %d\n", (int)s);
    describe("reloaded", again);
    if (again) DisposeMusicSequence(again);
    s = seq ? MusicSequenceLoadSMF(seq, NULL) : -1;
    printf("load SMF from NULL: %d\n", (int)s);
    if (seq) DisposeMusicSequence(seq);
    if (data) CFRelease(data);
    unlink(path);

    AUMIDIControllerRef ctl = NULL;
    s = AUMIDIControllerCreate(NULL, &ctl);
    printf("controller: %d %s\n", (int)s, ctl ? "made" : "none");
    AudioComponentDescription desc = {kAudioUnitType_Mixer, kAudioUnitSubType_MultiChannelMixer,
                                      kAudioUnitManufacturer_Apple, 0, 0};
    AudioComponent comp = AudioComponentFindNext(NULL, &desc);
    AudioUnit mixer = NULL;
    if (comp) AudioComponentInstanceNew(comp, &mixer);
    if (mixer) AudioUnitInitialize(mixer);
    printf("mixer: %s\n", mixer ? "made" : "none");
    if (ctl && mixer) {
        AudioUnitParameter param = {mixer, kMultiChannelMixerParam_Volume, kAudioUnitScope_Input, 0};
        s = AUMIDIControllerMapEventToParameter(ctl, 0xB0, 7, &param);
        printf("map control 7: %d\n", (int)s);
        set_param(mixer, 0.25f);
        s = send(ctl, 0xB0, 7, 127);
        printf("control 7 at 127: %d volume %.3f", (int)s, get_param(mixer));
        send(ctl, 0xB0, 7, 64);
        printf(", at 64: %.3f", get_param(mixer));
        send(ctl, 0xB0, 7, 1);
        printf(", at 1: %.5f\n", get_param(mixer));
        send(ctl, 0xB0, 7, 0);
        printf("control 7 at 0: volume %.3f\n", get_param(mixer));
        send(ctl, 0xB1, 7, 127);
        printf("control 7 on channel 2 leaves it: volume %.3f\n", get_param(mixer));
        send(ctl, 0xB0, 8, 127);
        printf("control 8 leaves it: volume %.3f\n", get_param(mixer));
        printf("map a note: %d, a bend: %d\n", (int)AUMIDIControllerMapEventToParameter(ctl, 0x90, 60, &param),
               (int)AUMIDIControllerMapEventToParameter(ctl, 0xE0, 0, &param));
        AudioComponentDescription low = {kAudioUnitType_Effect, kAudioUnitSubType_LowPassFilter,
                                         kAudioUnitManufacturer_Apple, 0, 0};
        AudioUnit filter = NULL;
        AudioComponentInstanceNew(AudioComponentFindNext(NULL, &low), &filter);
        AudioUnitInitialize(filter);
        AudioUnitParameter cutoff = {filter, kLowPassParam_CutoffFrequency, kAudioUnitScope_Global, 0};
        printf("map control 9 to a cutoff frequency: %d", (int)AUMIDIControllerMapEventToParameter(ctl, 0xB0, 9, &cutoff));
        for (int k = 0; k < 128; k += 42) {
            Float32 hz = 0;
            send(ctl, 0xB0, 9, (Byte)k);
            AudioUnitGetParameter(filter, cutoff.mParameterID, cutoff.mScope, 0, &hz);
            printf(" %.1f", hz);
        }
        printf("\n");
        AUMIDIControllerUnmapAudioUnit(ctl, filter);
        AudioComponentInstanceDispose(filter);
        s = AUMIDIControllerUnmapAudioUnit(ctl, mixer);
        send(ctl, 0xB0, 7, 127);
        printf("unmapped: %d volume %.3f\n", (int)s, get_param(mixer));
    }
    s = ctl ? AUMIDIControllerDispose(ctl) : -1;
    printf("dispose controller: %d\n", (int)s);
    if (mixer) AudioComponentInstanceDispose(mixer);
    return 0;
}
