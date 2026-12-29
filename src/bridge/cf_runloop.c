#include "cf.h"
#include "window.h"
#include "../log.h"

#include <pthread.h>
#include <stdlib.h>

#define ALLOC(i) cf_allocator_in(A(c, i))

static void *obj(struct gcall *c, unsigned i)
{
    const void *o = CFA(c, i);
    if (!o && A(c, i)) s32_warn("%s: argument %u (0x%08x) is not a CoreFoundation object", bridge_current_name(c), i, A(c, i));
    return (void *)(uintptr_t)o;
}

enum { CX_VERSION, CX_INFO, CX_RETAIN, CX_RELEASE, CX_DESCRIBE, CX_EQUAL, CX_HASH, CX_SCHEDULE, CX_CANCEL, CX_PERFORM };

struct record {
    uint32_t callout;
    uint32_t context[10];
    int references;
    int retained;
};

static struct record *record_new(uint32_t callout, uint32_t context, unsigned words)
{
    struct record *r = calloc(1, sizeof(*r));
    if (!r) s32_fatal("out of memory in the CoreFoundation bridge");
    r->callout = callout;
    if (context)
        for (unsigned k = 0; k < words; ++k) r->context[k] = gr32(context + 4 * k);
    return r;
}

static const void *record_retain(const void *info)
{
    struct record *r = (struct record *)info;
    __atomic_add_fetch(&r->references, 1, __ATOMIC_ACQ_REL);
    if (r->context[CX_RETAIN]) {
        const uint32_t args[] = {r->context[CX_INFO]};
        uint32_t v = (uint32_t)cpu_call(r->context[CX_RETAIN], args, 1);
        if (!r->retained) r->context[CX_INFO] = v;
    }
    r->retained = 1;
    return info;
}

static void record_release(const void *info)
{
    struct record *r = (struct record *)info;
    if (r->context[CX_RELEASE]) {
        const uint32_t args[] = {r->context[CX_INFO]};
        cpu_call(r->context[CX_RELEASE], args, 1);
    }
    if (__atomic_sub_fetch(&r->references, 1, __ATOMIC_ACQ_REL) <= 0) free(r);
}

static void record_discard(struct record *r, const void *created)
{
    if (!created && !__atomic_load_n(&r->references, __ATOMIC_ACQUIRE)) free(r);
}

static CFStringRef record_describe(const void *info)
{
    const struct record *r = info;
    const uint32_t args[] = {r->context[CX_INFO]};
    return s32_cf_from_guest((uint32_t)cpu_call(r->context[CX_DESCRIBE], args, 1));
}

static void write_context(uint32_t out, const struct record *r, unsigned words)
{
    if (!out) return;
    for (unsigned k = 0; k < words; ++k) gw32(out + 4 * k, r ? r->context[k] : 0);
    if (r) gw32(out, r->context[CX_VERSION]);
}

static void timer_callout(CFRunLoopTimerRef timer, void *info)
{
    struct record *r = info;
    const uint32_t args[] = {s32_cf_to_guest(timer), r->context[CX_INFO]};
    cpu_call(r->callout, args, 2);
}

static void observer_callout(CFRunLoopObserverRef observer, CFRunLoopActivity activity, void *info)
{
    struct record *r = info;
    const uint32_t args[] = {s32_cf_to_guest(observer), (uint32_t)activity, r->context[CX_INFO]};
    cpu_call(r->callout, args, 3);
}

static Boolean source_equal(const void *a, const void *b)
{
    const struct record *x = a, *y = b;
    static const int callbacks[] = {CX_HASH, CX_SCHEDULE, CX_CANCEL, CX_PERFORM};
    for (unsigned k = 0; k < sizeof(callbacks) / sizeof(callbacks[0]); ++k)
        if (x->context[callbacks[k]] != y->context[callbacks[k]]) return false;
    if (!x->context[CX_EQUAL]) return x->context[CX_INFO] == y->context[CX_INFO];
    const uint32_t args[] = {x->context[CX_INFO], y->context[CX_INFO]};
    return (cpu_call(x->context[CX_EQUAL], args, 2) & 0xff) != 0;
}

