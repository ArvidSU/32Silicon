#include "audio.h"
#include "handles.h"
#include "../log.h"

#include <AudioToolbox/AudioUnitUtilities.h>
#include <Block.h>
#include <dispatch/dispatch.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum { LISTENER_MAGIC = 0x61756c73, G_PARAMETER = 16, G_EVENT = 20 };

struct listener {
    uint32_t magic;
    AUParameterListenerRef host;
    uint32_t handle;
    int events;
    uint32_t proc, user;
    uint32_t block;
    int dead;
    struct listener *next;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct listener *listeners;

static struct listener *listener_of(uint32_t handle)
{
    struct listener *l = handle && handle_is(handle) ? handle_host(handle) : NULL;
    return l && l->magic == LISTENER_MAGIC ? l : NULL;
}

static AUParameterListenerRef host_listener(uint32_t handle, OSStatus *s)
{
    *s = noErr;
    if (!handle) return NULL;
    struct listener *l = listener_of(handle);
    if (!l) *s = kAudio_ParamError;
    return l ? l->host : NULL;
}

static uint32_t object_to_guest(void *object)
{
    uintptr_t v = (uintptr_t)object;
    return v <= 0xffffffffu ? (uint32_t)v : 0;
}

static void *object_to_host(uint32_t value)
{
    return (void *)(uintptr_t)value;
}

static int parameter_in(uint32_t guest, AudioUnitParameter *out)
{
    if (!guest) return 0;
    uint32_t unit = gr32(guest);
    out->mAudioUnit = unit ? s32_au_unit_host(unit) : NULL;
    out->mParameterID = gr32(guest + 4);
    out->mScope = gr32(guest + 8);
    out->mElement = gr32(guest + 12);
    return !unit || out->mAudioUnit;
}

static void parameter_out(const AudioUnitParameter *in, uint32_t guest)
{
    gw32(guest, in->mAudioUnit ? s32_au_handle_for_host(in->mAudioUnit) : 0);
    gw32(guest + 4, in->mParameterID);
    gw32(guest + 8, in->mScope);
    gw32(guest + 12, in->mElement);
}

static int event_in(uint32_t guest, AudioUnitEvent *out)
{
    if (!guest) return 0;
    memset(out, 0, sizeof(*out));
    out->mEventType = gr32(guest);
    if (out->mEventType == kAudioUnitEvent_PropertyChange) {
        uint32_t unit = gr32(guest + 4);
        out->mArgument.mProperty.mAudioUnit = unit ? s32_au_unit_host(unit) : NULL;
        out->mArgument.mProperty.mPropertyID = gr32(guest + 8);
        out->mArgument.mProperty.mScope = gr32(guest + 12);
        out->mArgument.mProperty.mElement = gr32(guest + 16);
        return !unit || out->mArgument.mProperty.mAudioUnit;
    }
    return parameter_in(guest + 4, &out->mArgument.mParameter);
}

static void event_out(const AudioUnitEvent *in, uint32_t guest)
{
    gw32(guest, in->mEventType);
    if (in->mEventType == kAudioUnitEvent_PropertyChange) {
        const AudioUnitProperty *p = &in->mArgument.mProperty;
        gw32(guest + 4, p->mAudioUnit ? s32_au_handle_for_host(p->mAudioUnit) : 0);
        gw32(guest + 8, p->mPropertyID);
        gw32(guest + 12, p->mScope);
        gw32(guest + 16, p->mElement);
    } else {
        parameter_out(&in->mArgument.mParameter, guest + 4);
    }
}

static uint32_t float_bits(Float32 v)
{
    uint32_t bits;
    memcpy(&bits, &v, 4);
    return bits;
}

static void attach(void)
{
    if (!gthread_current()) gthread_attach_sized(512 * 1024);
}

static void deliver_parameter(struct listener *l, void *object, const AudioUnitParameter *parameter, Float32 value)
{
    if (l->dead) return;
    attach();
    uint32_t cell = gmalloc(G_PARAMETER);
    if (!cell) return;
    parameter_out(parameter, cell);
    if (l->block) {
        uint32_t args[4] = {l->block, object_to_guest(object), cell, float_bits(value)};
        audio_guest_call(gr32(l->block + 12), args, 4);
    } else {
        uint32_t args[4] = {l->user, object_to_guest(object), cell, float_bits(value)};
        audio_guest_call(l->proc, args, 4);
    }
    gfree(cell);
}

static void deliver_event(struct listener *l, void *object, const AudioUnitEvent *event, UInt64 time, Float32 value)
{
    if (l->dead) return;
    attach();
    uint32_t cell = gmalloc(G_EVENT);
    if (!cell) return;
    event_out(event, cell);
    if (l->block) {
        uint32_t args[6] = {l->block, object_to_guest(object), cell, (uint32_t)time, (uint32_t)(time >> 32),
                            float_bits(value)};
        audio_guest_call(gr32(l->block + 12), args, 6);
    } else {
        uint32_t args[6] = {l->user, object_to_guest(object), cell, (uint32_t)time, (uint32_t)(time >> 32),
                            float_bits(value)};
        audio_guest_call(l->proc, args, 6);
    }
    gfree(cell);
}

static void parameter_trampoline(void *refcon, void *object, const AudioUnitParameter *parameter, Float32 value)
{
    deliver_parameter(refcon, object, parameter, value);
}

static void event_trampoline(void *refcon, void *object, const AudioUnitEvent *event, UInt64 time, Float32 value)
{
    deliver_event(refcon, object, event, time, value);
}

static struct listener *new_listener(int events, uint32_t proc, uint32_t user, uint32_t block)
{
    struct listener *l = calloc(1, sizeof(*l));
    if (!l) return NULL;
    l->magic = LISTENER_MAGIC;
    l->events = events;
    l->proc = proc;
    l->user = user;
    l->block = block ? s32_block_copy(block) : 0;
    return l;
}

static void free_listener(struct listener *l)
{
    if (l->block) s32_block_release(l->block);
    l->magic = 0;
    free(l);
}

static void finish(struct gcall *c, struct listener *l, OSStatus s, uint32_t out)
{
    if (s) {
        free_listener(l);
        if (out) gw32(out, 0);
        R32(c, (uint32_t)s);
        return;
    }
    l->handle = handle_for_opaque(l);
    pthread_mutex_lock(&lock);
    l->next = listeners;
    listeners = l;
    pthread_mutex_unlock(&lock);
    if (out) gw32(out, l->handle);
    R32(c, 0);
}

BRIDGE(b_AUListenerCreate)
{
    struct listener *l = A(c, 0) && A(c, 5) ? new_listener(0, A(c, 0), A(c, 1), 0) : NULL;
    if (!l) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    OSStatus s = AUListenerCreate(parameter_trampoline, l, (CFRunLoopRef)audio_host_cf(A(c, 2)),
                                  (CFStringRef)audio_host_cf(A(c, 3)), AF(c, 4), &l->host);
    finish(c, l, s, A(c, 5));
}

BRIDGE(b_AUEventListenerCreate)
{
    struct listener *l = A(c, 0) && A(c, 6) ? new_listener(1, A(c, 0), A(c, 1), 0) : NULL;
    if (!l) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    OSStatus s = AUEventListenerCreate(event_trampoline, l, (CFRunLoopRef)audio_host_cf(A(c, 2)),
                                       (CFStringRef)audio_host_cf(A(c, 3)), AF(c, 4), AF(c, 5), &l->host);
    finish(c, l, s, A(c, 6));
}

BRIDGE(b_AUListenerCreateWithDispatchQueue)
{
    dispatch_queue_t queue = s32_dispatch_queue_host(A(c, 2));
    struct listener *l = A(c, 0) && A(c, 3) && queue ? new_listener(0, 0, 0, A(c, 3)) : NULL;
    if (!l) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    OSStatus s = AUListenerCreateWithDispatchQueue(&l->host, AF(c, 1), queue,
                                                   ^(void *object, const AudioUnitParameter *parameter, Float32 value) {
                                                       deliver_parameter(l, object, parameter, value);
                                                   });
    finish(c, l, s, A(c, 0));
}

BRIDGE(b_AUEventListenerCreateWithDispatchQueue)
{
    dispatch_queue_t queue = s32_dispatch_queue_host(A(c, 3));
    struct listener *l = A(c, 0) && A(c, 4) && queue ? new_listener(1, 0, 0, A(c, 4)) : NULL;
    if (!l) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    OSStatus s = AUEventListenerCreateWithDispatchQueue(
        &l->host, AF(c, 1), AF(c, 2), queue,
        ^(void *object, const AudioUnitEvent *event, UInt64 time, Float32 value) {
            deliver_event(l, object, event, time, value);
        });
    finish(c, l, s, A(c, 0));
}

BRIDGE(b_AUListenerDispose)
{
    struct listener *l = listener_of(A(c, 0));
    if (!l) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    OSStatus s = AUListenerDispose(l->host);
    pthread_mutex_lock(&lock);
    for (struct listener **p = &listeners; *p; p = &(*p)->next) {
        if (*p == l) {
            *p = l->next;
            break;
        }
    }
    pthread_mutex_unlock(&lock);
    handle_drop(l->handle);
    l->dead = 1;
    l->magic = 0;
    R32(c, (uint32_t)s);
}

static void parameter_call(struct gcall *c, int add)
{
    struct listener *l = listener_of(A(c, 0));
    AudioUnitParameter p;
    if (!l || !parameter_in(A(c, 2), &p)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    R32(c, (uint32_t)(add ? AUListenerAddParameter(l->host, object_to_host(A(c, 1)), &p)
                          : AUListenerRemoveParameter(l->host, object_to_host(A(c, 1)), &p)));
}

BRIDGE(b_AUListenerAddParameter) { parameter_call(c, 1); }
BRIDGE(b_AUListenerRemoveParameter) { parameter_call(c, 0); }

static void event_call(struct gcall *c, int add)
{
    struct listener *l = listener_of(A(c, 0));
    AudioUnitEvent e;
    if (!l || !event_in(A(c, 2), &e)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    R32(c, (uint32_t)(add ? AUEventListenerAddEventType(l->host, object_to_host(A(c, 1)), &e)
                          : AUEventListenerRemoveEventType(l->host, object_to_host(A(c, 1)), &e)));
}

BRIDGE(b_AUEventListenerAddEventType) { event_call(c, 1); }
BRIDGE(b_AUEventListenerRemoveEventType) { event_call(c, 0); }

BRIDGE(b_AUEventListenerNotify)
{
    OSStatus s;
    AUParameterListenerRef sender = host_listener(A(c, 0), &s);
    AudioUnitEvent e;
    if (!s && !event_in(A(c, 2), &e)) s = kAudio_ParamError;
    R32(c, s ? (uint32_t)s : (uint32_t)AUEventListenerNotify(sender, object_to_host(A(c, 1)), &e));
}

BRIDGE(b_AUParameterSet)
{
    OSStatus s;
    AUParameterListenerRef sender = host_listener(A(c, 0), &s);
    AudioUnitParameter p;
    if (!s && !parameter_in(A(c, 2), &p)) s = kAudio_ParamError;
    R32(c, s ? (uint32_t)s : (uint32_t)AUParameterSet(sender, object_to_host(A(c, 1)), &p, AF(c, 3), A(c, 4)));
}

BRIDGE(b_AUParameterListenerNotify)
{
    OSStatus s;
    AUParameterListenerRef sender = host_listener(A(c, 0), &s);
    AudioUnitParameter p;
    if (!s && !parameter_in(A(c, 2), &p)) s = kAudio_ParamError;
    R32(c, s ? (uint32_t)s : (uint32_t)AUParameterListenerNotify(sender, object_to_host(A(c, 1)), &p));
}

BRIDGE(b_AUParameterValueFromLinear)
{
    AudioUnitParameter p;
    RD(c, parameter_in(A(c, 1), &p) ? AUParameterValueFromLinear(AF(c, 0), &p) : 0.0);
}

BRIDGE(b_AUParameterValueToLinear)
{
    AudioUnitParameter p;
    RD(c, parameter_in(A(c, 1), &p) ? AUParameterValueToLinear(AF(c, 0), &p) : 0.0);
}

BRIDGE(b_AUParameterFormatValue)
{
    AudioUnitParameter p;
    uint32_t buffer = A(c, 3);
    if (!buffer || !gmem_is_mapped(buffer, 32) || !parameter_in(A(c, 2), &p)) {
        R32(c, buffer);
        return;
    }
    AUParameterFormatValue(AD(c, 0), &p, g2h(buffer), A(c, 4));
    R32(c, buffer);
}

static const struct bridge_def defs[] = {
    BFN("_AUListenerCreate", b_AUListenerCreate),
    BFN("_AUEventListenerCreate", b_AUEventListenerCreate),
    BFN("_AUListenerCreateWithDispatchQueue", b_AUListenerCreateWithDispatchQueue),
    BFN("_AUEventListenerCreateWithDispatchQueue", b_AUEventListenerCreateWithDispatchQueue),
    BFN("_AUListenerDispose", b_AUListenerDispose),
    BFN("_AUListenerAddParameter", b_AUListenerAddParameter),
    BFN("_AUListenerRemoveParameter", b_AUListenerRemoveParameter),
    BFN("_AUEventListenerAddEventType", b_AUEventListenerAddEventType),
    BFN("_AUEventListenerRemoveEventType", b_AUEventListenerRemoveEventType),
    BFN("_AUEventListenerNotify", b_AUEventListenerNotify),
    BFN("_AUParameterSet", b_AUParameterSet),
    BFN("_AUParameterListenerNotify", b_AUParameterListenerNotify),
    BFN("_AUParameterValueFromLinear", b_AUParameterValueFromLinear),
    BFN("_AUParameterValueToLinear", b_AUParameterValueToLinear),
    BFN("_AUParameterFormatValue", b_AUParameterFormatValue),
};

void bridge_au_listener_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
