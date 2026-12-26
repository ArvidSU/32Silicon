#include "sound_internal.h"
#include "carbon_files.h"
#include "cf.h"
#include "handles.h"
#include "../log.h"

#include <CoreMIDI/CoreMIDI.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum kind { K_SEQUENCE = 1, K_TRACK, K_PLAYER, K_ITERATOR };

enum {
    paramErr_ = -50, LOOP_INFO_SIZE = 12, AU_PRESET_SIZE = 12, CONTROLLER_MAGIC = 0x61756d63,
    kMIDIObjectNotFound_ = -10842,
};

struct object {
    void *host;
    enum kind kind;
    uint32_t handle;
    uint32_t graph;
    uint32_t proc, data;
    int endpoint;
    uint32_t buffer, room;
    struct object *next;
};

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static struct object *objects;

static struct object *find(const void *host)
{
    struct object *o = objects;
    while (o && o->host != host) o = o->next;
    return o;
}

static uint32_t remember(void *host, enum kind kind)
{
    if (!host) return 0;
    pthread_mutex_lock(&lock);
    struct object *o = find(host);
    if (!o && (o = calloc(1, sizeof(*o)))) {
        o->host = host;
        o->kind = kind;
        o->handle = handle_for_opaque(host);
        o->next = objects;
        objects = o;
    }
    uint32_t handle = o ? o->handle : 0;
    pthread_mutex_unlock(&lock);
    return handle;
}

static void *host_of(uint32_t handle, enum kind kind)
{
    if (!handle || !handle_is(handle)) return NULL;
    void *host = handle_host(handle);
    pthread_mutex_lock(&lock);
    struct object *o = host ? find(host) : NULL;
    int ok = o && o->kind == kind;
    pthread_mutex_unlock(&lock);
    return ok ? host : NULL;
}

static void forget(const void *host)
{
    pthread_mutex_lock(&lock);
    for (struct object **at = &objects; *at; at = &(*at)->next) {
        struct object *o = *at;
        if (o->host != host) continue;
        *at = o->next;
        handle_drop(o->handle);
        if (o->buffer) gfree(o->buffer);
        free(o);
        break;
    }
    pthread_mutex_unlock(&lock);
}

void *s32_music_host(uint32_t handle)
{
    if (!handle || !handle_is(handle)) return NULL;
    void *host = handle_host(handle);
    pthread_mutex_lock(&lock);
    struct object *o = host ? find(host) : NULL;
    pthread_mutex_unlock(&lock);
    return o ? host : NULL;
}

#define SEQ(i) ((MusicSequence)host_of(A(c, i), K_SEQUENCE))
#define TRACK(i) ((MusicTrack)host_of(A(c, i), K_TRACK))
#define PLAYER(i) ((MusicPlayer)host_of(A(c, i), K_PLAYER))
#define ITER(i) ((MusicEventIterator)host_of(A(c, i), K_ITERATOR))

static void put_handle(uint32_t out, void *host, enum kind kind)
{
    if (out) gw32(out, remember(host, kind));
}

static void put_double(uint32_t out, double v)
{
    if (out) memcpy(g2h(out), &v, 8);
}

static uint32_t call(const char *name, const uint32_t *args, unsigned count)
{
    return (uint32_t)cpu_call(bridge_lookup(name), args, count);
}

static uint32_t default_graph(void)
{
    static const AudioComponentDescription parts[3] = {
        {kAudioUnitType_MusicDevice, kAudioUnitSubType_DLSSynth, kAudioUnitManufacturer_Apple, 0, 0},
        {kAudioUnitType_Effect, kAudioUnitSubType_DynamicsProcessor, kAudioUnitManufacturer_Apple, 0, 0},
        {kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput, kAudioUnitManufacturer_Apple, 0, 0},
    };
    uint32_t scratch = gcalloc(1, 64);
    if (!scratch) return 0;
    uint32_t args[5] = {scratch};
    uint32_t graph = 0, nodes[3];
    if (!call("_NewAUGraph", args, 1)) graph = gr32(scratch);
    for (int k = 0; graph && k < 3; ++k) {
        memcpy(g2h(scratch + 8), &parts[k], sizeof(parts[k]));
        uint32_t add[3] = {graph, scratch + 8, scratch + 4};
        if (call("_AUGraphAddNode", add, 3)) graph = 0;
        else nodes[k] = gr32(scratch + 4);
    }
    for (int k = 0; graph && k < 2; ++k) {
        uint32_t connect[5] = {graph, nodes[k], 0, nodes[k + 1], 0};
        if (call("_AUGraphConnectNodeInput", connect, 5)) graph = 0;
    }
    if (graph) {
        uint32_t g[1] = {graph};
        if (call("_AUGraphOpen", g, 1) || call("_AUGraphInitialize", g, 1)) graph = 0;
    }
    gfree(scratch);
    return graph;
}

static OSStatus ensure_graph(MusicSequence seq, uint32_t out)
{
    pthread_mutex_lock(&lock);
    struct object *o = find(seq);
    uint32_t graph = o ? o->graph : 0;
    int endpoint = o && o->endpoint;
    pthread_mutex_unlock(&lock);
    if (!graph && (!endpoint || out)) {
        graph = default_graph();
        AUGraph host = graph ? s32_au_graph_host(graph) : NULL;
        if (!host) return kAUGraphErr_OutputNodeErr;
        OSStatus s = MusicSequenceSetAUGraph(seq, host);
        if (s) return s;
        pthread_mutex_lock(&lock);
        if ((o = find(seq))) o->graph = graph;
        pthread_mutex_unlock(&lock);
    }
    if (out) gw32(out, graph);
    return noErr;
}

static CFURLRef url_for(const char *path, int directory)
{
    return CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), directory);
}

BRIDGE(b_NewMusicPlayer)
{
    MusicPlayer p = NULL;
    OSStatus s = NewMusicPlayer(&p);
    if (!s) put_handle(A(c, 0), p, K_PLAYER);
    R32(c, (uint32_t)s);
}