static CFHashCode source_hash(const void *info)
{
    const struct record *r = info;
    if (!r->context[CX_HASH]) return r->context[CX_INFO];
    const uint32_t args[] = {r->context[CX_INFO]};
    return (uint32_t)cpu_call(r->context[CX_HASH], args, 1);
}

static void source_schedule(void *info, CFRunLoopRef rl, CFStringRef mode)
{
    struct record *r = info;
    if (!r->context[CX_SCHEDULE]) return;
    const uint32_t args[] = {r->context[CX_INFO], s32_cf_to_guest(rl), s32_cf_to_guest(mode)};
    cpu_call(r->context[CX_SCHEDULE], args, 3);
}

static void source_cancel(void *info, CFRunLoopRef rl, CFStringRef mode)
{
    struct record *r = info;
    if (!r->context[CX_CANCEL]) return;
    const uint32_t args[] = {r->context[CX_INFO], s32_cf_to_guest(rl), s32_cf_to_guest(mode)};
    cpu_call(r->context[CX_CANCEL], args, 3);
}

static void source_perform(void *info)
{
    struct record *r = info;
    if (!r->context[CX_PERFORM]) return;
    const uint32_t args[] = {r->context[CX_INFO]};
    cpu_call(r->context[CX_PERFORM], args, 1);
}

BRIDGE(b_CFRunLoopGetTypeID) { R32(c, (uint32_t)CFRunLoopGetTypeID()); }
BRIDGE(b_CFRunLoopGetCurrent) { RCF(c, CFRunLoopGetCurrent()); }
BRIDGE(b_CFRunLoopGetMain) { RCF(c, CFRunLoopGetMain()); }

int carbon_main_loop_enter(int for_event);
void carbon_main_loop_leave(int outer);
void carbon_main_loop_stop(void);

static int32_t run_loop(CFStringRef mode, double seconds, Boolean one_source)
{
    int main = pthread_main_np(), outer = main ? carbon_main_loop_enter(0) : 0, result = 0;
    if (mode) result = CFRunLoopRunInMode(mode, seconds, one_source);
    else CFRunLoopRun();
    if (main) carbon_main_loop_leave(outer);
    return result;
}

BRIDGE(b_CFRunLoopRun) { (void)c; run_loop(NULL, 0, false); }

BRIDGE(b_CFRunLoopRunInMode)
{
    CFStringRef mode = obj(c, 0);
    R32(c, (uint32_t)run_loop(mode ? mode : kCFRunLoopDefaultMode, AD(c, 1), (Boolean)A(c, 3)));
}

#define LOOP(i) ((CFRunLoopRef)obj(c, i))

BRIDGE(b_CFRunLoopStop)
{
    CFRunLoopRef rl = LOOP(0);
    if (!rl) return;
    if (rl == CFRunLoopGetMain()) carbon_main_loop_stop();
    CFRunLoopStop(rl);
}

BRIDGE(b_CFRunLoopWakeUp)
{
    CFRunLoopRef rl = LOOP(0);
    if (rl) CFRunLoopWakeUp(rl);
}

BRIDGE(b_CFRunLoopIsWaiting)
{
    CFRunLoopRef rl = LOOP(0);
    RBOOL(c, rl && CFRunLoopIsWaiting(rl));
}

BRIDGE(b_CFRunLoopCopyCurrentMode)
{
    CFRunLoopRef rl = LOOP(0);
    RGIVE(c, rl ? CFRunLoopCopyCurrentMode(rl) : NULL);
}

BRIDGE(b_CFRunLoopCopyAllModes)
{
    CFRunLoopRef rl = LOOP(0);
    RGIVE(c, rl ? CFRunLoopCopyAllModes(rl) : NULL);
}

BRIDGE(b_CFRunLoopAddCommonMode)
{
    CFRunLoopRef rl = LOOP(0);
    CFStringRef mode = obj(c, 1);
    if (rl && mode) CFRunLoopAddCommonMode(rl, mode);
}

