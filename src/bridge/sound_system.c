#include "sound_internal.h"
#include "carbon_files.h"
#include "handles.h"
#include "../log.h"

#include <CoreServices/CoreServices.h>
#include <dispatch/dispatch.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <sys/stat.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum {
    sysBeepEnable = 1, FULL_VOLUME = 0x0100, kSystemSoundUnspecifiedError_ = -1500, kUserDomain_ = -32763,
    fsRdPerm_ = 1, fsRdWrPerm_ = 3,
};

struct clip {
    float *samples;
    uint32_t frames, channels;
    double rate;
    _Atomic int refs;
};

struct player {
    struct audio_output out;
    pthread_mutex_t lock;
    pthread_cond_t cond;
    struct clip *clip;
    uint64_t position;
    uint32_t volume;
    uint32_t action;
    int ended, closed;
    _Atomic int refs;
};

struct action {
    uint32_t id;
    struct clip *clip;
    uint32_t proc, data;
    CFRunLoopRef loop;
    CFStringRef mode;
    struct action *next;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct player *alert;
static struct action *actions;
static uint32_t next_action = 1;
static _Atomic int beep_state = sysBeepEnable;
static _Atomic uint32_t beep_volume = 0x01000100;

static void clip_release(struct clip *c)
{
    if (c && atomic_fetch_sub(&c->refs, 1) == 1) {
        free(c->samples);
        free(c);
    }
}

float *snd_load_file(const char *path, uint32_t *frames_out, uint32_t *channels_out, double *rate_out, uint32_t *bits_out)
{
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    ExtAudioFileRef file = NULL;
    OSStatus s = url ? ExtAudioFileOpenURL(url, &file) : -1;
    if (url) CFRelease(url);
    if (s || !file) return NULL;
    AudioStreamBasicDescription format = {0}, client = {0};
    UInt32 size = sizeof(format);
    if (ExtAudioFileGetProperty(file, kExtAudioFileProperty_FileDataFormat, &size, &format) ||
        format.mSampleRate <= 0 || !format.mChannelsPerFrame) {
        ExtAudioFileDispose(file);
        return NULL;
    }
    uint32_t channels = format.mChannelsPerFrame >= 2 ? 2 : 1, frames = 0, room = 0;
    client.mSampleRate = format.mSampleRate;
    client.mFormatID = kAudioFormatLinearPCM;
    client.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    client.mBitsPerChannel = 32;
    client.mChannelsPerFrame = channels;
    client.mFramesPerPacket = 1;
    client.mBytesPerFrame = client.mBytesPerPacket = 4 * channels;
    if (ExtAudioFileSetProperty(file, kExtAudioFileProperty_ClientDataFormat, sizeof(client), &client)) {
        ExtAudioFileDispose(file);
        return NULL;
    }
    float *samples = NULL;
    for (;;) {
        if (frames + 4096 > room) {
            uint32_t bigger = room ? room * 2 : 65536;
            float *grown = realloc(samples, (size_t)bigger * channels * sizeof(float));
            if (!grown) break;
            samples = grown;
            room = bigger;
        }
        UInt32 n = room - frames;
        AudioBufferList list = {1, {{channels, n * 4 * channels, samples + (size_t)frames * channels}}};
        if (ExtAudioFileRead(file, &n, &list) || !n) break;
        frames += n;
        if (frames > (1u << 26)) break;
    }
    ExtAudioFileDispose(file);
    if (!frames) {
        free(samples);
        return NULL;
    }
    *frames_out = frames;
    *channels_out = channels;
    *rate_out = format.mSampleRate;
    if (bits_out) *bits_out = format.mBitsPerChannel;
    return samples;
}

static struct clip *clip_load(const char *path)
{
    struct clip *c = calloc(1, sizeof(*c));
    if (!c) return NULL;
    c->samples = snd_load_file(path, &c->frames, &c->channels, &c->rate, NULL);
    if (!c->samples) {
        free(c);
        return NULL;
    }
    atomic_store(&c->refs, 1);
    return c;
}

static struct clip *alert_loaded;

static void load_alert(void)
{
    char path[1024] = "";
    CFPropertyListRef value = CFPreferencesCopyAppValue(CFSTR("com.apple.sound.beep.sound"), kCFPreferencesAnyApplication);
    struct stat st;
    if (value && CFGetTypeID(value) == CFStringGetTypeID() &&
        (!CFStringGetFileSystemRepresentation(value, path, sizeof(path)) || stat(path, &st) || !S_ISREG(st.st_mode)))
        path[0] = 0;
    if (value) CFRelease(value);
    if (path[0]) alert_loaded = clip_load(path);
    if (!alert_loaded) alert_loaded = clip_load("/System/Library/Sounds/Funk.aiff");
}

static struct clip *alert_clip(void)
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, load_alert);
    if (alert_loaded) atomic_fetch_add(&alert_loaded->refs, 1);
    return alert_loaded;
}