BRIDGE(b_DisposeMusicPlayer)
{
    MusicPlayer p = PLAYER(0);
    OSStatus s = p ? DisposeMusicPlayer(p) : paramErr_;
    if (!s) forget(p);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicPlayerSetSequence)
{
    MusicPlayer p = PLAYER(0);
    R32(c, p ? (uint32_t)MusicPlayerSetSequence(p, A(c, 1) ? SEQ(1) : NULL) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicPlayerGetSequence)
{
    MusicPlayer p = PLAYER(0);
    MusicSequence seq = NULL;
    OSStatus s = p ? MusicPlayerGetSequence(p, &seq) : paramErr_;
    if (!s) put_handle(A(c, 1), seq, K_SEQUENCE);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicPlayerSetTime)
{
    MusicPlayer p = PLAYER(0);
    R32(c, p ? (uint32_t)MusicPlayerSetTime(p, AD(c, 1)) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicPlayerGetTime)
{
    MusicPlayer p = PLAYER(0);
    MusicTimeStamp t = 0;
    OSStatus s = p ? MusicPlayerGetTime(p, &t) : paramErr_;
    if (!s) put_double(A(c, 1), t);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicPlayerGetHostTimeForBeats)
{
    MusicPlayer p = PLAYER(0);
    UInt64 t = 0;
    OSStatus s = p ? MusicPlayerGetHostTimeForBeats(p, AD(c, 1), &t) : paramErr_;
    if (!s && A(c, 3)) gw64(A(c, 3), s32_time_to_guest(t));
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicPlayerGetBeatsForHostTime)
{
    MusicPlayer p = PLAYER(0);
    MusicTimeStamp beats = 0;
    OSStatus s = p ? MusicPlayerGetBeatsForHostTime(p, s32_time_to_host((UInt64)AQ(c, 1)), &beats) : paramErr_;
    if (!s) put_double(A(c, 3), beats);
    R32(c, (uint32_t)s);
}

static OSStatus prepare(MusicPlayer p)
{
    MusicSequence seq = NULL;
    if (MusicPlayerGetSequence(p, &seq) || !seq) return noErr;
    return ensure_graph(seq, 0);
}

BRIDGE(b_MusicPlayerPreroll)
{
    MusicPlayer p = PLAYER(0);
    OSStatus s = p ? prepare(p) : paramErr_;
    if (!s) s = MusicPlayerPreroll(p);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicPlayerStart)
{
    MusicPlayer p = PLAYER(0);
    OSStatus s = p ? prepare(p) : paramErr_;
    if (!s) s = MusicPlayerStart(p);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicPlayerStop)
{
    MusicPlayer p = PLAYER(0);
    R32(c, p ? (uint32_t)MusicPlayerStop(p) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicPlayerIsPlaying)
{
    MusicPlayer p = PLAYER(0);
    Boolean playing = 0;
    OSStatus s = p ? MusicPlayerIsPlaying(p, &playing) : paramErr_;
    if (!s && A(c, 1)) gw8(A(c, 1), playing);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicPlayerSetPlayRateScalar)
{
    MusicPlayer p = PLAYER(0);
    R32(c, p ? (uint32_t)MusicPlayerSetPlayRateScalar(p, AD(c, 1)) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicPlayerGetPlayRateScalar)
{
    MusicPlayer p = PLAYER(0);
    Float64 rate = 0;
    OSStatus s = p ? MusicPlayerGetPlayRateScalar(p, &rate) : paramErr_;
    if (!s) put_double(A(c, 1), rate);
    R32(c, (uint32_t)s);
}

BRIDGE(b_NewMusicSequence)
{
    MusicSequence seq = NULL;
    OSStatus s = NewMusicSequence(&seq);
    if (!s) put_handle(A(c, 0), seq, K_SEQUENCE);
    R32(c, (uint32_t)s);
}

static void forget_tracks(MusicSequence seq)
{
    UInt32 count = 0;
    MusicSequenceGetTrackCount(seq, &count);
    for (UInt32 k = 0; k < count; ++k) {
        MusicTrack t = NULL;
        if (!MusicSequenceGetIndTrack(seq, k, &t) && t) forget(t);
    }
    MusicTrack tempo = NULL;
    if (!MusicSequenceGetTempoTrack(seq, &tempo) && tempo) forget(tempo);
}

BRIDGE(b_DisposeMusicSequence)
{
    MusicSequence seq = SEQ(0);
    if (!seq) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    forget_tracks(seq);
    OSStatus s = DisposeMusicSequence(seq);
    forget(seq);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicSequenceNewTrack)
{
    MusicSequence seq = SEQ(0);
    MusicTrack t = NULL;
    OSStatus s = seq ? MusicSequenceNewTrack(seq, &t) : paramErr_;
    if (!s) put_handle(A(c, 1), t, K_TRACK);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicSequenceDisposeTrack)
{
    MusicSequence seq = SEQ(0);
    MusicTrack t = TRACK(1);
    OSStatus s = seq && t ? MusicSequenceDisposeTrack(seq, t) : paramErr_;
    if (!s) forget(t);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicSequenceGetTrackCount)
{
    MusicSequence seq = SEQ(0);
    UInt32 n = 0;
    OSStatus s = seq ? MusicSequenceGetTrackCount(seq, &n) : paramErr_;
    if (!s && A(c, 1)) gw32(A(c, 1), n);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicSequenceGetIndTrack)
{
    MusicSequence seq = SEQ(0);
    MusicTrack t = NULL;
    OSStatus s = seq ? MusicSequenceGetIndTrack(seq, A(c, 1), &t) : paramErr_;
    if (!s) put_handle(A(c, 2), t, K_TRACK);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicSequenceGetTrackIndex)
{
    MusicSequence seq = SEQ(0);
    MusicTrack t = TRACK(1);
    UInt32 index = 0;
    OSStatus s = seq && t ? MusicSequenceGetTrackIndex(seq, t, &index) : paramErr_;
    if (!s && A(c, 2)) gw32(A(c, 2), index);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicSequenceGetTempoTrack)
{
    MusicSequence seq = SEQ(0);
    MusicTrack t = NULL;
    OSStatus s = seq ? MusicSequenceGetTempoTrack(seq, &t) : paramErr_;
    if (!s) put_handle(A(c, 1), t, K_TRACK);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicSequenceSetAUGraph)
{
    MusicSequence seq = SEQ(0);
    AUGraph graph = A(c, 1) ? s32_au_graph_host(A(c, 1)) : NULL;
    OSStatus s = !seq || (A(c, 1) && !graph) ? paramErr_ : MusicSequenceSetAUGraph(seq, graph);
    if (!s) {
        pthread_mutex_lock(&lock);
        struct object *o = find(seq);
        if (o) o->graph = A(c, 1);
        pthread_mutex_unlock(&lock);
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicSequenceGetAUGraph)
{
    MusicSequence seq = SEQ(0);
    R32(c, seq && A(c, 1) ? (uint32_t)ensure_graph(seq, A(c, 1)) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicSequenceSetMIDIEndpoint)
{
    MusicSequence seq = SEQ(0);
    OSStatus s = seq ? MusicSequenceSetMIDIEndpoint(seq, (MIDIEndpointRef)A(c, 1)) : paramErr_;
    if (!s) {
        pthread_mutex_lock(&lock);
        struct object *o = find(seq);
        if (o) o->endpoint = 1;
        pthread_mutex_unlock(&lock);
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicSequenceSetSequenceType)
{
    MusicSequence seq = SEQ(0);
    R32(c, seq ? (uint32_t)MusicSequenceSetSequenceType(seq, A(c, 1)) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicSequenceGetSequenceType)
{
    MusicSequence seq = SEQ(0);
    MusicSequenceType type = 0;
    OSStatus s = seq ? MusicSequenceGetSequenceType(seq, &type) : paramErr_;
    if (!s && A(c, 1)) gw32(A(c, 1), type);
    R32(c, (uint32_t)s);
}

static OSStatus load(MusicSequence seq, CFURLRef url, CFDataRef data, MusicSequenceFileTypeID type,
                     MusicSequenceLoadFlags flags)
{
    if (!seq || (!url && !data)) return paramErr_;
    return url ? MusicSequenceFileLoad(seq, url, type, flags) : MusicSequenceFileLoadData(seq, data, type, flags);
}

BRIDGE(b_MusicSequenceFileLoad) { R32(c, (uint32_t)load(SEQ(0), (CFURLRef)CFA(c, 1), NULL, A(c, 2), A(c, 3))); }
BRIDGE(b_MusicSequenceFileLoadData) { R32(c, (uint32_t)load(SEQ(0), NULL, (CFDataRef)CFA(c, 1), A(c, 2), A(c, 3))); }
BRIDGE(b_MusicSequenceLoadSMFData) { R32(c, (uint32_t)load(SEQ(0), NULL, (CFDataRef)CFA(c, 1), kMusicSequenceFile_MIDIType, 0)); }

BRIDGE(b_MusicSequenceLoadSMFDataWithFlags)
{
    R32(c, (uint32_t)load(SEQ(0), NULL, (CFDataRef)CFA(c, 1), kMusicSequenceFile_MIDIType, A(c, 2)));
}

static OSStatus load_path(MusicSequence seq, const char *path, MusicSequenceLoadFlags flags)
{
    if (!seq || !path) return paramErr_;
    CFURLRef url = url_for(path, 0);
    OSStatus s = url ? load(seq, url, NULL, kMusicSequenceFile_MIDIType, flags) : paramErr_;
    if (url) CFRelease(url);
    return s;
}

BRIDGE(b_MusicSequenceLoadSMF)
{
    char path[1024];
    int ok = A(c, 1) && !s32_spec_path(A(c, 1), path, sizeof(path));
    R32(c, (uint32_t)load_path(SEQ(0), ok ? path : NULL, 0));
}

BRIDGE(b_MusicSequenceLoadSMFWithFlags)
{
    const char *path = A(c, 1) ? s32_fsref_path(A(c, 1)) : NULL;
    R32(c, (uint32_t)load_path(SEQ(0), path, A(c, 2)));
}

static OSStatus create(MusicSequence seq, CFURLRef url, MusicSequenceFileTypeID type, MusicSequenceFileFlags flags,
                       int16_t resolution)
{
    if (!seq || !url) return paramErr_;
    return MusicSequenceFileCreate(seq, url, type, flags, resolution);
}

BRIDGE(b_MusicSequenceFileCreate)
{
    R32(c, (uint32_t)create(SEQ(0), (CFURLRef)CFA(c, 1), A(c, 2), A(c, 3), (int16_t)A(c, 4)));
}

BRIDGE(b_MusicSequenceSaveSMF)
{
    char path[1024];
    CFURLRef url = A(c, 1) && !s32_spec_path(A(c, 1), path, sizeof(path)) ? url_for(path, 0) : NULL;
    R32(c, (uint32_t)create(SEQ(0), url, kMusicSequenceFile_MIDIType, kMusicSequenceFileFlags_EraseFile,
                            (int16_t)(uint16_t)A(c, 2)));
    if (url) CFRelease(url);
}

BRIDGE(b_MusicSequenceSaveMIDIFile)
{
    const char *dir = A(c, 1) ? s32_fsref_path(A(c, 1)) : NULL;
    CFStringRef name = (CFStringRef)CFA(c, 2);
    CFURLRef base = dir ? url_for(dir, 1) : NULL;
    CFURLRef url = base && name ? CFURLCreateCopyAppendingPathComponent(NULL, base, name, false) : NULL;
    R32(c, (uint32_t)create(SEQ(0), url, kMusicSequenceFile_MIDIType, A(c, 4) | kMusicSequenceFileFlags_EraseFile,
                            (int16_t)(uint16_t)A(c, 3)));
    if (url) CFRelease(url);
    if (base) CFRelease(base);
}

static OSStatus create_data(MusicSequence seq, MusicSequenceFileTypeID type, MusicSequenceFileFlags flags,
                            int16_t resolution, uint32_t out)
{
    CFDataRef data = NULL;
    OSStatus s = seq && out ? MusicSequenceFileCreateData(seq, type, flags, resolution, &data) : paramErr_;
    if (out) gw32(out, !s && data ? cf_give(data) : 0);
    return s;
}

BRIDGE(b_MusicSequenceFileCreateData)
{
    R32(c, (uint32_t)create_data(SEQ(0), A(c, 1), A(c, 2), (int16_t)A(c, 3), A(c, 4)));
}

BRIDGE(b_MusicSequenceSaveSMFData)
{
    R32(c, (uint32_t)create_data(SEQ(0), kMusicSequenceFile_MIDIType, kMusicSequenceFileFlags_EraseFile,
                                 (int16_t)(uint16_t)A(c, 2), A(c, 1)));
}

BRIDGE(b_MusicSequenceReverse)
{
    MusicSequence seq = SEQ(0);
    R32(c, seq ? (uint32_t)MusicSequenceReverse(seq) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicSequenceGetSecondsForBeats)
{
    MusicSequence seq = SEQ(0);
    Float64 v = 0;
    OSStatus s = seq ? MusicSequenceGetSecondsForBeats(seq, AD(c, 1), &v) : paramErr_;
    if (!s) put_double(A(c, 3), v);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicSequenceGetBeatsForSeconds)
{
    MusicSequence seq = SEQ(0);
    MusicTimeStamp v = 0;
    OSStatus s = seq ? MusicSequenceGetBeatsForSeconds(seq, AD(c, 1), &v) : paramErr_;
    if (!s) put_double(A(c, 3), v);
    R32(c, (uint32_t)s);
}

static void user_callback(void *client, MusicSequence seq, MusicTrack track, MusicTimeStamp when,
                          const MusicEventUserData *event, MusicTimeStamp start, MusicTimeStamp end)
{
    pthread_mutex_lock(&lock);
    struct object *o = find(client);
    uint32_t proc = o ? o->proc : 0, data = o ? o->data : 0;
    pthread_mutex_unlock(&lock);
    if (!proc) return;
    uint32_t length = event ? event->length : 0, copy = gmalloc(4 + (length ? length : 1));
    if (!copy) return;
    gw32(copy, length);
    if (length) memcpy(g2h(copy + 4), event->data, length);
    uint32_t args[10] = {data, remember(seq, K_SEQUENCE), remember(track, K_TRACK)};
    memcpy(&args[3], &when, 8);
    args[5] = event ? copy : 0;
    memcpy(&args[6], &start, 8);
    memcpy(&args[8], &end, 8);
    cpu_call(proc, args, 10);
    gfree(copy);
}

BRIDGE(b_MusicSequenceSetUserCallback)
{
    MusicSequence seq = SEQ(0);
    if (!seq) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    pthread_mutex_lock(&lock);
    struct object *o = find(seq);
    if (o) {
        o->proc = A(c, 1);
        o->data = A(c, 2);
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)MusicSequenceSetUserCallback(seq, A(c, 1) ? user_callback : NULL, seq));
}

BRIDGE(b_MusicSequenceBeatsToBarBeatTime)
{
    MusicSequence seq = SEQ(0);
    R32(c, seq && A(c, 4) ? (uint32_t)MusicSequenceBeatsToBarBeatTime(seq, AD(c, 1), A(c, 3), AP(c, 4))
                          : (uint32_t)paramErr_);
}

BRIDGE(b_MusicSequenceBarBeatTimeToBeats)
{
    MusicSequence seq = SEQ(0);
    MusicTimeStamp beats = 0;
    OSStatus s = seq && A(c, 1) ? MusicSequenceBarBeatTimeToBeats(seq, AP(c, 1), &beats) : paramErr_;
    if (!s) put_double(A(c, 2), beats);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicSequenceGetInfoDictionary)
{
    MusicSequence seq = SEQ(0);
    CFDictionaryRef info = seq ? MusicSequenceGetInfoDictionary(seq) : NULL;
    R32(c, info ? cf_give(info) : 0);
}

BRIDGE(b_MusicTrackGetSequence)
{
    MusicTrack t = TRACK(0);
    MusicSequence seq = NULL;
    OSStatus s = t ? MusicTrackGetSequence(t, &seq) : paramErr_;
    if (!s) put_handle(A(c, 1), seq, K_SEQUENCE);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicTrackSetDestNode)
{
    MusicTrack t = TRACK(0);
    R32(c, t ? (uint32_t)MusicTrackSetDestNode(t, (AUNode)A(c, 1)) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicTrackSetDestMIDIEndpoint)
{
    MusicTrack t = TRACK(0);
    R32(c, t ? (uint32_t)MusicTrackSetDestMIDIEndpoint(t, (MIDIEndpointRef)A(c, 1)) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicTrackGetDestNode)
{
    MusicTrack t = TRACK(0);
    AUNode node = 0;
    OSStatus s = t ? MusicTrackGetDestNode(t, &node) : paramErr_;
    if (!s && A(c, 1)) gw32(A(c, 1), (uint32_t)node);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicTrackGetDestMIDIEndpoint)
{
    MusicTrack t = TRACK(0);
    MIDIEndpointRef e = 0;
    OSStatus s = t ? MusicTrackGetDestMIDIEndpoint(t, &e) : paramErr_;
    if (!s && A(c, 1)) gw32(A(c, 1), e);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicTrackSetProperty)
{
    MusicTrack t = TRACK(0);
    uint32_t id = A(c, 1), data = A(c, 2), length = A(c, 3);
    if (!t) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    if (id == kSequenceTrackProperty_LoopInfo) {
        if (!data || length < LOOP_INFO_SIZE) {
            R32(c, (uint32_t)paramErr_);
            return;
        }
        MusicTrackLoopInfo info;
        memcpy(&info.loopDuration, g2h(data), 8);
        info.numberOfLoops = (SInt32)gr32(data + 8);
        R32(c, (uint32_t)MusicTrackSetProperty(t, id, &info, sizeof(info)));
        return;
    }
    R32(c, (uint32_t)MusicTrackSetProperty(t, id, gp(data), length));
}

BRIDGE(b_MusicTrackGetProperty)
{
    MusicTrack t = TRACK(0);
    uint32_t id = A(c, 1), out = A(c, 2), size = A(c, 3);
    if (!t || !size) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    if (id == kSequenceTrackProperty_LoopInfo) {
        MusicTrackLoopInfo info;
        UInt32 n = sizeof(info);
        OSStatus s = MusicTrackGetProperty(t, id, out ? &info : NULL, &n);
        if (!s && out) {
            if (gr32(size) < LOOP_INFO_SIZE) s = paramErr_;
            else {
                memcpy(g2h(out), &info.loopDuration, 8);
                gw32(out + 8, (uint32_t)info.numberOfLoops);
            }
        }
        if (!s) gw32(size, LOOP_INFO_SIZE);
        R32(c, (uint32_t)s);
        return;
    }
    UInt32 n = gr32(size);
    OSStatus s = MusicTrackGetProperty(t, id, gp(out), &n);
    gw32(size, n);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicTrackMoveEvents)
{
    MusicTrack t = TRACK(0);
    R32(c, t ? (uint32_t)MusicTrackMoveEvents(t, AD(c, 1), AD(c, 3), AD(c, 5)) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicTrackClear)
{
    MusicTrack t = TRACK(0);
    R32(c, t ? (uint32_t)MusicTrackClear(t, AD(c, 1), AD(c, 3)) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicTrackCut)
{
    MusicTrack t = TRACK(0);
    R32(c, t ? (uint32_t)MusicTrackCut(t, AD(c, 1), AD(c, 3)) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicTrackCopyInsert)
{
    MusicTrack a = TRACK(0), b = TRACK(5);
    R32(c, a && b ? (uint32_t)MusicTrackCopyInsert(a, AD(c, 1), AD(c, 3), b, AD(c, 6)) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicTrackMerge)
{
    MusicTrack a = TRACK(0), b = TRACK(5);
    R32(c, a && b ? (uint32_t)MusicTrackMerge(a, AD(c, 1), AD(c, 3), b, AD(c, 6)) : (uint32_t)paramErr_);
}

BRIDGE(b_NewMusicTrackFrom)
{
    MusicTrack t = TRACK(0), made = NULL;
    OSStatus s = t ? NewMusicTrackFrom(t, AD(c, 1), AD(c, 3), &made) : paramErr_;
    if (!s) put_handle(A(c, 5), made, K_TRACK);
    R32(c, (uint32_t)s);
}

#define TRACK_EVENT(name, type)                                                                    \
    BRIDGE(b_##name)                                                                               \
    {                                                                                              \
        MusicTrack t = TRACK(0);                                                                   \
        R32(c, t && A(c, 3) ? (uint32_t)name(t, AD(c, 1), (const type *)AP(c, 3)) : (uint32_t)paramErr_); \
    }

TRACK_EVENT(MusicTrackNewMIDINoteEvent, MIDINoteMessage)
TRACK_EVENT(MusicTrackNewMIDIChannelEvent, MIDIChannelMessage)
TRACK_EVENT(MusicTrackNewMIDIRawDataEvent, MIDIRawData)
TRACK_EVENT(MusicTrackNewExtendedNoteEvent, ExtendedNoteOnEvent)
TRACK_EVENT(MusicTrackNewExtendedControlEvent, ExtendedControlEvent)
TRACK_EVENT(MusicTrackNewParameterEvent, ParameterEvent)
TRACK_EVENT(MusicTrackNewMetaEvent, MIDIMetaEvent)
TRACK_EVENT(MusicTrackNewUserEvent, MusicEventUserData)

BRIDGE(b_MusicTrackNewExtendedTempoEvent)
{
    MusicTrack t = TRACK(0);
    R32(c, t ? (uint32_t)MusicTrackNewExtendedTempoEvent(t, AD(c, 1), AD(c, 3)) : (uint32_t)paramErr_);
}

static AUPresetEvent preset_in(uint32_t p)
{
    AUPresetEvent e = {gr32(p), gr32(p + 4), s32_cf_from_guest(gr32(p + 8))};
    return e;
}

BRIDGE(b_MusicTrackNewAUPresetEvent)
{
    MusicTrack t = TRACK(0);
    if (!t || !A(c, 3)) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    AUPresetEvent e = preset_in(A(c, 3));
    R32(c, (uint32_t)MusicTrackNewAUPresetEvent(t, AD(c, 1), &e));
}

BRIDGE(b_NewMusicEventIterator)
{
    MusicTrack t = TRACK(0);
    MusicEventIterator it = NULL;
    OSStatus s = t ? NewMusicEventIterator(t, &it) : paramErr_;
    if (!s) put_handle(A(c, 1), it, K_ITERATOR);
    R32(c, (uint32_t)s);
}

BRIDGE(b_DisposeMusicEventIterator)
{
    MusicEventIterator it = ITER(0);
    OSStatus s = it ? DisposeMusicEventIterator(it) : paramErr_;
    if (!s) forget(it);
    R32(c, (uint32_t)s);
}

BRIDGE(b_MusicEventIteratorSeek)
{
    MusicEventIterator it = ITER(0);
    R32(c, it ? (uint32_t)MusicEventIteratorSeek(it, AD(c, 1)) : (uint32_t)paramErr_);
}

#define ITERATOR_STEP(name)                                                         \
    BRIDGE(b_##name)                                                                \
    {                                                                               \
        MusicEventIterator it = ITER(0);                                            \
        R32(c, it ? (uint32_t)name(it) : (uint32_t)paramErr_);                      \
    }

ITERATOR_STEP(MusicEventIteratorNextEvent)
ITERATOR_STEP(MusicEventIteratorPreviousEvent)
ITERATOR_STEP(MusicEventIteratorDeleteEvent)

#define ITERATOR_QUERY(name)                                                        \
    BRIDGE(b_##name)                                                                \
    {                                                                               \
        MusicEventIterator it = ITER(0);                                            \
        Boolean has = 0;                                                            \
        OSStatus s = it ? name(it, &has) : paramErr_;                               \
        if (!s && A(c, 1)) gw8(A(c, 1), has);                                       \
        R32(c, (uint32_t)s);                                                        \
    }

ITERATOR_QUERY(MusicEventIteratorHasPreviousEvent)
ITERATOR_QUERY(MusicEventIteratorHasNextEvent)
ITERATOR_QUERY(MusicEventIteratorHasCurrentEvent)

BRIDGE(b_MusicEventIteratorSetEventTime)
{
    MusicEventIterator it = ITER(0);
    R32(c, it ? (uint32_t)MusicEventIteratorSetEventTime(it, AD(c, 1)) : (uint32_t)paramErr_);
}

BRIDGE(b_MusicEventIteratorGetEventInfo)
{
    MusicEventIterator it = ITER(0);
    MusicTimeStamp when = 0;
    MusicEventType type = 0;
    const void *data = NULL;
    UInt32 size = 0;
    OSStatus s = it ? MusicEventIteratorGetEventInfo(it, &when, &type, &data, &size) : paramErr_;
    if (s) {
        R32(c, (uint32_t)s);
        return;
    }
    uint32_t guest_size = type == kMusicEventType_AUPreset ? AU_PRESET_SIZE : size, buffer = 0;
    if (data && A(c, 3)) {
        pthread_mutex_lock(&lock);
        struct object *o = find(it);
        if (o && o->room < guest_size) {
            uint32_t bigger = gmalloc(guest_size + 16);
            if (bigger) {
                if (o->buffer) gfree(o->buffer);
                o->buffer = bigger;
                o->room = guest_size + 16;
            }
        }
        buffer = o && o->room >= guest_size ? o->buffer : 0;
        pthread_mutex_unlock(&lock);
        if (buffer && type == kMusicEventType_AUPreset) {
            const AUPresetEvent *e = data;
            gw32(buffer, e->scope);
            gw32(buffer + 4, e->element);
            gw32(buffer + 8, s32_cf_to_guest(e->preset));
        } else if (buffer) {
            memcpy(g2h(buffer), data, size);
        }
    }
    put_double(A(c, 1), when);
    if (A(c, 2)) gw32(A(c, 2), type);
    if (A(c, 3)) gw32(A(c, 3), buffer);
    if (A(c, 4)) gw32(A(c, 4), guest_size);
    R32(c, 0);
}

BRIDGE(b_MusicEventIteratorSetEventInfo)
{
    MusicEventIterator it = ITER(0);
    uint32_t type = A(c, 1), data = A(c, 2);
    if (!it || !data) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    if (type == kMusicEventType_AUPreset) {
        AUPresetEvent e = preset_in(data);
        R32(c, (uint32_t)MusicEventIteratorSetEventInfo(it, type, &e));
        return;
    }
    R32(c, (uint32_t)MusicEventIteratorSetEventInfo(it, type, g2h(data)));
}

struct channel_map {
    int32_t source, dest;
    uint32_t unit;
    int defaults;
};

struct event_map {
    uint8_t status;
    uint16_t control;
    uint32_t unit;
    uint32_t id, scope, element;
};

struct controller {
    uint32_t magic, handle;
    pthread_mutex_t lock;
    struct channel_map *channels;
    size_t channel_count;
    struct event_map *events;
    size_t event_count;
    MIDIClientRef client;
    MIDIEndpointRef destination;
    MIDIPortRef port;
    uint8_t running;
};

static unsigned exported;

static struct controller *controller_of(uint32_t handle)
{
    if (!handle || !handle_is(handle)) return NULL;
    struct controller *k = handle_host(handle);
    return k && k->magic == CONTROLLER_MAGIC ? k : NULL;
}

static void set_scaled(uint32_t unit, AudioUnitParameterID id, AudioUnitScope scope, AudioUnitElement element,
                       unsigned value)
{
    AudioComponentInstance host = s32_au_unit_host(unit);
    if (!host) return;
    AudioUnitParameterInfo info;
    UInt32 size = sizeof(info);
    float low = 0, high = 1, part = (float)(value * 128) / 16383.0f;
    int logarithmic = 0;
    if (!AudioUnitGetProperty(host, kAudioUnitProperty_ParameterInfo, scope, id, &info, &size)) {
        low = info.minValue;
        high = info.maxValue;
        logarithmic = info.flags & kAudioUnitParameterFlag_DisplayLogarithmic && low > 0 && high > low;
    }
    float result = logarithmic ? low * powf(high / low, part) : low + (high - low) * part;
    AudioUnitSetParameter(host, id, scope, element, result, 0);
}

static void apply(struct controller *k, const uint8_t *m, unsigned n)
{
    uint8_t status = m[0];
    unsigned value = n >= 3 ? m[2] : n >= 2 ? m[1] : 0, data1 = n >= 2 ? m[1] : 0;
    pthread_mutex_lock(&k->lock);
    for (size_t i = 0; i < k->event_count; ++i) {
        struct event_map *e = &k->events[i];
        if (e->status != status || (status & 0xf0) != 0xb0 || e->control != data1) continue;
        set_scaled(e->unit, e->id, e->scope, e->element, value);
    }
    if (status >= 0x80 && status < 0xf0) {
        int channel = status & 0x0f;
        for (size_t i = 0; i < k->channel_count; ++i) {
            struct channel_map *cm = &k->channels[i];
            if (cm->source != -1 && cm->source != channel) continue;
            int dest = cm->dest == -1 ? channel : cm->dest & 0x0f;
            AudioComponentInstance host = s32_au_unit_host(cm->unit);
            if (host) MusicDeviceMIDIEvent(host, (status & 0xf0) | (unsigned)dest, data1, n >= 3 ? m[2] : 0, 0);
            if (cm->defaults && (status & 0xf0) == 0xb0 && (data1 == 7 || data1 == 10))
                set_scaled(cm->unit, data1 == 7 ? kAUGroupParameterID_Volume : kAUGroupParameterID_Pan,
                           kAudioUnitScope_Group, (AudioUnitElement)dest, value);
        }
    }
    pthread_mutex_unlock(&k->lock);
}

static unsigned message_length(uint8_t status)
{
    if (status < 0xc0 || (status >= 0xe0 && status < 0xf0) || status == 0xf2) return 3;
    if (status < 0xe0 || status == 0xf1 || status == 0xf3) return 2;
    return 1;
}

static void parse(struct controller *k, const uint8_t *p, unsigned length)
{
    unsigned at = 0;
    while (at < length) {
        uint8_t status = p[at];
        if (status == 0xf0) {
            while (at < length && p[at] != 0xf7) ++at;
            ++at;
            continue;
        }
        uint8_t m[3];
        unsigned n;
        if (status & 0x80) {
            if (status < 0xf0) k->running = status;
            n = message_length(status);
            if (at + n > length) break;
            memcpy(m, p + at, n);
            at += n;
        } else {
            if (!k->running) {
                ++at;
                continue;
            }
            n = message_length(k->running);
            if (at + n - 1 > length) break;
            m[0] = k->running;
            memcpy(m + 1, p + at, n - 1);
            at += n - 1;
        }
        apply(k, m, n);
    }
}

static void read_proc(const MIDIPacketList *list, void *refcon, void *source)
{
    struct controller *k = refcon;
    const MIDIPacket *packet = &list->packet[0];
    for (UInt32 i = 0; i < list->numPackets; ++i) {
        parse(k, packet->data, packet->length);
        packet = MIDIPacketNext(packet);
    }
}

BRIDGE(b_AUMIDIControllerCreate)
{
    CFStringRef name = (CFStringRef)CFA(c, 0);
    struct controller *k = calloc(1, sizeof(*k));
    if (!k || !A(c, 1)) {
        free(k);
        R32(c, (uint32_t)paramErr_);
        return;
    }
    pthread_mutex_init(&k->lock, NULL);
    OSStatus s = noErr;
    if (name) {
        s = s32_midi_client(name, NULL, NULL, &k->client);
        if (!s) s = MIDIDestinationCreate(k->client, name, read_proc, k, &k->destination);
        if (s) {
            if (k->client) MIDIClientDispose(k->client);
            pthread_mutex_destroy(&k->lock);
            free(k);
            gw32(A(c, 1), 0);
            R32(c, (uint32_t)s);
            return;
        }
    }
    k->magic = CONTROLLER_MAGIC;
    k->handle = handle_for_opaque(k);
    gw32(A(c, 1), k->handle);
    R32(c, 0);
}

BRIDGE(b_AUMIDIControllerDispose)
{
    struct controller *k = controller_of(A(c, 0));
    if (!k) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    k->magic = 0;
    handle_drop(k->handle);
    if (k->port) MIDIPortDispose(k->port);
    if (k->destination) MIDIEndpointDispose(k->destination);
    if (k->client) MIDIClientDispose(k->client);
    free(k->channels);
    free(k->events);
    pthread_mutex_destroy(&k->lock);
    free(k);
    R32(c, 0);
}

BRIDGE(b_AUMIDIControllerMapChannelToAU)
{
    struct controller *k = controller_of(A(c, 0));
    int32_t source = (int32_t)A(c, 1), dest = (int32_t)A(c, 3);
    if (!k || !A(c, 2) || source < -1 || source > 15) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    pthread_mutex_lock(&k->lock);
    struct channel_map *grown = realloc(k->channels, (k->channel_count + 1) * sizeof(*grown));
    if (grown) {
        k->channels = grown;
        k->channels[k->channel_count++] = (struct channel_map){source, dest, A(c, 2), (uint8_t)A(c, 4) != 0};
    }
    pthread_mutex_unlock(&k->lock);
    R32(c, grown ? 0 : (uint32_t)snd_memFullErr);
}

BRIDGE(b_AUMIDIControllerMapEventToParameter)
{
    struct controller *k = controller_of(A(c, 0));
    uint32_t param = A(c, 3);
    unsigned message = A(c, 1) & 0xf0;
    if (!k || !param || !gr32(param) || message < 0xb0 || message == 0xf0) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    struct event_map e = {(uint8_t)A(c, 1), (uint16_t)A(c, 2), gr32(param), gr32(param + 4), gr32(param + 8),
                          gr32(param + 12)};
    pthread_mutex_lock(&k->lock);
    size_t i = 0;
    int cc = (e.status & 0xf0) == 0xb0;
    while (i < k->event_count && !(k->events[i].status == e.status && (!cc || k->events[i].control == e.control))) ++i;
    int ok = 1;
    if (i == k->event_count) {
        struct event_map *grown = realloc(k->events, (k->event_count + 1) * sizeof(*grown));
        if (grown) {
            k->events = grown;
            ++k->event_count;
        } else {
            ok = 0;
        }
    }
    if (ok) k->events[i] = e;
    pthread_mutex_unlock(&k->lock);
    R32(c, ok ? 0 : (uint32_t)snd_memFullErr);
}

BRIDGE(b_AUMIDIControllerUnmapAudioUnit)
{
    struct controller *k = controller_of(A(c, 0));
    if (!k) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    pthread_mutex_lock(&k->lock);
    size_t n = 0;
    for (size_t i = 0; i < k->channel_count; ++i)
        if (k->channels[i].unit != A(c, 1)) k->channels[n++] = k->channels[i];
    k->channel_count = n;
    n = 0;
    for (size_t i = 0; i < k->event_count; ++i)
        if (k->events[i].unit != A(c, 1)) k->events[n++] = k->events[i];
    k->event_count = n;
    pthread_mutex_unlock(&k->lock);
    R32(c, 0);
}

BRIDGE(b_AUMIDIControllerHandleMIDI)
{
    struct controller *k = controller_of(A(c, 0));
    uint32_t list = A(c, 1);
    if (!k || !list) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    uint32_t count = gr32(list), at = list + 4;
    for (uint32_t i = 0; i < count && gmem_is_mapped(at, 10); ++i) {
        uint16_t length = gr16(at + 8);
        if (!gmem_is_mapped(at + 10, length)) break;
        parse(k, g2h(at + 10), length);
        at += 10 + length;
    }
    R32(c, 0);
}

static OSStatus connect(struct controller *k, MIDIEndpointRef source, int on)
{
    SInt32 id = 0;
    if (MIDIObjectGetIntegerProperty(source, kMIDIPropertyUniqueID, &id)) return kMIDIObjectNotFound_;
    OSStatus s = noErr;
    pthread_mutex_lock(&k->lock);
    if (!k->client) s = s32_midi_client(CFSTR("32Silicon AUMIDIController"), NULL, NULL, &k->client);
    if (!s && !k->port) s = MIDIInputPortCreate(k->client, CFSTR("input"), read_proc, k, &k->port);
    pthread_mutex_unlock(&k->lock);
    if (s) return s;
    return on ? MIDIPortConnectSource(k->port, source, NULL) : MIDIPortDisconnectSource(k->port, source);
}

BRIDGE(b_AUMIDIControllerConnectSource)
{
    struct controller *k = controller_of(A(c, 0));
    R32(c, k ? (uint32_t)connect(k, (MIDIEndpointRef)A(c, 1), 1) : (uint32_t)paramErr_);
}

BRIDGE(b_AUMIDIControllerDisconnectSource)
{
    struct controller *k = controller_of(A(c, 0));
    R32(c, k ? (uint32_t)connect(k, (MIDIEndpointRef)A(c, 1), 0) : (uint32_t)paramErr_);
}

BRIDGE(b_AUMIDIControllerExportXMLNames)
{
    struct controller *k = controller_of(A(c, 0));
    if (!k || !A(c, 1)) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    const char *tmp = getenv("TMPDIR");
    char path[1024];
    pthread_mutex_lock(&k->lock);
    unsigned n = ++exported;
    snprintf(path, sizeof(path), "%s%sAUMIDIController-%u.midnam", tmp && tmp[0] ? tmp : "/tmp",
             tmp && tmp[0] && tmp[strlen(tmp) - 1] == '/' ? "" : "/", n);
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                   "<!DOCTYPE MIDINameDocument PUBLIC \"-//MIDI Manufacturers Association//DTD MIDINameDocument 1.0//EN\" "
                   "\"http://www.midi.org/dtds/MIDINameDocument10.dtd\">\n<MIDINameDocument>\n"
                   "  <Author>32Silicon AUMIDIController</Author>\n  <MasterDeviceNames>\n"
                   "    <Manufacturer>Apple</Manufacturer>\n    <Model>AUMIDIController</Model>\n"
                   "    <CustomDeviceMode Name=\"Default\">\n      <ChannelNameSetAssignments>\n");
        for (size_t i = 0; i < k->channel_count; ++i)
            fprintf(f, "        <ChannelNameSetAssign Channel=\"%d\" NameSet=\"Unit %08x\"/>\n",
                    k->channels[i].source < 0 ? 0 : k->channels[i].source + 1, k->channels[i].unit);
        fprintf(f, "      </ChannelNameSetAssignments>\n    </CustomDeviceMode>\n    <ControlNameList Name=\"Controls\">\n");
        for (size_t i = 0; i < k->event_count; ++i)
            if ((k->events[i].status & 0xf0) == 0xb0)
                fprintf(f, "      <Control Type=\"7bit\" Number=\"%u\" Name=\"Parameter %u\"/>\n", k->events[i].control,
                        k->events[i].id);
        fprintf(f, "    </ControlNameList>\n  </MasterDeviceNames>\n</MIDINameDocument>\n");
        fclose(f);
    }
    pthread_mutex_unlock(&k->lock);
    CFURLRef url = f ? url_for(path, 0) : NULL;
    gw32(A(c, 1), url ? cf_give(url) : 0);
    R32(c, url ? 0 : (uint32_t)(int32_t)s32_errno_oserr(errno));
}

static const struct bridge_def defs[] = {
    BFN("_NewMusicPlayer", b_NewMusicPlayer),
    BFN("_DisposeMusicPlayer", b_DisposeMusicPlayer),
    BFN("_MusicPlayerSetSequence", b_MusicPlayerSetSequence),
    BFN("_MusicPlayerGetSequence", b_MusicPlayerGetSequence),
    BFN("_MusicPlayerSetTime", b_MusicPlayerSetTime),
    BFN("_MusicPlayerGetTime", b_MusicPlayerGetTime),
    BFN("_MusicPlayerGetHostTimeForBeats", b_MusicPlayerGetHostTimeForBeats),
    BFN("_MusicPlayerGetBeatsForHostTime", b_MusicPlayerGetBeatsForHostTime),
    BFN("_MusicPlayerPreroll", b_MusicPlayerPreroll),
    BFN("_MusicPlayerStart", b_MusicPlayerStart),
    BFN("_MusicPlayerStop", b_MusicPlayerStop),
    BFN("_MusicPlayerIsPlaying", b_MusicPlayerIsPlaying),
    BFN("_MusicPlayerSetPlayRateScalar", b_MusicPlayerSetPlayRateScalar),
    BFN("_MusicPlayerGetPlayRateScalar", b_MusicPlayerGetPlayRateScalar),
    BFN("_NewMusicSequence", b_NewMusicSequence),
    BFN("_DisposeMusicSequence", b_DisposeMusicSequence),
    BFN("_MusicSequenceNewTrack", b_MusicSequenceNewTrack),
    BFN("_MusicSequenceDisposeTrack", b_MusicSequenceDisposeTrack),
    BFN("_MusicSequenceGetTrackCount", b_MusicSequenceGetTrackCount),
    BFN("_MusicSequenceGetIndTrack", b_MusicSequenceGetIndTrack),
    BFN("_MusicSequenceGetTrackIndex", b_MusicSequenceGetTrackIndex),
    BFN("_MusicSequenceGetTempoTrack", b_MusicSequenceGetTempoTrack),
    BFN("_MusicSequenceSetAUGraph", b_MusicSequenceSetAUGraph),
    BFN("_MusicSequenceGetAUGraph", b_MusicSequenceGetAUGraph),
    BFN("_MusicSequenceSetMIDIEndpoint", b_MusicSequenceSetMIDIEndpoint),
    BFN("_MusicSequenceSetSequenceType", b_MusicSequenceSetSequenceType),
    BFN("_MusicSequenceGetSequenceType", b_MusicSequenceGetSequenceType),
    BFN("_MusicSequenceFileLoad", b_MusicSequenceFileLoad),
    BFN("_MusicSequenceFileLoadData", b_MusicSequenceFileLoadData),
    BFN("_MusicSequenceFileCreate", b_MusicSequenceFileCreate),
    BFN("_MusicSequenceFileCreateData", b_MusicSequenceFileCreateData),
    BFN("_MusicSequenceReverse", b_MusicSequenceReverse),
    BFN("_MusicSequenceGetSecondsForBeats", b_MusicSequenceGetSecondsForBeats),
    BFN("_MusicSequenceGetBeatsForSeconds", b_MusicSequenceGetBeatsForSeconds),
    BFN("_MusicSequenceSetUserCallback", b_MusicSequenceSetUserCallback),
    BFN("_MusicSequenceBeatsToBarBeatTime", b_MusicSequenceBeatsToBarBeatTime),
    BFN("_MusicSequenceBarBeatTimeToBeats", b_MusicSequenceBarBeatTimeToBeats),
    BFN("_MusicSequenceGetInfoDictionary", b_MusicSequenceGetInfoDictionary),
    BFN("_MusicTrackGetSequence", b_MusicTrackGetSequence),
    BFN("_MusicTrackSetDestNode", b_MusicTrackSetDestNode),
    BFN("_MusicTrackSetDestMIDIEndpoint", b_MusicTrackSetDestMIDIEndpoint),
    BFN("_MusicTrackGetDestNode", b_MusicTrackGetDestNode),
    BFN("_MusicTrackGetDestMIDIEndpoint", b_MusicTrackGetDestMIDIEndpoint),
    BFN("_MusicTrackSetProperty", b_MusicTrackSetProperty),
    BFN("_MusicTrackGetProperty", b_MusicTrackGetProperty),
    BFN("_MusicTrackMoveEvents", b_MusicTrackMoveEvents),
    BFN("_MusicTrackClear", b_MusicTrackClear),
    BFN("_MusicTrackCut", b_MusicTrackCut),
    BFN("_MusicTrackCopyInsert", b_MusicTrackCopyInsert),
    BFN("_MusicTrackMerge", b_MusicTrackMerge),
    BFN("_MusicTrackNewMIDINoteEvent", b_MusicTrackNewMIDINoteEvent),
    BFN("_MusicTrackNewMIDIChannelEvent", b_MusicTrackNewMIDIChannelEvent),
    BFN("_MusicTrackNewMIDIRawDataEvent", b_MusicTrackNewMIDIRawDataEvent),
    BFN("_MusicTrackNewExtendedNoteEvent", b_MusicTrackNewExtendedNoteEvent),
    BFN("_MusicTrackNewExtendedControlEvent", b_MusicTrackNewExtendedControlEvent),
    BFN("_MusicTrackNewParameterEvent", b_MusicTrackNewParameterEvent),
    BFN("_MusicTrackNewExtendedTempoEvent", b_MusicTrackNewExtendedTempoEvent),
    BFN("_MusicTrackNewMetaEvent", b_MusicTrackNewMetaEvent),
    BFN("_MusicTrackNewUserEvent", b_MusicTrackNewUserEvent),
    BFN("_MusicTrackNewAUPresetEvent", b_MusicTrackNewAUPresetEvent),
    BFN("_NewMusicEventIterator", b_NewMusicEventIterator),
    BFN("_DisposeMusicEventIterator", b_DisposeMusicEventIterator),
    BFN("_MusicEventIteratorSeek", b_MusicEventIteratorSeek),
    BFN("_MusicEventIteratorNextEvent", b_MusicEventIteratorNextEvent),
    BFN("_MusicEventIteratorPreviousEvent", b_MusicEventIteratorPreviousEvent),
    BFN("_MusicEventIteratorGetEventInfo", b_MusicEventIteratorGetEventInfo),
    BFN("_MusicEventIteratorSetEventInfo", b_MusicEventIteratorSetEventInfo),
    BFN("_MusicEventIteratorSetEventTime", b_MusicEventIteratorSetEventTime),
    BFN("_MusicEventIteratorDeleteEvent", b_MusicEventIteratorDeleteEvent),
    BFN("_MusicEventIteratorHasPreviousEvent", b_MusicEventIteratorHasPreviousEvent),
    BFN("_MusicEventIteratorHasNextEvent", b_MusicEventIteratorHasNextEvent),
    BFN("_MusicEventIteratorHasCurrentEvent", b_MusicEventIteratorHasCurrentEvent),
    BFN("_MusicSequenceLoadSMF", b_MusicSequenceLoadSMF),
    BFN("_MusicSequenceLoadSMFData", b_MusicSequenceLoadSMFData),
    BFN("_MusicSequenceSaveSMF", b_MusicSequenceSaveSMF),
    BFN("_MusicSequenceLoadSMFWithFlags", b_MusicSequenceLoadSMFWithFlags),
    BFN("_MusicSequenceLoadSMFDataWithFlags", b_MusicSequenceLoadSMFDataWithFlags),
    BFN("_MusicSequenceSaveMIDIFile", b_MusicSequenceSaveMIDIFile),
    BFN("_MusicSequenceSaveSMFData", b_MusicSequenceSaveSMFData),
    BFN("_NewMusicTrackFrom", b_NewMusicTrackFrom),
    BFN("_AUMIDIControllerCreate", b_AUMIDIControllerCreate),
    BFN("_AUMIDIControllerDispose", b_AUMIDIControllerDispose),
    BFN("_AUMIDIControllerMapChannelToAU", b_AUMIDIControllerMapChannelToAU),
    BFN("_AUMIDIControllerMapEventToParameter", b_AUMIDIControllerMapEventToParameter),
    BFN("_AUMIDIControllerUnmapAudioUnit", b_AUMIDIControllerUnmapAudioUnit),
    BFN("_AUMIDIControllerHandleMIDI", b_AUMIDIControllerHandleMIDI),
    BFN("_AUMIDIControllerConnectSource", b_AUMIDIControllerConnectSource),
    BFN("_AUMIDIControllerDisconnectSource", b_AUMIDIControllerDisconnectSource),
    BFN("_AUMIDIControllerExportXMLNames", b_AUMIDIControllerExportXMLNames),
};

void bridge_music_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
