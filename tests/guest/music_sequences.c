// sdk: 10.6
// Music sequences built by hand: every kind of event, iterators, edits between tracks, track properties, tempo, bars and
// beats, files in memory, and a player that is asked and set but never plays a note.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void events(const char *label, MusicTrack track)
{
    MusicEventIterator it = NULL;
    Boolean has = false;
    printf("%s:", label);
    if (NewMusicEventIterator(track, &it)) {
        printf(" no iterator\n");
        return;
    }
    while (!MusicEventIteratorHasCurrentEvent(it, &has) && has) {
        MusicTimeStamp at = -1;
        MusicEventType type = 0;
        const void *data = NULL;
        UInt32 size = 0;
        MusicEventIteratorGetEventInfo(it, &at, &type, &data, &size);
        printf(" %.3f/%u", at, (unsigned)type);
        if (type == kMusicEventType_MIDINoteMessage) printf("(%d %d %.2f)", ((const MIDINoteMessage *)data)->note, ((const MIDINoteMessage *)data)->velocity, ((const MIDINoteMessage *)data)->duration);
        else if (type == kMusicEventType_ExtendedTempo) printf("(%.1f)", ((const ExtendedTempoEvent *)data)->bpm);
        else if (type == kMusicEventType_MIDIChannelMessage) printf("(%02x %d %d)", ((const MIDIChannelMessage *)data)->status, ((const MIDIChannelMessage *)data)->data1, ((const MIDIChannelMessage *)data)->data2);
        else if (type == kMusicEventType_Meta) printf("(%d %d)", ((const MIDIMetaEvent *)data)->metaEventType, (int)((const MIDIMetaEvent *)data)->dataLength);
        else if (type == kMusicEventType_User) printf("(%d)", (int)((const MusicEventUserData *)data)->length);
        MusicEventIteratorNextEvent(it);
    }
    printf("\n");
    DisposeMusicEventIterator(it);
}
static void property(const char *label, MusicTrack t, UInt32 id, UInt32 size)
{
    UInt32 v[4] = {77, 77, 77, 77}, n = size;
    OSStatus err = MusicTrackGetProperty(t, id, v, &n);
    printf(" %s %d size %d", label, (int)err, (int)n);
    if (id == kSequenceTrackProperty_OffsetTime || id == kSequenceTrackProperty_TrackLength) printf(" %.2f", *(MusicTimeStamp *)v);
    else if (id == kSequenceTrackProperty_LoopInfo) printf(" %.2f x %d", *(MusicTimeStamp *)v, (int)v[2]);
    else printf(" %d", size == 1 ? *(Boolean *)v : size == 2 ? *(SInt16 *)v : (int)v[0]);
}

