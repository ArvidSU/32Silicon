#include "audio.h"

#include <stdlib.h>

enum { TIME_STAMP = 64, G_REGION = 92, G_SLICE = 92, G_SLICE_FLAGS = 72 };

struct region {
    AudioUnit unit;
    uint32_t proc, user, file;
    struct region *next;
};

struct slice {
    ScheduledAudioSlice host;
    struct habl list;
    uint32_t guest;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct region *regions;

static void region_done(void *refcon, ScheduledAudioFileRegion *r, OSStatus result)
{
    struct region *k = refcon;
    uint32_t cell = r ? gcalloc(1, G_REGION) : 0;
    if (cell) {
        memcpy(g2h(cell), &r->mTimeStamp, TIME_STAMP);
        s32_time_field_to_guest(g2h(cell), 8);
        gw32(cell + 64, k->proc);
        gw32(cell + 68, k->user);
        gw32(cell + 72, k->file);
        gw32(cell + 76, r->mLoopCount);
        gw64(cell + 80, (uint64_t)r->mStartFrame);
        gw32(cell + 88, r->mFramesToPlay);
    }
    uint32_t args[3] = {k->user, cell, (uint32_t)result};
    audio_guest_call(k->proc, args, 3);
    if (cell) gfree(cell);
}

static OSStatus set_region(AudioUnit unit, AudioUnitScope scope, AudioUnitElement element, uint32_t data)
{
    ScheduledAudioFileRegion r;
    memset(&r, 0, sizeof(r));
    memcpy(&r.mTimeStamp, g2h(data), TIME_STAMP);
    s32_time_field_to_host(&r.mTimeStamp, 8);
    r.mAudioFile = s32_audio_file_host(gr32(data + 72));
    r.mLoopCount = gr32(data + 76);
    r.mStartFrame = (SInt64)gr64(data + 80);
    r.mFramesToPlay = gr32(data + 88);
    if (gr32(data + 64)) {
        struct region *k = calloc(1, sizeof(*k));
        if (!k) return kAudio_MemFullError;
        *k = (struct region){unit, gr32(data + 64), gr32(data + 68), gr32(data + 72), NULL};
        pthread_mutex_lock(&lock);
        k->next = regions;
        regions = k;
        pthread_mutex_unlock(&lock);
        r.mCompletionProc = region_done;
        r.mCompletionProcUserData = k;
    }
    return AudioUnitSetProperty(unit, kAudioUnitProperty_ScheduledFileRegion, scope, element, &r, sizeof(r));
}

static void slice_done(void *refcon, ScheduledAudioSlice *host)
{
    struct slice *s = refcon;
    uint32_t guest = s->guest, proc = gr32(guest + 64), user = gr32(guest + 68);
    gw32(guest + G_SLICE_FLAGS, host->mFlags);
    habl_free(&s->list);
    free(s);
    if (proc) {
        uint32_t args[2] = {user, guest};
        audio_guest_call(proc, args, 2);
    }
}

static OSStatus set_slice(AudioUnit unit, AudioUnitScope scope, AudioUnitElement element, uint32_t data)
{
    struct slice *s = calloc(1, sizeof(*s));
    if (!s) return kAudio_MemFullError;
    s->guest = data;
    memcpy(&s->host.mTimeStamp, g2h(data), TIME_STAMP);
    s32_time_field_to_host(&s->host.mTimeStamp, 8);
    s->host.mCompletionProc = slice_done;
    s->host.mCompletionProcUserData = s;
    s->host.mFlags = gr32(data + G_SLICE_FLAGS);
    s->host.mNumberFrames = gr32(data + 84);
    s->host.mBufferList = habl_from_guest(&s->list, gr32(data + 88));
    OSStatus status =
        AudioUnitSetProperty(unit, kAudioUnitProperty_ScheduleAudioSlice, scope, element, &s->host, sizeof(s->host));
    if (status) {
        habl_free(&s->list);
        free(s);
    }
    return status;
}

static OSStatus set_files(AudioUnit unit, AudioUnitScope scope, AudioUnitElement element, uint32_t data, uint32_t size)
{
    uint32_t count = size / 4;
    AudioFileID *files = calloc(count ? count : 1, sizeof(*files));
    if (!files) return kAudio_MemFullError;
    for (uint32_t k = 0; k < count; ++k) files[k] = s32_audio_file_host(gr32(data + 4 * k));
    OSStatus status = AudioUnitSetProperty(unit, kAudioUnitProperty_ScheduledFileIDs, scope, element, files,
                                           (UInt32)(count * sizeof(*files)));
    free(files);
    return status;
}

int audio_player_property(AudioUnitPropertyID id)
{
    return id == kAudioUnitProperty_ScheduledFileIDs || id == kAudioUnitProperty_ScheduledFileRegion ||
           id == kAudioUnitProperty_ScheduleAudioSlice;
}

uint32_t audio_player_size(AudioUnitPropertyID id, UInt32 host_size)
{
    if (id == kAudioUnitProperty_ScheduleAudioSlice) return G_SLICE;
    if (id == kAudioUnitProperty_ScheduledFileRegion) return G_REGION;
    return host_size / 2;
}

OSStatus audio_player_set(AudioUnit unit, AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element,
                          uint32_t data, uint32_t size)
{
    if (!data) return kAudio_ParamError;
    if (id == kAudioUnitProperty_ScheduledFileIDs) return set_files(unit, scope, element, data, size);
    if (size < audio_player_size(id, 0)) return kAudioUnitErr_InvalidPropertyValue;
    return id == kAudioUnitProperty_ScheduledFileRegion ? set_region(unit, scope, element, data)
                                                        : set_slice(unit, scope, element, data);
}

void audio_player_forget(AudioUnit unit)
{
    pthread_mutex_lock(&lock);
    for (struct region **at = &regions; *at;) {
        struct region *k = *at;
        if (k->unit == unit) {
            *at = k->next;
            free(k);
        } else {
            at = &k->next;
        }
    }
    pthread_mutex_unlock(&lock);
}