static void player_release(struct player *p)
{
    if (atomic_fetch_sub(&p->refs, 1) != 1) return;
    clip_release(p->clip);
    pthread_cond_destroy(&p->cond);
    pthread_mutex_destroy(&p->lock);
    free(p);
}

static void complete(uint32_t id)
{
    pthread_mutex_lock(&lock);
    struct action *a = actions;
    while (a && a->id != id) a = a->next;
    uint32_t proc = a ? a->proc : 0, data = a ? a->data : 0;
    CFRunLoopRef loop = proc ? (CFRunLoopRef)CFRetain(a->loop) : NULL;
    CFStringRef mode = proc ? CFRetain(a->mode) : NULL;
    pthread_mutex_unlock(&lock);
    if (!proc) return;
    CFRunLoopPerformBlock(loop, mode, ^{
        uint32_t args[2] = {id, data};
        cpu_call(proc, args, 2);
    });
    CFRunLoopWakeUp(loop);
    CFRelease(loop);
    CFRelease(mode);
}

static void finish(struct player *p)
{
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
        audio_output_close(&p->out);
        pthread_mutex_lock(&lock);
        if (alert == p) alert = NULL;
        pthread_mutex_unlock(&lock);
        pthread_mutex_lock(&p->lock);
        uint32_t action = p->action;
        p->closed = 1;
        pthread_cond_broadcast(&p->cond);
        pthread_mutex_unlock(&p->lock);
        if (action) complete(action);
        player_release(p);
    });
}

static OSStatus render(void *refcon, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time, UInt32 bus,
                       UInt32 frames, AudioBufferList *io)
{
    struct player *p = refcon;
    float *out = io->mBuffers[0].mData;
    memset(out, 0, io->mBuffers[0].mDataByteSize);
    pthread_mutex_lock(&p->lock);
    if (!p->ended && p->clip) {
        const struct clip *c = p->clip;
        uint64_t left = c->frames > p->position ? c->frames - p->position : 0;
        uint32_t n = frames < left ? frames : (uint32_t)left;
        float l = (p->volume & 0xffff) / 256.0f, r = (p->volume >> 16) / 256.0f;
        const float *in = c->samples + (size_t)p->position * c->channels;
        for (uint32_t k = 0; k < n; ++k) {
            float a = in[k * c->channels], b = c->channels > 1 ? in[k * c->channels + 1] : a;
            out[2 * k] = a * l;
            out[2 * k + 1] = b * r;
        }
        p->position += n;
        if (p->position >= c->frames) {
            p->ended = 1;
            finish(p);
        }
    }
    pthread_mutex_unlock(&p->lock);
    return noErr;
}