BRIDGE(b_CFRunLoopGetNextTimerFireDate)
{
    CFRunLoopRef rl = LOOP(0);
    CFStringRef mode = obj(c, 1);
    RD(c, rl && mode ? CFRunLoopGetNextTimerFireDate(rl, mode) : 0.0);
}

#define ADD_REMOVE(name, type) \
    BRIDGE(b_##name) \
    { \
        CFRunLoopRef rl = LOOP(0); \
        type item = (type)obj(c, 1); \
        CFStringRef mode = obj(c, 2); \
        if (rl && item && mode) name(rl, item, mode); \
    }

#define CONTAINS(name, type) \
    BRIDGE(b_##name) \
    { \
        CFRunLoopRef rl = LOOP(0); \
        type item = (type)obj(c, 1); \
        CFStringRef mode = obj(c, 2); \
        RBOOL(c, rl && item && mode && name(rl, item, mode)); \
    }

ADD_REMOVE(CFRunLoopAddSource, CFRunLoopSourceRef)
ADD_REMOVE(CFRunLoopRemoveSource, CFRunLoopSourceRef)
ADD_REMOVE(CFRunLoopAddTimer, CFRunLoopTimerRef)
ADD_REMOVE(CFRunLoopRemoveTimer, CFRunLoopTimerRef)
ADD_REMOVE(CFRunLoopAddObserver, CFRunLoopObserverRef)
ADD_REMOVE(CFRunLoopRemoveObserver, CFRunLoopObserverRef)
CONTAINS(CFRunLoopContainsSource, CFRunLoopSourceRef)
CONTAINS(CFRunLoopContainsTimer, CFRunLoopTimerRef)
CONTAINS(CFRunLoopContainsObserver, CFRunLoopObserverRef)

BRIDGE(b_CFRunLoopTimerGetTypeID) { R32(c, (uint32_t)CFRunLoopTimerGetTypeID()); }

BRIDGE(b_CFRunLoopTimerCreate)
{
    if (!A(c, 7)) {
        R32(c, 0);
        return;
    }
    struct record *r = record_new(A(c, 7), A(c, 8), 5);
    CFRunLoopTimerContext context = {0, r, record_retain, record_release, r->context[CX_DESCRIBE] ? record_describe : NULL};
    CFRunLoopTimerRef t = CFRunLoopTimerCreate(ALLOC(0), AD(c, 1), AD(c, 3), A(c, 5), (int32_t)A(c, 6), timer_callout, &context);
    record_discard(r, t);
    RCF(c, t);
}

#define TIMER(i) ((CFRunLoopTimerRef)obj(c, i))

static struct record *timer_record(CFRunLoopTimerRef t)
{
    CFRunLoopTimerContext context = {0};
    CFRunLoopTimerGetContext(t, &context);
    return context.release == record_release ? context.info : NULL;
}

BRIDGE(b_CFRunLoopTimerGetContext)
{
    CFRunLoopTimerRef t = TIMER(0);
    write_context(A(c, 1), t ? timer_record(t) : NULL, 5);
}

BRIDGE(b_CFRunLoopTimerGetNextFireDate)
{
    CFRunLoopTimerRef t = TIMER(0);
    RD(c, t ? CFRunLoopTimerGetNextFireDate(t) : 0.0);
}

BRIDGE(b_CFRunLoopTimerSetNextFireDate)
{
    CFRunLoopTimerRef t = TIMER(0);
    if (t) CFRunLoopTimerSetNextFireDate(t, AD(c, 1));
}

BRIDGE(b_CFRunLoopTimerGetInterval)
{
    CFRunLoopTimerRef t = TIMER(0);
    RD(c, t ? CFRunLoopTimerGetInterval(t) : 0.0);
}

BRIDGE(b_CFRunLoopTimerDoesRepeat)
{
    CFRunLoopTimerRef t = TIMER(0);
    RBOOL(c, t && CFRunLoopTimerDoesRepeat(t));
}

BRIDGE(b_CFRunLoopTimerGetOrder)
{
    CFRunLoopTimerRef t = TIMER(0);
    R32(c, t ? cf_clamp_index(CFRunLoopTimerGetOrder(t)) : 0);
}

BRIDGE(b_CFRunLoopTimerInvalidate)
{
    CFRunLoopTimerRef t = TIMER(0);
    if (t) CFRunLoopTimerInvalidate(t);
}

BRIDGE(b_CFRunLoopTimerIsValid)
{
    CFRunLoopTimerRef t = TIMER(0);
    RBOOL(c, t && CFRunLoopTimerIsValid(t));
}

BRIDGE(b_CFRunLoopObserverGetTypeID) { R32(c, (uint32_t)CFRunLoopObserverGetTypeID()); }

BRIDGE(b_CFRunLoopObserverCreate)
{
    if (!A(c, 4)) {
        R32(c, 0);
        return;
    }
    struct record *r = record_new(A(c, 4), A(c, 5), 5);
    CFRunLoopObserverContext context = {0, r, record_retain, record_release, r->context[CX_DESCRIBE] ? record_describe : NULL};
    CFRunLoopObserverRef o = CFRunLoopObserverCreate(ALLOC(0), A(c, 1), (Boolean)A(c, 2), (int32_t)A(c, 3), observer_callout,
                                                     &context);
    record_discard(r, o);
    RCF(c, o);
}

#define OBSERVER(i) ((CFRunLoopObserverRef)obj(c, i))

BRIDGE(b_CFRunLoopObserverGetContext)
{
    CFRunLoopObserverRef o = OBSERVER(0);
    struct record *r = NULL;
    if (o) {
        CFRunLoopObserverContext context = {0};
        CFRunLoopObserverGetContext(o, &context);
        if (context.release == record_release) r = context.info;
    }
    write_context(A(c, 1), r, 5);
}

BRIDGE(b_CFRunLoopObserverGetActivities)
{
    CFRunLoopObserverRef o = OBSERVER(0);
    R32(c, o ? (uint32_t)CFRunLoopObserverGetActivities(o) : 0);
}

BRIDGE(b_CFRunLoopObserverDoesRepeat)
{
    CFRunLoopObserverRef o = OBSERVER(0);
    RBOOL(c, o && CFRunLoopObserverDoesRepeat(o));
}

BRIDGE(b_CFRunLoopObserverGetOrder)
{
    CFRunLoopObserverRef o = OBSERVER(0);
    R32(c, o ? cf_clamp_index(CFRunLoopObserverGetOrder(o)) : 0);
}

BRIDGE(b_CFRunLoopObserverInvalidate)
{
    CFRunLoopObserverRef o = OBSERVER(0);
    if (o) CFRunLoopObserverInvalidate(o);
}

BRIDGE(b_CFRunLoopObserverIsValid)
{
    CFRunLoopObserverRef o = OBSERVER(0);
    RBOOL(c, o && CFRunLoopObserverIsValid(o));
}

BRIDGE(b_CFRunLoopSourceGetTypeID) { R32(c, (uint32_t)CFRunLoopSourceGetTypeID()); }

BRIDGE(b_CFRunLoopSourceCreate)
{
    uint32_t context = A(c, 2);
    if (!context) {
        R32(c, 0);
        return;
    }
    if (gr32(context) != 0) {
        s32_warn("CFRunLoopSourceCreate: version %u (Mach port) sources are not supported", gr32(context));
        R32(c, 0);
        return;
    }
    struct record *r = record_new(0, context, 10);
    CFRunLoopSourceContext host = {0, r, record_retain, record_release, r->context[CX_DESCRIBE] ? record_describe : NULL,
                                   source_equal, source_hash, source_schedule, source_cancel, source_perform};
    CFRunLoopSourceRef s = CFRunLoopSourceCreate(ALLOC(0), (int32_t)A(c, 1), &host);
    record_discard(r, s);
    RCF(c, s);
}

#define SOURCE(i) ((CFRunLoopSourceRef)obj(c, i))

BRIDGE(b_CFRunLoopSourceGetContext)
{
    CFRunLoopSourceRef s = SOURCE(0);
    struct record *r = NULL;
    if (s) {
        CFRunLoopSourceContext context = {0};
        CFRunLoopSourceGetContext(s, &context);
        if (context.release == record_release) r = context.info;
    }
    write_context(A(c, 1), r, 10);
}

BRIDGE(b_CFRunLoopSourceSignal)
{
    CFRunLoopSourceRef s = SOURCE(0);
    if (s) CFRunLoopSourceSignal(s);
}

BRIDGE(b_CFRunLoopSourceInvalidate)
{
    CFRunLoopSourceRef s = SOURCE(0);
    if (s) CFRunLoopSourceInvalidate(s);
}

BRIDGE(b_CFRunLoopSourceIsValid)
{
    CFRunLoopSourceRef s = SOURCE(0);
    RBOOL(c, s && CFRunLoopSourceIsValid(s));
}

BRIDGE(b_CFRunLoopSourceGetOrder)
{
    CFRunLoopSourceRef s = SOURCE(0);
    R32(c, s ? cf_clamp_index(CFRunLoopSourceGetOrder(s)) : 0);
}

struct observation {
    uint32_t observer;
    uint32_t callback;
    CFNotificationCenterRef center;
    CFStringRef name;
    const void *object;
    struct observation *next;
};

static pthread_mutex_t observation_lock = PTHREAD_MUTEX_INITIALIZER;
static struct observation *observations;

static const void *notification_object_in(uint32_t w)
{
    const void *o = s32_cf_from_guest(w);
    return o ? o : (const void *)(uintptr_t)w;
}

static uint32_t notification_object_out(const void *o)
{
    if (!o) return 0;
    uint32_t constant = cf_constant_for_host(o);
    if (constant) return constant;
    uint32_t h = handle_existing(o);
    if (h) return h;
    if ((uintptr_t)o <= UINT32_MAX) return (uint32_t)(uintptr_t)o;
    return s32_cf_to_guest(o);
}

static void notification_callback(CFNotificationCenterRef center, void *observer, CFNotificationName name,
                                  const void *object, CFDictionaryRef user_info)
{
    struct observation *r = observer;
    const uint32_t args[] = {s32_cf_to_guest(center), r->observer, s32_cf_to_guest(name), notification_object_out(object),
                             s32_cf_to_guest(user_info)};
    cpu_call(r->callback, args, 5);
}

static CFNotificationCenterRef local_center(void)
{
    return CFNotificationCenterGetLocalCenter();
}

BRIDGE(b_CFNotificationCenterGetTypeID) { R32(c, (uint32_t)CFNotificationCenterGetTypeID()); }
BRIDGE(b_CFNotificationCenterGetLocalCenter) { RCF(c, local_center()); }
BRIDGE(b_CFNotificationCenterGetDarwinNotifyCenter) { RCF(c, CFNotificationCenterGetDarwinNotifyCenter()); }

BRIDGE(b_CFNotificationCenterGetDistributedCenter)
{
    RCF(c, s32_headless() ? local_center() : CFNotificationCenterGetDistributedCenter());
}

BRIDGE(b_CFNotificationCenterAddObserver)
{
    CFNotificationCenterRef center = obj(c, 0);
    if (!center || !A(c, 2)) return;
    struct observation *r = calloc(1, sizeof(*r));
    if (!r) return;
    r->observer = A(c, 1);
    r->callback = A(c, 2);
    r->center = center;
    CFStringRef name = obj(c, 3);
    r->name = name ? CFRetain(name) : NULL;
    r->object = A(c, 4) ? notification_object_in(A(c, 4)) : NULL;
    pthread_mutex_lock(&observation_lock);
    r->next = observations;
    observations = r;
    pthread_mutex_unlock(&observation_lock);
    CFNotificationCenterAddObserver(center, r, notification_callback, name, r->object,
                                    (CFNotificationSuspensionBehavior)A(c, 5));
}

static void remove_observations(CFNotificationCenterRef center, uint32_t observer, CFStringRef name, const void *object, int every)
{
    struct observation *found = NULL;
    pthread_mutex_lock(&observation_lock);
    for (struct observation **link = &observations; *link;) {
        struct observation *r = *link;
        int match = r->center == center && r->observer == observer &&
                    (every || ((!name || (r->name && CFEqual(r->name, name))) && (!object || r->object == object)));
        if (match) {
            *link = r->next;
            r->next = found;
            found = r;
        } else {
            link = &r->next;
        }
    }
    pthread_mutex_unlock(&observation_lock);
    while (found) {
        struct observation *next = found->next;
        CFNotificationCenterRemoveEveryObserver(center, found);
        if (found->name) CFRelease(found->name);
        free(found);
        found = next;
    }
}

BRIDGE(b_CFNotificationCenterRemoveObserver)
{
    CFNotificationCenterRef center = obj(c, 0);
    if (center) remove_observations(center, A(c, 1), obj(c, 2), A(c, 3) ? notification_object_in(A(c, 3)) : NULL, 0);
}

BRIDGE(b_CFNotificationCenterRemoveEveryObserver)
{
    CFNotificationCenterRef center = obj(c, 0);
    if (center) remove_observations(center, A(c, 1), NULL, NULL, 1);
}

BRIDGE(b_CFNotificationCenterPostNotification)
{
    CFNotificationCenterRef center = obj(c, 0);
    CFStringRef name = obj(c, 1);
    if (center && name)
        CFNotificationCenterPostNotification(center, name, A(c, 2) ? notification_object_in(A(c, 2)) : NULL, CFA(c, 3),
                                             (Boolean)A(c, 4));
}

BRIDGE(b_CFNotificationCenterPostNotificationWithOptions)
{
    CFNotificationCenterRef center = obj(c, 0);
    CFStringRef name = obj(c, 1);
    if (center && name)
        CFNotificationCenterPostNotificationWithOptions(center, name, A(c, 2) ? notification_object_in(A(c, 2)) : NULL,
                                                        CFA(c, 3), A(c, 4));
}

static void init_default_mode(uint32_t a)
{
    cf_make_immortal(kCFRunLoopDefaultMode);
    gw32(a, s32_cf_to_guest(kCFRunLoopDefaultMode));
}

static void init_common_modes(uint32_t a)
{
    cf_make_immortal(kCFRunLoopCommonModes);
    gw32(a, s32_cf_to_guest(kCFRunLoopCommonModes));
}

static const struct bridge_def defs[] = {
    BDATA("_kCFRunLoopDefaultMode", 4, init_default_mode),
    BDATA("_kCFRunLoopCommonModes", 4, init_common_modes),
    BFN("_CFRunLoopGetTypeID", b_CFRunLoopGetTypeID),
    BFN("_CFRunLoopGetCurrent", b_CFRunLoopGetCurrent),
    BFN("_CFRunLoopGetMain", b_CFRunLoopGetMain),
    BFN("_CFRunLoopRun", b_CFRunLoopRun),
    BFN("_CFRunLoopRunInMode", b_CFRunLoopRunInMode),
    BFN("_CFRunLoopStop", b_CFRunLoopStop),
    BFN("_CFRunLoopWakeUp", b_CFRunLoopWakeUp),
    BFN("_CFRunLoopIsWaiting", b_CFRunLoopIsWaiting),
    BFN("_CFRunLoopCopyCurrentMode", b_CFRunLoopCopyCurrentMode),
    BFN("_CFRunLoopCopyAllModes", b_CFRunLoopCopyAllModes),
    BFN("_CFRunLoopAddCommonMode", b_CFRunLoopAddCommonMode),
    BFN("_CFRunLoopGetNextTimerFireDate", b_CFRunLoopGetNextTimerFireDate),
    BFN("_CFRunLoopAddSource", b_CFRunLoopAddSource),
    BFN("_CFRunLoopRemoveSource", b_CFRunLoopRemoveSource),
    BFN("_CFRunLoopContainsSource", b_CFRunLoopContainsSource),
    BFN("_CFRunLoopAddTimer", b_CFRunLoopAddTimer),
    BFN("_CFRunLoopRemoveTimer", b_CFRunLoopRemoveTimer),
    BFN("_CFRunLoopContainsTimer", b_CFRunLoopContainsTimer),
    BFN("_CFRunLoopAddObserver", b_CFRunLoopAddObserver),
    BFN("_CFRunLoopRemoveObserver", b_CFRunLoopRemoveObserver),
    BFN("_CFRunLoopContainsObserver", b_CFRunLoopContainsObserver),
    BFN("_CFRunLoopTimerGetTypeID", b_CFRunLoopTimerGetTypeID),
    BFN("_CFRunLoopTimerCreate", b_CFRunLoopTimerCreate),
    BFN("_CFRunLoopTimerGetContext", b_CFRunLoopTimerGetContext),
    BFN("_CFRunLoopTimerGetNextFireDate", b_CFRunLoopTimerGetNextFireDate),
    BFN("_CFRunLoopTimerSetNextFireDate", b_CFRunLoopTimerSetNextFireDate),
    BFN("_CFRunLoopTimerGetInterval", b_CFRunLoopTimerGetInterval),
    BFN("_CFRunLoopTimerDoesRepeat", b_CFRunLoopTimerDoesRepeat),
    BFN("_CFRunLoopTimerGetOrder", b_CFRunLoopTimerGetOrder),
    BFN("_CFRunLoopTimerInvalidate", b_CFRunLoopTimerInvalidate),
    BFN("_CFRunLoopTimerIsValid", b_CFRunLoopTimerIsValid),
    BFN("_CFRunLoopObserverGetTypeID", b_CFRunLoopObserverGetTypeID),
    BFN("_CFRunLoopObserverCreate", b_CFRunLoopObserverCreate),
    BFN("_CFRunLoopObserverGetContext", b_CFRunLoopObserverGetContext),
    BFN("_CFRunLoopObserverGetActivities", b_CFRunLoopObserverGetActivities),
    BFN("_CFRunLoopObserverDoesRepeat", b_CFRunLoopObserverDoesRepeat),
    BFN("_CFRunLoopObserverGetOrder", b_CFRunLoopObserverGetOrder),
    BFN("_CFRunLoopObserverInvalidate", b_CFRunLoopObserverInvalidate),
    BFN("_CFRunLoopObserverIsValid", b_CFRunLoopObserverIsValid),
    BFN("_CFRunLoopSourceGetTypeID", b_CFRunLoopSourceGetTypeID),
    BFN("_CFRunLoopSourceCreate", b_CFRunLoopSourceCreate),
    BFN("_CFRunLoopSourceGetContext", b_CFRunLoopSourceGetContext),
    BFN("_CFRunLoopSourceSignal", b_CFRunLoopSourceSignal),
    BFN("_CFRunLoopSourceInvalidate", b_CFRunLoopSourceInvalidate),
    BFN("_CFRunLoopSourceIsValid", b_CFRunLoopSourceIsValid),
    BFN("_CFRunLoopSourceGetOrder", b_CFRunLoopSourceGetOrder),
    BFN("_CFNotificationCenterGetTypeID", b_CFNotificationCenterGetTypeID),
    BFN("_CFNotificationCenterGetLocalCenter", b_CFNotificationCenterGetLocalCenter),
    BFN("_CFNotificationCenterGetDarwinNotifyCenter", b_CFNotificationCenterGetDarwinNotifyCenter),
    BFN("_CFNotificationCenterGetDistributedCenter", b_CFNotificationCenterGetDistributedCenter),
    BFN("_CFNotificationCenterAddObserver", b_CFNotificationCenterAddObserver),
    BFN("_CFNotificationCenterRemoveObserver", b_CFNotificationCenterRemoveObserver),
    BFN("_CFNotificationCenterRemoveEveryObserver", b_CFNotificationCenterRemoveEveryObserver),
    BFN("_CFNotificationCenterPostNotification", b_CFNotificationCenterPostNotification),
    BFN("_CFNotificationCenterPostNotificationWithOptions", b_CFNotificationCenterPostNotificationWithOptions),
};

void cf_runloop_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
