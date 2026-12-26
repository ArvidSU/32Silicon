#include "audio.h"
#include "format.h"
#include "handles.h"
#include "../log.h"

#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#include <OpenAL/MacOSX_OALExtensions.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

void *s32_music_host(uint32_t handle);
void *s32_toolbox_host(uint32_t handle);

static void *show_target(uint32_t handle)
{
    if (!handle) return NULL;
    void *host = s32_au_graph_host(handle);
    if (!host) host = s32_au_unit_host(handle);
    if (!host) host = s32_music_host(handle);
    if (!host) host = s32_toolbox_host(handle);
    return host;
}

BRIDGE(b_CAShow)
{
    void *host = show_target(A(c, 0));
    if (!host) return;
    CAShowFile(host, stdout);
    fflush(stdout);
}

BRIDGE(b_CAShowFile)
{
    void *host = show_target(A(c, 0));
    FILE *file = bridge_host_file(A(c, 1));
    if (!host || !file) return;
    CAShowFile(host, file);
    fflush(file);
}

BRIDGE(b_AudioServicesGetPropertyInfo)
{
    UInt32 size = 0;
    Boolean writable = 0;
    OSStatus s = AudioServicesGetPropertyInfo(A(c, 0), A(c, 1), AP(c, 2), &size, &writable);
    if (!s && A(c, 3)) gw32(A(c, 3), size);
    if (!s && A(c, 4)) gw8(A(c, 4), writable);
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioServicesGetProperty)
{
    if (!A(c, 3)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    UInt32 size = gr32(A(c, 3));
    OSStatus s = AudioServicesGetProperty(A(c, 0), A(c, 1), AP(c, 2), &size, AP(c, 4));
    if (!s) gw32(A(c, 3), size);
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioServicesSetProperty)
{
    R32(c, (uint32_t)AudioServicesSetProperty(A(c, 0), A(c, 1), AP(c, 2), A(c, 3), AP(c, 4)));
}

struct clock_listener {
    void *clock;
    uint32_t proc, user;
    int dead;
    struct clock_listener *next;
};

static pthread_mutex_t clocks_lock = PTHREAD_MUTEX_INITIALIZER;
static struct clock_listener *clock_listeners;

static void clock_trampoline(void *refcon, CAClockMessage message, const void *param)
{
    struct clock_listener *l = refcon;
    if (l->dead) return;
    uint32_t args[3] = {l->user, message, 0};
    audio_guest_call(l->proc, args, 3);
}

static CAClockRef clock_of(uint32_t handle)
{
    return handle && handle_is(handle) ? handle_host(handle) : NULL;
}

BRIDGE(b_CAClockAddListener)
{
    CAClockRef clock = clock_of(A(c, 0));
    if (!clock || !A(c, 1)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    struct clock_listener *l = calloc(1, sizeof(*l));
    if (!l) {
        R32(c, (uint32_t)kAudio_MemFullError);
        return;
    }
    l->clock = clock;
    l->proc = A(c, 1);
    l->user = A(c, 2);
    OSStatus s = CAClockAddListener(clock, clock_trampoline, l);
    if (s) {
        free(l);
        R32(c, (uint32_t)s);
        return;
    }
    pthread_mutex_lock(&clocks_lock);
    l->next = clock_listeners;
    clock_listeners = l;
    pthread_mutex_unlock(&clocks_lock);
    R32(c, 0);
}

BRIDGE(b_CAClockRemoveListener)
{
    CAClockRef clock = clock_of(A(c, 0));
    if (!clock) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    pthread_mutex_lock(&clocks_lock);
    struct clock_listener *found = NULL;
    for (struct clock_listener *l = clock_listeners; l; l = l->next) {
        if (!l->dead && l->clock == clock && l->proc == A(c, 1) && l->user == A(c, 2)) {
            found = l;
            l->dead = 1;
            break;
        }
    }
    pthread_mutex_unlock(&clocks_lock);
    R32(c, found ? (uint32_t)CAClockRemoveListener(clock, clock_trampoline, found) : (uint32_t)kAudio_ParamError);
}

_Static_assert(sizeof(CABarBeatTime) == 12, "CABarBeatTime");

BRIDGE(b_CAClockBeatsToBarBeatTime)
{
    CAClockRef clock = clock_of(A(c, 0));
    CABarBeatTime t;
    memset(&t, 0, sizeof(t));
    OSStatus s = clock ? CAClockBeatsToBarBeatTime(clock, AD(c, 1), (UInt16)A(c, 3), &t) : (OSStatus)kAudio_ParamError;
    if (!s && A(c, 4)) memcpy(AP(c, 4), &t, sizeof(t));
    R32(c, (uint32_t)s);
}

BRIDGE(b_CAClockBarBeatTimeToBeats)
{
    CAClockRef clock = clock_of(A(c, 0));
    CABarBeatTime t;
    if (!clock || !A(c, 1)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    memcpy(&t, AP(c, 1), sizeof(t));
    CAClockBeats beats = 0;
    OSStatus s = CAClockBarBeatTimeToBeats(clock, &t, &beats);
    if (!s && A(c, 2)) memcpy(AP(c, 2), &beats, 8);
    R32(c, (uint32_t)s);
}

_Static_assert(sizeof(CAClockTime) == 32, "CAClockTime");

static CAClockTime clock_time_in(uint32_t at)
{
    CAClockTime t;
    memcpy(&t, g2h(at), sizeof(t));
    if (t.format == kCAClockTimeFormat_HostTime) t.time.hostTime = s32_time_to_host(t.time.hostTime);
    return t;
}

static void clock_time_out(struct gcall *c, OSStatus s, uint32_t at, CAClockTime *t)
{
    if (!s && at) {
        if (t->format == kCAClockTimeFormat_HostTime) t->time.hostTime = s32_time_to_guest(t->time.hostTime);
        memcpy(g2h(at), t, sizeof(*t));
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_CAClockGetCurrentTime)
{
    CAClockRef clock = clock_of(A(c, 0));
    CAClockTime t = {0};
    OSStatus s = clock ? CAClockGetCurrentTime(clock, A(c, 1), &t) : (OSStatus)kAudio_ParamError;
    clock_time_out(c, s, A(c, 2), &t);
}

BRIDGE(b_CAClockGetStartTime)
{
    CAClockRef clock = clock_of(A(c, 0));
    CAClockTime t = {0};
    OSStatus s = clock ? CAClockGetStartTime(clock, A(c, 1), &t) : (OSStatus)kAudio_ParamError;
    clock_time_out(c, s, A(c, 2), &t);
}

BRIDGE(b_CAClockTranslateTime)
{
    CAClockRef clock = clock_of(A(c, 0));
    if (!clock || !A(c, 1)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    CAClockTime in = clock_time_in(A(c, 1)), t = {0};
    clock_time_out(c, CAClockTranslateTime(clock, &in, A(c, 2), &t), A(c, 3), &t);
}

BRIDGE(b_CAClockSetCurrentTime)
{
    CAClockRef clock = clock_of(A(c, 0));
    if (!clock || !A(c, 1)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    CAClockTime in = clock_time_in(A(c, 1));
    R32(c, (uint32_t)CAClockSetCurrentTime(clock, &in));
}

BRIDGE(b_CAClockGetCurrentTempo)
{
    CAClockRef clock = clock_of(A(c, 0));
    CAClockTime t = {0};
    CAClockTempo tempo = 0;
    OSStatus s = clock ? CAClockGetCurrentTempo(clock, &tempo, &t) : (OSStatus)kAudio_ParamError;
    if (!s && A(c, 1)) memcpy(AP(c, 1), &tempo, 8);
    clock_time_out(c, s, A(c, 2), &t);
}

BRIDGE(b_CAClockSetCurrentTempo)
{
    CAClockRef clock = clock_of(A(c, 0));
    CAClockTime at;
    if (A(c, 3)) at = clock_time_in(A(c, 3));
    R32(c, (uint32_t)(clock ? CAClockSetCurrentTempo(clock, AD(c, 1), A(c, 3) ? &at : NULL) : (OSStatus)kAudio_ParamError));
}

enum { G_METER_ENTRY = 12, METER_ENTRIES = 1024 };

BRIDGE(b_CAClockGetPropertyInfo)
{
    CAClockRef clock = clock_of(A(c, 0));
    UInt32 size = 0;
    Boolean writable = 0;
    OSStatus s = clock ? CAClockGetPropertyInfo(clock, A(c, 1), &size, &writable) : (OSStatus)kAudio_ParamError;
    if (!s) {
        if (A(c, 1) == kCAClockProperty_MeterTrack) size = size / sizeof(CAMeterTrackEntry) * G_METER_ENTRY;
        if (A(c, 1) == kCAClockProperty_Name) size = 4;
        if (A(c, 2)) gw32(A(c, 2), size);
        if (A(c, 3)) gw8(A(c, 3), writable);
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_CAClockGetProperty)
{
    CAClockRef clock = clock_of(A(c, 0));
    if (!clock || !A(c, 2) || !A(c, 3)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    OSStatus s;
    if (A(c, 1) == kCAClockProperty_MeterTrack) {
        CAMeterTrackEntry entries[METER_ENTRIES];
        UInt32 room = gr32(A(c, 2)) / G_METER_ENTRY;
        UInt32 size = (room < METER_ENTRIES ? room : METER_ENTRIES) * sizeof(entries[0]);
        s = CAClockGetProperty(clock, A(c, 1), &size, entries);
        if (!s) {
            UInt32 n = size / sizeof(entries[0]);
            for (UInt32 k = 0; k < n; ++k) memcpy(g2h(A(c, 3) + k * G_METER_ENTRY), &entries[k], G_METER_ENTRY);
            gw32(A(c, 2), n * G_METER_ENTRY);
        }
    } else if (A(c, 1) == kCAClockProperty_Name) {
        CFStringRef name = NULL;
        UInt32 size = sizeof(name);
        s = gr32(A(c, 2)) < 4 ? kCAClock_InvalidPropertySizeError : CAClockGetProperty(clock, A(c, 1), &size, &name);
        if (!s) {
            gw32(A(c, 3), audio_guest_cf(name));
            gw32(A(c, 2), 4);
        }
    } else {
        s = CAClockGetProperty(clock, A(c, 1), AP(c, 2), AP(c, 3));
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_CAClockSetProperty)
{
    CAClockRef clock = clock_of(A(c, 0));
    uint32_t size = A(c, 2), data = A(c, 3);
    if (!clock || !data) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    OSStatus s;
    if (A(c, 1) == kCAClockProperty_MeterTrack) {
        CAMeterTrackEntry entries[METER_ENTRIES];
        uint32_t n = size / G_METER_ENTRY;
        if (n > METER_ENTRIES || size % G_METER_ENTRY) {
            R32(c, (uint32_t)kCAClock_InvalidPropertySizeError);
            return;
        }
        memset(entries, 0, sizeof(entries));
        for (uint32_t k = 0; k < n; ++k) memcpy(&entries[k], g2h(data + k * G_METER_ENTRY), G_METER_ENTRY);
        s = CAClockSetProperty(clock, A(c, 1), n * sizeof(entries[0]), entries);
    } else if (A(c, 1) == kCAClockProperty_Name) {
        CFStringRef name = size < 4 ? NULL : audio_host_cf(gr32(data));
        s = size < 4 ? kCAClock_InvalidPropertySizeError : CAClockSetProperty(clock, A(c, 1), sizeof(name), &name);
    } else if (A(c, 1) == kCAClockProperty_TimebaseSource && size == 4 && s32_au_unit_host(gr32(data))) {
        AudioUnit unit = s32_au_unit_host(gr32(data));
        s = CAClockSetProperty(clock, A(c, 1), sizeof(unit), &unit);
    } else {
        s = CAClockSetProperty(clock, A(c, 1), size, AP(c, 3));
    }
    R32(c, (uint32_t)s);
}

static void *al_extension(const char *name)
{
    static void *(*lookup)(const ALchar *);
    if (!lookup) lookup = (void *(*)(const ALchar *))alGetProcAddress;
    return lookup(name);
}

#define AL_EXT(var, type, name)                                                                                        \
    static type var;                                                                                                   \
    if (!var) var = (type)al_extension(name);                                                                          \
    if (!var) return

BRIDGE(b_alBufferDataStatic)
{
    AL_EXT(fn, alBufferDataStaticProcPtr, "alBufferDataStatic");
    if (A(c, 3) && !gmem_is_mapped(A(c, 2), A(c, 3))) return;
    fn((ALint)A(c, 0), (ALenum)A(c, 1), AP(c, 2), (ALsizei)A(c, 3), (ALsizei)A(c, 4));
}

BRIDGE(b_alcMacOSXRenderingQuality)
{
    AL_EXT(fn, alcMacOSXRenderingQualityProcPtr, "alcMacOSXRenderingQuality");
    fn((ALint)A(c, 0));
}

BRIDGE(b_alMacOSXRenderChannelCount)
{
    AL_EXT(fn, alMacOSXRenderChannelCountProcPtr, "alMacOSXRenderChannelCount");
    fn((ALint)A(c, 0));
}

BRIDGE(b_alcMacOSXMixerMaxiumumBusses)
{
    AL_EXT(fn, alcMacOSXMixerMaxiumumBussesProcPtr, "alcMacOSXMixerMaxiumumBusses");
    fn((ALint)A(c, 0));
}

BRIDGE(b_alcMacOSXMixerOutputRate)
{
    AL_EXT(fn, alcMacOSXMixerOutputRateProcPtr, "alcMacOSXMixerOutputRate");
    fn(AD(c, 0));
}

BRIDGE(b_alcMacOSXGetRenderingQuality)
{
    AL_EXT(fn, alcMacOSXGetRenderingQualityProcPtr, "alcMacOSXGetRenderingQuality");
    R32(c, (uint32_t)fn());
}

BRIDGE(b_alMacOSXGetRenderChannelCount)
{
    AL_EXT(fn, alMacOSXGetRenderChannelCountProcPtr, "alMacOSXGetRenderChannelCount");
    R32(c, (uint32_t)fn());
}

BRIDGE(b_alcMacOSXGetMixerMaxiumumBusses)
{
    AL_EXT(fn, alcMacOSXGetMixerMaxiumumBussesProcPtr, "alcMacOSXGetMixerMaxiumumBusses");
    R32(c, (uint32_t)fn());
}

BRIDGE(b_alcMacOSXGetMixerOutputRate)
{
    AL_EXT(fn, alcMacOSXGetMixerOutputRateProcPtr, "alcMacOSXGetMixerOutputRate");
    RD(c, fn());
}

BRIDGE(b_alSourceRenderingQuality)
{
    AL_EXT(fn, alSourceRenderingQualityProcPtr, "alSourceRenderingQuality");
    fn((ALuint)A(c, 0), (ALint)A(c, 1));
}

BRIDGE(b_alSourceGetRenderingQuality)
{
    AL_EXT(fn, alSourceGetRenderingQualityProcPtr, "alSourceGetRenderingQuality");
    R32(c, (uint32_t)fn((ALuint)A(c, 0)));
}

struct al_notification {
    ALuint source, id;
    uint32_t proc, user;
    struct al_notification *next;
};

static pthread_mutex_t al_lock = PTHREAD_MUTEX_INITIALIZER;
static struct al_notification *al_notifications;

static ALvoid al_notify(ALuint source, ALuint id, ALvoid *user)
{
    struct al_notification *n = user;
    uint32_t args[3] = {source, id, n->user};
    audio_guest_call(n->proc, args, 3);
}

BRIDGE(b_alSourceAddNotification)
{
    static alSourceAddNotificationProcPtr fn;
    if (!fn) fn = (alSourceAddNotificationProcPtr)al_extension("alSourceAddNotification");
    if (!fn || !A(c, 2)) {
        R32(c, AL_INVALID_OPERATION);
        return;
    }
    pthread_mutex_lock(&al_lock);
    struct al_notification *n = al_notifications;
    while (n && !(n->source == A(c, 0) && n->id == A(c, 1) && n->proc == A(c, 2) && n->user == A(c, 3))) n = n->next;
    if (!n && (n = calloc(1, sizeof(*n)))) {
        *n = (struct al_notification){A(c, 0), A(c, 1), A(c, 2), A(c, 3), al_notifications};
        al_notifications = n;
    }
    pthread_mutex_unlock(&al_lock);
    R32(c, n ? (uint32_t)fn(A(c, 0), A(c, 1), al_notify, n) : (uint32_t)AL_OUT_OF_MEMORY);
}

BRIDGE(b_alSourceRemoveNotification)
{
    static alSourceRemoveNotificationProcPtr fn;
    if (!fn) fn = (alSourceRemoveNotificationProcPtr)al_extension("alSourceRemoveNotification");
    if (!fn) return;
    pthread_mutex_lock(&al_lock);
    struct al_notification *n = al_notifications;
    while (n && !(n->source == A(c, 0) && n->id == A(c, 1) && n->proc == A(c, 2) && n->user == A(c, 3))) n = n->next;
    pthread_mutex_unlock(&al_lock);
    if (n) fn(A(c, 0), A(c, 1), al_notify, n);
}

static void asa(struct gcall *c, const char *name, int source, int get)
{
    static void *fns[4];
    int slot = source * 2 + get;
    if (!fns[slot]) fns[slot] = al_extension(name);
    if (!fns[slot]) {
        R32(c, AL_INVALID_OPERATION);
        return;
    }
    unsigned data = source ? 2 : 1;
    if (get) {
        ALuint size = A(c, data + 1) ? gr32(A(c, data + 1)) : 0;
        ALenum r = source ? ((alcASAGetSourceProcPtr)fns[slot])(A(c, 0), A(c, 1), AP(c, 2), &size)
                          : ((alcASAGetListenerProcPtr)fns[slot])(A(c, 0), AP(c, 1), &size);
        if (A(c, data + 1)) gw32(A(c, data + 1), size);
        R32(c, (uint32_t)r);
    } else {
        R32(c, (uint32_t)(source ? ((alcASASetSourceProcPtr)fns[slot])(A(c, 0), A(c, 1), AP(c, 2), A(c, 3))
                                 : ((alcASASetListenerProcPtr)fns[slot])(A(c, 0), AP(c, 1), A(c, 2))));
    }
}

BRIDGE(b_alcASAGetSource) { asa(c, "alcASAGetSource", 1, 1); }
BRIDGE(b_alcASASetSource) { asa(c, "alcASASetSource", 1, 0); }
BRIDGE(b_alcASAGetListener) { asa(c, "alcASAGetListener", 0, 1); }
BRIDGE(b_alcASASetListener) { asa(c, "alcASASetListener", 0, 0); }

static uint32_t proc_address(const char *name, int context)
{
    if (!name || !(context ? alcGetProcAddress(NULL, name) : al_extension(name))) return 0;
    char symbol[256];
    snprintf(symbol, sizeof(symbol), "_%s", name);
    uint32_t address = bridge_lookup(symbol);
    if (!address) s32_warn("openal: %s is not bridged; the guest gets NULL", name);
    return address;
}

BRIDGE(b_alGetProcAddress) { R32(c, proc_address(AS(c, 0), 0)); }
BRIDGE(b_alcGetProcAddress) { R32(c, proc_address(AS(c, 1), 1)); }

static const struct bridge_def defs[] = {
    BFN("_CAShow", b_CAShow),
    BFN("_CAShowFile", b_CAShowFile),
    BFN("_AudioServicesGetPropertyInfo", b_AudioServicesGetPropertyInfo),
    BFN("_AudioServicesGetProperty", b_AudioServicesGetProperty),
    BFN("_AudioServicesSetProperty", b_AudioServicesSetProperty),
    BFN("_CAClockAddListener", b_CAClockAddListener),
    BFN("_CAClockGetCurrentTime", b_CAClockGetCurrentTime),
    BFN("_CAClockGetStartTime", b_CAClockGetStartTime),
    BFN("_CAClockTranslateTime", b_CAClockTranslateTime),
    BFN("_CAClockSetCurrentTime", b_CAClockSetCurrentTime),
    BFN("_CAClockGetCurrentTempo", b_CAClockGetCurrentTempo),
    BFN("_CAClockSetCurrentTempo", b_CAClockSetCurrentTempo),
    BFN("_CAClockGetPropertyInfo", b_CAClockGetPropertyInfo),
    BFN("_CAClockGetProperty", b_CAClockGetProperty),
    BFN("_CAClockSetProperty", b_CAClockSetProperty),
    BFN("_CAClockRemoveListener", b_CAClockRemoveListener),
    BFN("_CAClockBeatsToBarBeatTime", b_CAClockBeatsToBarBeatTime),
    BFN("_CAClockBarBeatTimeToBeats", b_CAClockBarBeatTimeToBeats),
    BFN("_alBufferDataStatic", b_alBufferDataStatic),
    BFN("_alcMacOSXRenderingQuality", b_alcMacOSXRenderingQuality),
    BFN("_alMacOSXRenderChannelCount", b_alMacOSXRenderChannelCount),
    BFN("_alcMacOSXMixerMaxiumumBusses", b_alcMacOSXMixerMaxiumumBusses),
    BFN("_alcMacOSXMixerOutputRate", b_alcMacOSXMixerOutputRate),
    BFN("_alcMacOSXGetRenderingQuality", b_alcMacOSXGetRenderingQuality),
    BFN("_alMacOSXGetRenderChannelCount", b_alMacOSXGetRenderChannelCount),
    BFN("_alcMacOSXGetMixerMaxiumumBusses", b_alcMacOSXGetMixerMaxiumumBusses),
    BFN("_alcMacOSXGetMixerOutputRate", b_alcMacOSXGetMixerOutputRate),
    BFN("_alSourceRenderingQuality", b_alSourceRenderingQuality),
    BFN("_alSourceGetRenderingQuality", b_alSourceGetRenderingQuality),
    BFN("_alSourceAddNotification", b_alSourceAddNotification),
    BFN("_alSourceRemoveNotification", b_alSourceRemoveNotification),
    BFN("_alcASAGetSource", b_alcASAGetSource),
    BFN("_alcASASetSource", b_alcASASetSource),
    BFN("_alcASAGetListener", b_alcASAGetListener),
    BFN("_alcASASetListener", b_alcASASetListener),
    BFN("_alGetProcAddress", b_alGetProcAddress),
    BFN("_alcGetProcAddress", b_alcGetProcAddress),
};

void bridge_audio_misc_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