static struct player *player_start(struct clip *c, uint32_t volume, uint32_t action)
{
    struct player *p = calloc(1, sizeof(*p));
    if (!p) {
        clip_release(c);
        return NULL;
    }
    pthread_mutex_init(&p->lock, NULL);
    pthread_cond_init(&p->cond, NULL);
    p->clip = c;
    p->volume = volume;
    p->action = action;
    atomic_store(&p->refs, 2);
    AudioStreamBasicDescription f = {0};
    f.mSampleRate = c->rate;
    f.mFormatID = kAudioFormatLinearPCM;
    f.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    f.mBitsPerChannel = 32;
    f.mChannelsPerFrame = 2;
    f.mFramesPerPacket = 1;
    f.mBytesPerFrame = f.mBytesPerPacket = 8;
    if (audio_output_open(&p->out, &f, render, p, "alert") || audio_output_start(&p->out)) {
        s32_warn("audio: could not open an output for a system sound");
        p->ended = 1;
        finish(p);
    }
    return p;
}

static struct player *alert_play(struct clip *c, uint32_t action)
{
    if (!c) return NULL;
    uint32_t volume = atomic_load(&beep_volume);
    pthread_mutex_lock(&lock);
    struct player *p = alert;
    if (p) {
        pthread_mutex_lock(&p->lock);
        if (!p->ended) {
            struct clip *old = p->clip;
            uint32_t replaced = p->action;
            p->clip = c;
            p->position = 0;
            p->volume = volume;
            p->action = action;
            atomic_fetch_add(&p->refs, 1);
            pthread_mutex_unlock(&p->lock);
            pthread_mutex_unlock(&lock);
            clip_release(old);
            if (replaced) complete(replaced);
            return p;
        }
        pthread_mutex_unlock(&p->lock);
    }
    p = player_start(c, volume, action);
    if (p) alert = p;
    pthread_mutex_unlock(&lock);
    return p;
}

BRIDGE(b_SysBeep)
{
    if (!atomic_load(&beep_state)) return;
    struct player *p = alert_play(alert_clip(), 0);
    if (p) player_release(p);
}

BRIDGE(b_AlertSoundPlay)
{
    if (!atomic_load(&beep_state)) return;
    struct player *p = alert_play(alert_clip(), 0);
    if (p) player_release(p);
}

static struct clip *action_clip(uint32_t id)
{
    pthread_mutex_lock(&lock);
    struct action *a = actions;
    while (a && a->id != id) a = a->next;
    struct clip *c = a ? a->clip : NULL;
    if (c) atomic_fetch_add(&c->refs, 1);
    pthread_mutex_unlock(&lock);
    return c;
}

BRIDGE(b_AlertSoundPlayCustomSound)
{
    if (!atomic_load(&beep_state)) return;
    struct player *p = alert_play(action_clip(A(c, 0)), A(c, 0));
    if (p) player_release(p);
}

BRIDGE(b_SystemSoundPlay)
{
    struct clip *clip = action_clip(A(c, 0));
    struct player *p = clip ? player_start(clip, 0x01000100, A(c, 0)) : NULL;
    if (p) player_release(p);
}

BRIDGE(b_SystemSoundGetActionID)
{
    const char *path = s32_fsref_path(A(c, 0));
    struct clip *clip = path ? clip_load(path) : NULL;
    struct action *a = clip ? calloc(1, sizeof(*a)) : NULL;
    if (!a) {
        clip_release(clip);
        R32(c, (uint32_t)kSystemSoundUnspecifiedError_);
        return;
    }
    a->clip = clip;
    pthread_mutex_lock(&lock);
    a->id = next_action++;
    a->next = actions;
    actions = a;
    pthread_mutex_unlock(&lock);
    if (A(c, 1)) gw32(A(c, 1), a->id);
    R32(c, 0);
}

static void clear_routine(struct action *a)
{
    if (a->loop) CFRelease(a->loop);
    if (a->mode) CFRelease(a->mode);
    a->loop = NULL;
    a->mode = NULL;
    a->proc = a->data = 0;
}

BRIDGE(b_SystemSoundRemoveActionID)
{
    pthread_mutex_lock(&lock);
    struct action **at = &actions;
    while (*at && (*at)->id != A(c, 0)) at = &(*at)->next;
    struct action *a = *at;
    if (a) *at = a->next;
    pthread_mutex_unlock(&lock);
    if (!a) {
        R32(c, (uint32_t)kSystemSoundUnspecifiedError_);
        return;
    }
    clear_routine(a);
    clip_release(a->clip);
    free(a);
    R32(c, 0);
}