int main(void)
{
    MusicSequence seq = NULL;
    MusicTrack a = NULL, b = NULL, tempo = NULL;
    printf("new %d", (int)NewMusicSequence(&seq));
    UInt32 n = 99, index = 99;
    printf(" tracks %d %d", (int)MusicSequenceGetTrackCount(seq, &n), (int)n);
    printf(" add %d %d", (int)MusicSequenceNewTrack(seq, &a), (int)MusicSequenceNewTrack(seq, &b));
    MusicSequenceGetTrackCount(seq, &n);
    printf(" tracks %d tempo %d", (int)n, (int)MusicSequenceGetTempoTrack(seq, &tempo));
    printf(" index %d %d", (int)MusicSequenceGetTrackIndex(seq, b, &index), (int)index);
    index = 99;
    OSStatus err = MusicSequenceGetTrackIndex(seq, tempo, &index);
    printf(" of tempo %d %d\n", (int)err, (int)index);
    MusicSequence owner = NULL;
    MusicTrackGetSequence(a, &owner);
    printf("owner %d", owner == seq);
    MusicSequenceType kind = 0;
    err = MusicSequenceGetSequenceType(seq, &kind);
    printf(" type %d %.4s", (int)err, (char *)&(UInt32){CFSwapInt32HostToBig(kind)});
    MusicTrack missing = NULL;
    printf(" missing track %d\n", (int)MusicSequenceGetIndTrack(seq, 5, &missing));

    MIDINoteMessage note = {0, 60, 100, 64, 0.5};
    for (int k = 0; k < 6; ++k) {
        note.note = (UInt8)(60 + k);
        printf(" %d", (int)MusicTrackNewMIDINoteEvent(a, k, &note));
    }
    MIDIChannelMessage program = {0xc1, 5, 0, 0};
    MIDIRawData raw = {3, {0xf0, 1, 0xf7}};
    union { MIDIMetaEvent e; char room[32]; } meta;
    memset(&meta, 0, sizeof(meta));
    meta.e.metaEventType = 3, meta.e.dataLength = 4;
    memcpy(meta.e.data, "Name", 4);
    MusicEventUserData user = {4, {1}};
    AudioUnitParameterID unused = 0;
    (void)unused;
    printf(" channel %d raw %d meta %d user %d tempo %d %d\n", (int)MusicTrackNewMIDIChannelEvent(a, 0.5, &program), (int)MusicTrackNewMIDIRawDataEvent(a, 1.5, &raw), (int)MusicTrackNewMetaEvent(a, 0, &meta.e), (int)MusicTrackNewUserEvent(a, 2.5, &user),
           (int)MusicTrackNewExtendedTempoEvent(tempo, 0, 120), (int)MusicTrackNewExtendedTempoEvent(tempo, 4, 60));
    events("first", a);
    events("tempo", tempo);

    MusicEventIterator it = NULL;
    NewMusicEventIterator(a, &it);
    Boolean yes = 9;
    MusicTimeStamp at = -1;
    MusicEventIteratorSeek(it, 2.2);
    MusicEventType type = 0;
    const void *data = NULL;
    UInt32 size = 0;
    MusicEventIteratorGetEventInfo(it, &at, &type, &data, &size);
    printf("seek to 2.2 gives %.2f/%d", at, (int)type);
    MusicEventIteratorHasPreviousEvent(it, &yes);
    printf(" previous %d", yes);
    MusicEventIteratorHasNextEvent(it, &yes);
    printf(" next %d", yes);
    printf(" back %d", (int)MusicEventIteratorPreviousEvent(it));
    MusicEventIteratorGetEventInfo(it, &at, &type, &data, &size);
    printf(" at %.2f/%d", at, (int)type);
    note.note = 99;
    printf(" change %d", (int)MusicEventIteratorSetEventInfo(it, kMusicEventType_MIDINoteMessage, &note));
    printf(" move %d", (int)MusicEventIteratorSetEventTime(it, 4.5));
    MusicEventIteratorSeek(it, 0);
    printf(" delete %d", (int)MusicEventIteratorDeleteEvent(it));
    MusicEventIteratorSeek(it, 100);
    MusicEventIteratorHasCurrentEvent(it, &yes);
    printf(" at the end %d", yes);
    MusicEventIteratorHasPreviousEvent(it, &yes);
    printf(" previous %d", yes);
    err = MusicEventIteratorNextEvent(it);
    printf(" next %d info %d\n", (int)err, (int)MusicEventIteratorGetEventInfo(it, &at, &type, &data, &size));
    DisposeMusicEventIterator(it);
    events("changed", a);

    printf("copy %d\n", (int)MusicTrackCopyInsert(a, 1, 3, b, 0));
    events("second", b);
    printf("copy again %d\n", (int)MusicTrackCopyInsert(a, 3, 5, b, 1));
    events("second", b);
    printf("merge %d\n", (int)MusicTrackMerge(a, 0, 2, b, 1));
    events("second", b);
    printf("move %d\n", (int)MusicTrackMoveEvents(b, 0, 2, 0.25));
    events("second", b);
    printf("cut %d\n", (int)MusicTrackCut(b, 1, 2));
    events("second", b);
    printf("clear %d\n", (int)MusicTrackClear(b, 0, 1));
    events("second", b);

    property("length", a, kSequenceTrackProperty_TrackLength, 8);
    property("offset", a, kSequenceTrackProperty_OffsetTime, 8);
    property("mute", a, kSequenceTrackProperty_MuteStatus, 1);
    property("solo", a, kSequenceTrackProperty_SoloStatus, 1);
    property("loop", a, kSequenceTrackProperty_LoopInfo, sizeof(MusicTrackLoopInfo));
    property("automated", a, kSequenceTrackProperty_AutomatedParameters, 4);
    property("resolution", tempo, kSequenceTrackProperty_TimeResolution, 2);
    printf("\n");
    MusicTimeStamp offset = 2, length = 10;
    Boolean on = true;
    MusicTrackLoopInfo loop = {4, 3};
    SInt16 resolution = 96;
    printf("set %d %d %d %d %d %d\n", (int)MusicTrackSetProperty(a, kSequenceTrackProperty_OffsetTime, &offset, 8), (int)MusicTrackSetProperty(a, kSequenceTrackProperty_TrackLength, &length, 8), (int)MusicTrackSetProperty(a, kSequenceTrackProperty_MuteStatus, &on, 1),
           (int)MusicTrackSetProperty(a, kSequenceTrackProperty_SoloStatus, &on, 1), (int)MusicTrackSetProperty(a, kSequenceTrackProperty_LoopInfo, &loop, sizeof(loop)), (int)MusicTrackSetProperty(tempo, kSequenceTrackProperty_TimeResolution, &resolution, 2));
    property("length", a, kSequenceTrackProperty_TrackLength, 8);
    property("offset", a, kSequenceTrackProperty_OffsetTime, 8);
    property("mute", a, kSequenceTrackProperty_MuteStatus, 1);
    property("solo", a, kSequenceTrackProperty_SoloStatus, 1);
    property("loop", a, kSequenceTrackProperty_LoopInfo, sizeof(MusicTrackLoopInfo));
    property("resolution", tempo, kSequenceTrackProperty_TimeResolution, 2);
    printf("\n");

    Float64 seconds = -1;
    MusicTimeStamp beats = -1;
    static const double tries[] = {0, 1, 4, 5, 10};
    for (int k = 0; k < 5; ++k) {
        MusicSequenceGetSecondsForBeats(seq, tries[k], &seconds);
        MusicSequenceGetBeatsForSeconds(seq, tries[k], &beats);
        printf(" %.0f beats %.3f s, %.0f s %.3f beats", tries[k], seconds, tries[k], beats);
    }
    printf("\n");
    CABarBeatTime bar;
    memset(&bar, 0, sizeof(bar));
    for (int k = 0; k < 3; ++k) {
        static const double where[] = {0, 5.25, 17.9};
        err = MusicSequenceBeatsToBarBeatTime(seq, where[k], 480, &bar);
        printf(" %.2f is %d: %d %d %d of %d", where[k], (int)err, (int)bar.bar, bar.beat, bar.subbeat, bar.subbeatDivisor);
        err = MusicSequenceBarBeatTimeToBeats(seq, &bar, &beats);
        printf(" back %d %.3f", (int)err, beats);
    }
    CABarBeatTime wrong = {1, 9, 0, 480, 0};
    printf(" beat 9 of a bar %d\n", (int)MusicSequenceBarBeatTimeToBeats(seq, &wrong, &beats));

    CFDataRef file = NULL;
    err = MusicSequenceFileCreateData(seq, kMusicSequenceFile_MIDIType, 0, 0, &file);
    printf("as a file %d bytes %d", (int)err, file ? (int)CFDataGetLength(file) : -1);
    for (CFIndex k = 0; file && k < 14; ++k) printf(" %02x", CFDataGetBytePtr(file)[k]);
    MusicSequence loaded = NULL;
    NewMusicSequence(&loaded);
    err = file ? MusicSequenceFileLoadData(loaded, file, 0, 0) : -1;
    MusicSequenceGetTrackCount(loaded, &n);
    printf(" loaded %d tracks %d\n", (int)err, (int)n);
    for (UInt32 k = 0; k < n; ++k) {
        MusicTrack t = NULL;
        MusicSequenceGetIndTrack(loaded, k, &t);
        events("loaded", t);
    }
    MusicSequenceGetTempoTrack(loaded, &tempo);
    events("loaded tempo", tempo);
    CFDictionaryRef info = MusicSequenceGetInfoDictionary(loaded);
    printf("info %d\n", info != NULL);
    DisposeMusicSequence(loaded);
    NewMusicSequence(&loaded);
    err = MusicSequenceFileLoadData(loaded, file, 0, kMusicSequenceLoadSMF_ChannelsToTracks);
    MusicSequenceGetTrackCount(loaded, &n);
    printf("channels to tracks %d tracks %d\n", (int)err, (int)n);
    err = MusicSequenceFileLoadData(loaded, CFDataCreate(NULL, (UInt8 *)"not a file", 10), 0, 0);
    printf("junk loads %d\n", err == noErr);
    printf("reverse %d\n", (int)MusicSequenceReverse(seq));
    events("reversed", a);

    MusicPlayer player = NULL;
    printf("player %d", (int)NewMusicPlayer(&player));
    MusicSequence got = (MusicSequence)1;
    err = MusicPlayerGetSequence(player, &got);
    printf(" sequence %d %d", (int)err, got == NULL);
    printf(" set %d", (int)MusicPlayerSetSequence(player, seq));
    err = MusicPlayerGetSequence(player, &got);
    printf(" now %d %d", (int)err, got == seq);
    Boolean playing = 9;
    Float64 rate = -1;
    err = MusicPlayerIsPlaying(player, &playing);
    printf(" playing %d %d", (int)err, playing);
    MusicPlayerGetTime(player, &at);
    printf(" time %.2f set %d", at, (int)MusicPlayerSetTime(player, 3));
    MusicPlayerGetTime(player, &at);
    printf(" %.2f", at);
    MusicPlayerGetPlayRateScalar(player, &rate);
    printf(" rate %.2f set %d", rate, (int)MusicPlayerSetPlayRateScalar(player, 1.5));
    MusicPlayerGetPlayRateScalar(player, &rate);
    printf(" %.2f negative %d", rate, (int)MusicPlayerSetPlayRateScalar(player, -1));
    UInt64 host = 0;
    err = MusicPlayerGetHostTimeForBeats(player, 1, &host);
    printf(" host time %d", (int)err);
    err = MusicPlayerGetBeatsForHostTime(player, 12345, &beats);
    printf(" beats %d stop %d", (int)err, (int)MusicPlayerStop(player));
    printf(" dispose %d\n", (int)DisposeMusicPlayer(player));
    printf("dispose a track %d", (int)MusicSequenceDisposeTrack(seq, b));
    MusicSequenceGetTrackCount(seq, &n);
    printf(" left %d sequence %d\n", (int)n, (int)DisposeMusicSequence(seq));
    return 0;
}