BRIDGE(b_SystemSoundSetCompletionRoutine)
{
    CFRunLoopRef loop = A(c, 1) ? (CFRunLoopRef)s32_cf_from_guest(A(c, 1)) : CFRunLoopGetMain();
    CFStringRef mode = A(c, 2) ? (CFStringRef)s32_cf_from_guest(A(c, 2)) : kCFRunLoopDefaultMode;
    if (!loop || !mode || CFGetTypeID(loop) != CFRunLoopGetTypeID() || CFGetTypeID(mode) != CFStringGetTypeID()) {
        R32(c, (uint32_t)snd_paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    struct action *a = actions;
    while (a && a->id != A(c, 0)) a = a->next;
    if (a) {
        clear_routine(a);
        a->proc = A(c, 3);
        a->data = A(c, 4);
        a->loop = (CFRunLoopRef)CFRetain(loop);
        a->mode = CFRetain(mode);
    }
    pthread_mutex_unlock(&lock);
    R32(c, a ? 0 : (uint32_t)kSystemSoundUnspecifiedError_);
}

BRIDGE(b_SystemSoundRemoveCompletionRoutine)
{
    pthread_mutex_lock(&lock);
    struct action *a = actions;
    while (a && a->id != A(c, 0)) a = a->next;
    if (a) clear_routine(a);
    pthread_mutex_unlock(&lock);
}

BRIDGE(b_SndGetSysBeepState)
{
    if (A(c, 0)) gw16(A(c, 0), (uint16_t)atomic_load(&beep_state));
}

BRIDGE(b_SndSetSysBeepState)
{
    atomic_store(&beep_state, (int16_t)A(c, 0) ? sysBeepEnable : 0);
    R32(c, 0);
}

BRIDGE(b_GetSysBeepVolume)
{
    if (A(c, 0)) gw32(A(c, 0), atomic_load(&beep_volume));
    R32(c, 0);
}

BRIDGE(b_SetSysBeepVolume)
{
    uint32_t volume = A(c, 0) >> 16;
    if (volume > FULL_VOLUME) volume = FULL_VOLUME;
    atomic_store(&beep_volume, volume << 16 | volume);
    R32(c, 0);
}

BRIDGE(b_UnsignedFixedMulDiv) { R32(c, UnsignedFixedMulDiv(A(c, 0), A(c, 1), A(c, 2))); }

static uint32_t call(const char *name, const uint32_t *args, unsigned count)
{
    return (uint32_t)cpu_call(bridge_lookup(name), args, count);
}

static int16_t res_error(void)
{
    return (int16_t)call("_ResError", NULL, 0);
}

static int preferences_file(int create, uint32_t *dir, char *path, size_t size)
{
    char folder[1024];
    if (s32_folder_path(kUserDomain_, 'pref', create, folder, sizeof(folder))) return 0;
    char canonical[1024];
    s32_canonical(folder, canonical, sizeof(canonical));
    *dir = s32_path_node(canonical);
    s32_join(path, size, canonical, "Sound Preferences");
    return *dir != 0;
}

static int16_t with_preferences(uint32_t type, uint32_t name, uint32_t h, int set)
{
    char path[1024];
    uint32_t dir = 0;
    struct stat st;
    if (!h) return snd_paramErr;
    if (!preferences_file(set, &dir, path, sizeof(path))) return set ? -43 : snd_resNotFound;
    int exists = stat(path, &st) == 0;
    if (!exists && !set) return snd_resNotFound;
    uint32_t file_name = gcalloc(1, 32);
    memcpy(g2h(file_name), "\021Sound Preferences", 18);
    uint32_t vref = (uint32_t)(int32_t)S32_VOLUME_REFNUM;
    if (!exists) {
        uint32_t args[3] = {vref, dir, file_name};
        call("_HCreateResFile", args, 3);
    }
    uint32_t saved = call("_CurResFile", NULL, 0);
    uint32_t open_args[4] = {vref, dir, file_name, set ? fsRdWrPerm_ : fsRdPerm_};
    int16_t ref = (int16_t)call("_HOpenResFile", open_args, 4);
    int16_t err = ref == -1 ? (set ? res_error() : snd_resNotFound) : 0;
    if (ref != -1) {
        uint32_t find[2] = {type, name};
        uint32_t found = call("_Get1NamedResource", find, 2);
        uint32_t size = s32_handle_size(h);
        if (!set) {
            uint32_t got = found ? s32_handle_size(found) : 0;
            if (!found) err = snd_resNotFound;
            else if (s32_handle_resize(h, got)) err = snd_memFullErr;
            else if (got) memcpy(g2h(gr32(h)), g2h(gr32(found)), got);
        } else if (found) {
            if (s32_handle_resize(found, size)) err = snd_memFullErr;
            else {
                if (size) memcpy(g2h(gr32(found)), g2h(gr32(h)), size);
                call("_ChangedResource", &found, 1);
                err = res_error();
            }
        } else {
            uint32_t copy = s32_handle_new(size, 0);
            if (!copy) {
                err = snd_memFullErr;
            } else {
                if (size) memcpy(g2h(gr32(copy)), g2h(gr32(h)), size);
                uint32_t off = 0, on = 1;
                call("_SetResLoad", &off, 1);
                int16_t id = 128;
                for (;; ++id) {
                    uint32_t probe[2] = {type, (uint32_t)(int32_t)id};
                    if (!call("_Get1Resource", probe, 2) || id == 32767) break;
                }
                call("_SetResLoad", &on, 1);
                uint32_t add[4] = {copy, type, (uint32_t)(int32_t)id, name};
                call("_AddResource", add, 4);
                err = res_error();
                if (err) s32_handle_dispose(copy);
            }
        }
        if (set && !err) {
            uint32_t r = (uint32_t)(int32_t)ref;
            call("_UpdateResFile", &r, 1);
            err = res_error();
        }
        uint32_t r = (uint32_t)(int32_t)ref;
        call("_CloseResFile", &r, 1);
        call("_UseResFile", &saved, 1);
    }
    gfree(file_name);
    return err;
}

BRIDGE(b_SetSoundPreference) { R32(c, (uint32_t)(int32_t)with_preferences(A(c, 0), A(c, 1), A(c, 2), 1)); }
BRIDGE(b_GetSoundPreference) { R32(c, (uint32_t)(int32_t)with_preferences(A(c, 0), A(c, 1), A(c, 2), 0)); }

static const struct bridge_def defs[] = {
    BFN("_SysBeep", b_SysBeep),
    BFN("_AlertSoundPlay", b_AlertSoundPlay),
    BFN("_AlertSoundPlayCustomSound", b_AlertSoundPlayCustomSound),
    BFN("_SystemSoundPlay", b_SystemSoundPlay),
    BFN("_SystemSoundGetActionID", b_SystemSoundGetActionID),
    BFN("_SystemSoundRemoveActionID", b_SystemSoundRemoveActionID),
    BFN("_SystemSoundSetCompletionRoutine", b_SystemSoundSetCompletionRoutine),
    BFN("_SystemSoundRemoveCompletionRoutine", b_SystemSoundRemoveCompletionRoutine),
    BFN("_NewSystemSoundCompletionUPP", bridge_upp_new),
    BFN("_DisposeSystemSoundCompletionUPP", bridge_upp_dispose),
    BFN("_InvokeSystemSoundCompletionUPP", bridge_upp_invoke2),
    BFN("_SndGetSysBeepState", b_SndGetSysBeepState),
    BFN("_SndSetSysBeepState", b_SndSetSysBeepState),
    BFN("_GetSysBeepVolume", b_GetSysBeepVolume),
    BFN("_SetSysBeepVolume", b_SetSysBeepVolume),
    BFN("_UnsignedFixedMulDiv", b_UnsignedFixedMulDiv),
    BFN("_SetSoundPreference", b_SetSoundPreference),
    BFN("_GetSoundPreference", b_GetSoundPreference),
};

void bridge_sound_system_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
