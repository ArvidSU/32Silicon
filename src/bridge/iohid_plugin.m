/* The HID plug-in interfaces of before Mac OS X 10.5 (IOHIDLibObsolete.h): tables of functions a program gets from
   IOCreatePlugInInterfaceForService. macOS now keeps mice and keyboards from programs without a permission the old ones
   cannot ask for, so theirs report what the program's events say; other devices are the host's IOHIDDevice. */
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#import <AppKit/AppKit.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/hid/IOHIDLib.h>
#include <mach/mach_time.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdlib.h>

#include "bridge.h"
#include "cf.h"
#include "hid_pads.h"
#include "iokit.h"
#include "../log.h"

enum { MOUSE = 1, KEYBOARD = 2, PROPER = 2 /* bits up: the device's primary usage */ };
enum { NO_INTERFACE = (int32_t)0x80000004, SLOTS = 24, DEFAULT_DEPTH = 32, MAX_DEPTH = 4096 };

struct callout {
    uint32_t function, target, refcon;
};

struct scheduled {
    CFRunLoopSourceRef source;
    CFRunLoopRef loop;
    CFStringRef mode;
};

/* A queue keeps its device: it stays when the program has released that. */
struct plugin {
    unsigned refs;
    uint32_t base, device; /* the two interfaces the program holds, 0 once it has released them */
    IOHIDDeviceRef host;
    CFArrayRef elements;
    int fed, open;
    uint64_t opened;
    struct scheduled when;
    struct callout removal, report;
    struct queue *queues;
    struct plugin *next;
};

struct hid_event {
    uint32_t type, cookie;
    int32_t value;
    uint64_t time;
};

struct queue {
    unsigned refs;
    uint32_t guest;
    struct plugin *owner;
    IOHIDQueueRef host;
    int created, started;
    uint32_t depth, first, count, ncookies;
    uint32_t *cookies;
    struct hid_event *events;
    struct scheduled when;
    struct callout callout;
    struct queue *next;
};

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static struct plugin *plugins;
static uint64_t openings;
static int fed_open;

static struct {
    int32_t value;
    uint64_t time;
} state[3][256];

static void watch_events(void);

void s32_hid_follow(int on)
{
    if (on) watch_events();
    __atomic_add_fetch(&fed_open, on ? 1 : -1, __ATOMIC_RELAXED);
}

static int state_row(uint32_t page, uint32_t usage)
{
    if (usage >= 256) return -1;
    return page == kHIDPage_GenericDesktop ? 0 : page == kHIDPage_KeyboardOrKeypad ? 1 : page == kHIDPage_Button ? 2 : -1;
}

static int kind_of(uint32_t page) { return page == kHIDPage_KeyboardOrKeypad ? KEYBOARD : MOUSE; }

/* Asking a device takes long, and programs that poll do it for each value. */
static int kinds(IOHIDDeviceRef d)
{
    static const void *key = &key;
    CFNumberRef known = (CFNumberRef)objc_getAssociatedObject((id)d, key);
    int all = 0;
    if (known) {
        CFNumberGetValue(known, kCFNumberIntType, &all);
        return all;
    }
    static const uint32_t others[] = {kHIDUsage_GD_Joystick, kHIDUsage_GD_GamePad, kHIDUsage_GD_MultiAxisController};
    int other = 0;
    for (size_t k = 0; k < sizeof(others) / sizeof(others[0]); ++k) other |= IOHIDDeviceConformsTo(d, kHIDPage_GenericDesktop, others[k]);
    if (!other) {
        int page = 0, usage = 0;
        CFTypeRef n = IOHIDDeviceGetProperty(d, CFSTR(kIOHIDPrimaryUsagePageKey)), m = IOHIDDeviceGetProperty(d, CFSTR(kIOHIDPrimaryUsageKey));
        if (n && CFGetTypeID(n) == CFNumberGetTypeID()) CFNumberGetValue(n, kCFNumberIntType, &page);
        if (m && CFGetTypeID(m) == CFNumberGetTypeID()) CFNumberGetValue(m, kCFNumberIntType, &usage);
        static const struct { uint32_t usage; int kind; } fed[] = {{kHIDUsage_GD_Mouse, MOUSE}, {kHIDUsage_GD_Pointer, MOUSE},
                                                                   {kHIDUsage_GD_Keyboard, KEYBOARD}, {kHIDUsage_GD_Keypad, KEYBOARD}};
        for (size_t k = 0; k < sizeof(fed) / sizeof(fed[0]); ++k) {
            if (IOHIDDeviceConformsTo(d, kHIDPage_GenericDesktop, fed[k].usage)) all |= fed[k].kind;
            if (page == kHIDPage_GenericDesktop && (uint32_t)usage == fed[k].usage) all |= fed[k].kind << PROPER;
        }
    }
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberIntType, &all);
    objc_setAssociatedObject((id)d, key, (id)n, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    CFRelease(n);
    return all;
}

int s32_hid_fed_kind(IOHIDDeviceRef d) { return kinds(d) & (MOUSE | KEYBOARD); }
int s32_hid_made_for(IOHIDDeviceRef d, uint32_t page) { return (kinds(d) >> PROPER & kind_of(page)) != 0; }

static struct plugin *plugin_at(uint32_t guest)
{
    for (struct plugin *p = plugins; p; p = p->next)
        if (guest && (p->base == guest || p->device == guest)) return p;
    return NULL;
}

static struct queue *queue_at(uint32_t guest)
{
    for (struct plugin *p = plugins; p; p = p->next)
        for (struct queue *q = p->queues; q; q = q->next)
            if (guest && q->guest == guest) return q;
    return NULL;
}

static IOHIDElementRef element_for(struct plugin *p, uint32_t cookie)
{
    for (CFIndex k = 0; k < CFArrayGetCount(p->elements); ++k) {
        IOHIDElementRef e = (IOHIDElementRef)CFArrayGetValueAtIndex(p->elements, k);
        if ((uint32_t)IOHIDElementGetCookie(e) == cookie) return e;
    }
    return NULL;
}

static void call_out(struct callout to, IOReturn result, uint32_t sender)
{
    uint32_t args[4] = {to.target, (uint32_t)result, to.refcon, sender};
    if (to.function) cpu_call(to.function, args, 4);
}

static int holds(const struct queue *q, uint32_t cookie)
{
    for (uint32_t k = 0; k < q->ncookies; ++k)
        if (q->cookies[k] == cookie) return 1;
    return 0;
}

static IOHIDElementRef awaited(const struct queue *q, uint32_t page, uint32_t usage)
{
    CFArrayRef all = q->owner->elements;
    for (CFIndex k = 0; q->started && k < CFArrayGetCount(all); ++k) {
        IOHIDElementRef e = (IOHIDElementRef)CFArrayGetValueAtIndex(all, k);
        if (IOHIDElementGetUsagePage(e) == page && IOHIDElementGetUsage(e) == usage && IOHIDElementGetType(e) <= kIOHIDElementTypeInput_ScanCodes &&
            holds(q, (uint32_t)IOHIDElementGetCookie(e)))
            return e;
    }
    return NULL;
}

static int awaits(const struct plugin *p, uint32_t page, uint32_t usage)
{
    for (struct queue *q = p->open && p->fed & kind_of(page) ? p->queues : NULL; q; q = q->next)
        if (awaited(q, page, usage)) return 1;
    return 0;
}

static struct plugin *speaker(uint32_t page, uint32_t usage)
{
    struct plugin *first = NULL;
    int made = 0;
    for (struct plugin *p = plugins; p; p = p->next) {
        if (!awaits(p, page, usage)) continue;
        int m = s32_hid_made_for(p->host, page);
        if (first && (m != made ? made : first->opened < p->opened)) continue;
        first = p;
        made = m;
    }
    return first;
}

static void tell_queue(struct queue *q, IOHIDElementRef e, int32_t value, uint64_t now)
{
    if (!e || q->count == q->depth) return;
    q->events[(q->first + q->count++) % q->depth] =
        (struct hid_event){(uint32_t)IOHIDElementGetType(e), (uint32_t)IOHIDElementGetCookie(e), value, now};
    if (q->when.source) CFRunLoopSourceSignal(q->when.source);
    if (q->when.loop) CFRunLoopWakeUp(q->when.loop);
}

/* What a mouse or keyboard of the program's has just reported. A Mac may have several, and other devices with buttons or
   keys in them: of those with a queue for it one speaks, a mouse or keyboard proper before others, then the one opened
   first. */
void s32_hid_feed(uint32_t page, uint32_t usage, int32_t value)
{
    int row = state_row(page, usage);
    if (row < 0 || !__atomic_load_n(&fed_open, __ATOMIC_RELAXED)) return;
    pthread_mutex_lock(&lock);
    int news = page == kHIDPage_GenericDesktop || state[row][usage].value != value;
    if (news) {
        uint64_t now = mach_absolute_time();
        state[row][usage].value = value;
        state[row][usage].time = now;
        struct plugin *first = speaker(page, usage);
        for (struct plugin *p = first ? plugins : NULL; p; p = p->next) {
            if (!p->open || !p->fed || IOHIDDeviceGetService(p->host) != IOHIDDeviceGetService(first->host)) continue;
            for (struct queue *q = p->queues; q; q = q->next) tell_queue(q, awaited(q, page, usage), value, now);
        }
    }
    pthread_mutex_unlock(&lock);
    if (news) s32_iohid_feed(page, usage, value);
}

int32_t s32_hid_state(uint32_t page, uint32_t usage, uint64_t *time)
{
    int row = state_row(page, usage);
    pthread_mutex_lock(&lock);
    int32_t value = row < 0 ? 0 : state[row][usage].value;
    *time = row < 0 ? 0 : state[row][usage].time;
    pthread_mutex_unlock(&lock);
    return value;
}

static const uint8_t usages[128] = {
    0x04, 0x16, 0x07, 0x09, 0x0b, 0x0a, 0x1d, 0x1b, 0x06, 0x19, 0x64, 0x05, 0x14, 0x1a, 0x08, 0x15, 0x1c, 0x17, 0x1e, 0x1f, 0x20, 0x21,
    0x23, 0x22, 0x2e, 0x26, 0x24, 0x2d, 0x25, 0x27, 0x30, 0x12, 0x18, 0x2f, 0x0c, 0x13, 0x28, 0x0f, 0x0d, 0x34, 0x0e, 0x33, 0x31, 0x36,
    0x38, 0x11, 0x10, 0x37, 0x2b, 0x2c, 0x35, 0x2a, 0,    0x29, 0xe7, 0xe3, 0xe1, 0x39, 0xe2, 0xe0, 0xe5, 0xe6, 0xe4, 0,    0x6c, 0x63,
    0,    0x55, 0,    0x57, 0,    0x53, 0,    0,    0,    0x54, 0x58, 0,    0x56, 0x6d, 0x6e, 0x67, 0x62, 0x59, 0x5a, 0x5b, 0x5c, 0x5d,
    0x5e, 0x5f, 0x6f, 0x60, 0x61, 0,    0,    0,    0x3e, 0x3f, 0x40, 0x3c, 0x41, 0x42, 0,    0x44, 0,    0x68, 0x6b, 0x69, 0,    0x43,
    0,    0x45, 0,    0x6a, 0x49, 0x4a, 0x4b, 0x4c, 0x3d, 0x4d, 0x3b, 0x4e, 0x3a, 0x50, 0x4f, 0x51, 0x52, 0,
};

void s32_hid_feed_key(uint32_t code, int down)
{
    if (code < 128 && usages[code]) s32_hid_feed(kHIDPage_KeyboardOrKeypad, usages[code], down);
}

static void feed_moved(double *left, uint32_t usage, double by)
{
    *left += by;
    int32_t whole = (int32_t)*left;
    *left -= whole;
    if (whole) s32_hid_feed(kHIDPage_GenericDesktop, usage, whole);
}

static void feed_event(NSEvent *event)
{
    static double x, y, wheel;
    NSEventType type = [event type];
    switch (type) {
    case NSEventTypeLeftMouseDown: case NSEventTypeRightMouseDown: case NSEventTypeOtherMouseDown:
    case NSEventTypeLeftMouseUp: case NSEventTypeRightMouseUp: case NSEventTypeOtherMouseUp:
        s32_hid_feed(kHIDPage_Button, type == NSEventTypeRightMouseDown || type == NSEventTypeRightMouseUp ? 2 : (uint32_t)[event buttonNumber] + 1,
                     type == NSEventTypeLeftMouseDown || type == NSEventTypeRightMouseDown || type == NSEventTypeOtherMouseDown);
        break;
    case NSEventTypeMouseMoved: case NSEventTypeLeftMouseDragged: case NSEventTypeRightMouseDragged: case NSEventTypeOtherMouseDragged:
        feed_moved(&x, kHIDUsage_GD_X, [event deltaX]);
        feed_moved(&y, kHIDUsage_GD_Y, [event deltaY]);
        break;
    case NSEventTypeScrollWheel:
        feed_moved(&wheel, kHIDUsage_GD_Wheel, [event deltaY]);
        break;
    case NSEventTypeKeyDown: case NSEventTypeKeyUp:
        s32_hid_feed_key([event keyCode], type == NSEventTypeKeyDown);
        break;
    case NSEventTypeFlagsChanged: {
        static const struct { uint16_t code; uint32_t flag; } keys[] = {{54, 0x10}, {55, 0x08}, {56, 0x02}, {57, NSEventModifierFlagCapsLock},
                                                                       {58, 0x20}, {59, 0x01}, {60, 0x04}, {61, 0x40}, {62, 0x2000}};
        for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); ++k)
            if ([event keyCode] == keys[k].code) s32_hid_feed_key(keys[k].code, ([event modifierFlags] & keys[k].flag) != 0);
        break;
    }
    default:
        break;
    }
}

static IMP original_next_event;

static NSEvent *next_event(id self, SEL _cmd, NSEventMask mask, NSDate *until, NSString *mode, BOOL dequeue)
{
    NSEvent *event = ((NSEvent *(*)(id, SEL, NSEventMask, NSDate *, NSString *, BOOL))original_next_event)(self, _cmd, mask, until, mode, dequeue);
    if (event && dequeue && __atomic_load_n(&fed_open, __ATOMIC_RELAXED)) feed_event(event);
    return event;
}

static void watch_events(void)
{
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        Method m = class_getInstanceMethod([NSApplication class], @selector(nextEventMatchingMask:untilDate:inMode:dequeue:));
        original_next_event = method_getImplementation(m);
        method_setImplementation(m, (IMP)next_event);
        [[NSNotificationCenter defaultCenter] addObserverForName:NSApplicationDidResignActiveNotification object:nil queue:nil
                                                      usingBlock:^(NSNotification *note) {
                                                          (void)note;
                                                          for (uint32_t k = 0; k < 256; ++k) {
                                                              s32_hid_feed(kHIDPage_KeyboardOrKeypad, k, 0);
                                                              s32_hid_feed(kHIDPage_Button, k, 0);
                                                          }
                                                      }];
    });
}

static void put_event(uint32_t at, struct hid_event e)
{
    if (!at) return;
    gw32(at, e.type);
    gw32(at + 4, e.cookie);
    gw32(at + 8, (uint32_t)e.value);
    gw64(at + 12, e.time ? s32_time_to_guest(e.time) : 0);
    gw32(at + 20, 0);
    gw32(at + 24, 0);
}

static struct hid_event event_of(IOHIDValueRef value)
{
    IOHIDElementRef e = IOHIDValueGetElement(value);
    return (struct hid_event){(uint32_t)IOHIDElementGetType(e), (uint32_t)IOHIDElementGetCookie(e),
                              IOHIDValueGetLength(value) <= 4 ? (int32_t)IOHIDValueGetIntegerValue(value) : 0, IOHIDValueGetTimeStamp(value)};
}

static void schedule_device(void *info, CFRunLoopRef loop, CFStringRef mode)
{
    struct plugin *p = info;
    p->when.loop = loop;
    p->when.mode = mode;
    IOHIDDeviceScheduleWithRunLoop(p->host, loop, mode);
}

static void cancel_device(void *info, CFRunLoopRef loop, CFStringRef mode)
{
    struct plugin *p = info;
    p->when.loop = NULL;
    IOHIDDeviceUnscheduleFromRunLoop(p->host, loop, mode);
}

static void perform_device(void *info) { (void)info; }

static void schedule_queue(void *info, CFRunLoopRef loop, CFStringRef mode)
{
    struct queue *q = info;
    q->when.loop = loop;
    q->when.mode = mode;
    if (q->host) IOHIDQueueScheduleWithRunLoop(q->host, loop, mode);
}

static void cancel_queue(void *info, CFRunLoopRef loop, CFStringRef mode)
{
    struct queue *q = info;
    q->when.loop = NULL;
    if (q->host) IOHIDQueueUnscheduleFromRunLoop(q->host, loop, mode);
}

static void perform_queue(void *info)
{
    struct queue *q = info;
    pthread_mutex_lock(&lock);
    struct callout to = q->started && q->count ? q->callout : (struct callout){0, 0, 0};
    uint32_t sender = q->guest;
    pthread_mutex_unlock(&lock);
    call_out(to, kIOReturnSuccess, sender);
}

static uint32_t make_source(struct scheduled *when, void *info, void (*schedule)(void *, CFRunLoopRef, CFStringRef),
                            void (*cancel)(void *, CFRunLoopRef, CFStringRef), void (*perform)(void *))
{
    if (!when->source) {
        CFRunLoopSourceContext context = {.info = info, .schedule = schedule, .cancel = cancel, .perform = perform};
        when->source = CFRunLoopSourceCreate(NULL, 0, &context);
    }
    return cf_give(CFRetain(when->source));
}

static void drop_source(struct scheduled *when)
{
    if (!when->source) return;
    CFRunLoopSourceInvalidate(when->source);
    CFRelease(when->source);
    when->source = NULL;
    when->loop = NULL;
}

static void queue_ready(void *context, IOReturn result, void *sender)
{
    (void)sender;
    struct queue *q = context;
    call_out(q->callout, result, q->guest);
}

static void device_gone(void *context, IOReturn result, void *sender)
{
    (void)sender;
    struct plugin *p = context;
    call_out(p->removal, result, p->device);
}

static void report_came(void *context, IOReturn result, void *sender, IOHIDReportType type, uint32_t id, uint8_t *report, CFIndex length)
{
    (void)sender;
    (void)type;
    (void)id;
    (void)report;
    struct plugin *p = context;
    uint32_t args[5] = {p->report.target, (uint32_t)result, p->report.refcon, p->device, (uint32_t)length};
    if (p->report.function) cpu_call(p->report.function, args, 5);
}

static void empty_queue(struct queue *q)
{
    if (q->host) {
        IOHIDQueueStop(q->host);
        if (q->when.loop) IOHIDQueueUnscheduleFromRunLoop(q->host, q->when.loop, q->when.mode);
        CFRelease(q->host);
        q->host = NULL;
    }
    free(q->events);
    free(q->cookies);
    q->events = NULL;
    q->cookies = NULL;
    q->created = q->started = 0;
    q->count = q->ncookies = 0;
}

static void free_plugin(struct plugin *p)
{
    struct plugin **at = &plugins;
    while (*at != p) at = &(*at)->next;
    *at = p->next;
    CFRelease(p->elements);
    CFRelease(p->host);
    free(p);
}

static void free_queue(struct queue *q)
{
    struct plugin *p = q->owner;
    struct queue **at = &p->queues;
    while (*at != q) at = &(*at)->next;
    *at = q->next;
    empty_queue(q);
    drop_source(&q->when);
    gfree(q->guest);
    free(q);
    if (!p->refs && !p->queues) free_plugin(p);
}

static void close_device(struct plugin *p)
{
    if (!p->open) return;
    p->open = 0;
    for (struct queue *q = p->queues; q; q = q->next) {
        if (q->host) IOHIDQueueStop(q->host);
        q->started = 0;
    }
    if (p->fed) s32_hid_follow(0);
    else IOHIDDeviceClose(p->host, 0);
}

static void let_go(struct plugin *p)
{
    close_device(p);
    drop_source(&p->when);
    p->removal = p->report = (struct callout){0, 0, 0};
    gfree(p->base);
    gfree(p->device);
    p->base = p->device = 0;
    if (!p->queues) free_plugin(p);
}

#define ENTER(type, name, find, otherwise)                                                                                       \
    pthread_mutex_lock(&lock);                                                                                                   \
    struct type *name = find(A(c, 0));                                                                                           \
    if (!name) {                                                                                                                 \
        pthread_mutex_unlock(&lock);                                                                                             \
        R32(c, (uint32_t)(otherwise));                                                                                           \
        return;                                                                                                                  \
    }
#define PLUGIN(otherwise) ENTER(plugin, p, plugin_at, otherwise)
#define QUEUE(otherwise) ENTER(queue, q, queue_at, otherwise)
#define LEAVE(value)                                                                                                             \
    do {                                                                                                                         \
        uint32_t result_ = (uint32_t)(value);                                                                                    \
        pthread_mutex_unlock(&lock);                                                                                             \
        R32(c, result_);                                                                                                         \
        return;                                                                                                                  \
    } while (0)

static const CFUUIDBytes unknown_id = {0, 0, 0, 0, 0, 0, 0, 0, 0xC0, 0, 0, 0, 0, 0, 0, 0x46};
static const CFUUIDBytes base_id = {0xC2, 0x44, 0xE8, 0x58, 0x10, 0x9C, 0x11, 0xD4, 0x91, 0xD4, 0x00, 0x50, 0xE4, 0xC6, 0x42, 0x6F};
static const CFUUIDBytes type_id = {0xFA, 0x12, 0xFA, 0x38, 0x6F, 0x1A, 0x11, 0xD4, 0xBA, 0x0C, 0x00, 0x05, 0x02, 0x8F, 0x18, 0xD5};
static const CFUUIDBytes queue_id = {0x81, 0x38, 0x62, 0x9E, 0x6F, 0x14, 0x11, 0xD4, 0x97, 0x0E, 0x00, 0x05, 0x02, 0x8F, 0x18, 0xD5};
static const CFUUIDBytes device_ids[] = {
    {0x78, 0xBD, 0x42, 0x0C, 0x6F, 0x14, 0x11, 0xD4, 0x94, 0x74, 0x00, 0x05, 0x02, 0x8F, 0x18, 0xD5},
    {0x7d, 0x0b, 0x51, 0x0e, 0x16, 0xd5, 0x11, 0xd7, 0x9e, 0x9b, 0x00, 0x03, 0x93, 0x99, 0x2e, 0x38},
    {0xb7, 0x0a, 0xbf, 0x31, 0x16, 0xd5, 0x11, 0xd7, 0xab, 0x35, 0x00, 0x03, 0x93, 0x99, 0x2e, 0x38},
};

static int same_id(const void *a, const CFUUIDBytes *b) { return !memcmp(a, b, sizeof(*b)); }

BRIDGE(b_query)
{
    const void *id = &c->args[1];
    uint32_t out = A(c, 5), found = 0;
    PLUGIN(NO_INTERFACE);
    if (same_id(id, &unknown_id) || same_id(id, &base_id)) found = p->base;
    for (size_t k = 0; k < sizeof(device_ids) / sizeof(device_ids[0]); ++k)
        if (same_id(id, &device_ids[k])) found = p->device;
    if (found) ++p->refs;
    if (out) gw32(out, found);
    LEAVE(found ? 0 : NO_INTERFACE);
}

BRIDGE(b_add_ref)
{
    PLUGIN(0);
    LEAVE(++p->refs);
}

BRIDGE(b_release)
{
    PLUGIN(0);
    unsigned left = --p->refs;
    if (!left) let_go(p);
    LEAVE(left);
}

BRIDGE(b_success) { R32(c, kIOReturnSuccess); }
BRIDGE(b_unsupported) { R32(c, (uint32_t)kIOReturnUnsupported); }
BRIDGE(b_none) { R32(c, 0); }

BRIDGE(b_device_make_source)
{
    if (!A(c, 1)) {
        R32(c, (uint32_t)kIOReturnBadArgument);
        return;
    }
    PLUGIN(kIOReturnBadArgument);
    gw32(A(c, 1), make_source(&p->when, p, schedule_device, cancel_device, perform_device));
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_device_source)
{
    PLUGIN(0);
    LEAVE(p->when.source ? s32_cf_to_guest(p->when.source) : 0);
}

BRIDGE(b_device_open)
{
    PLUGIN(kIOReturnBadArgument);
    if (p->open) LEAVE(kIOReturnSuccess);
    if (p->fed) {
        s32_hid_follow(1);
    } else {
        IOReturn result = iokit_refuses_devices() ? kIOReturnNotPermitted : IOHIDDeviceOpen(p->host, pads_open_options(p->host, A(c, 1)));
        s32_debug("iohid: opening a device through its plug-in returned 0x%08x", (unsigned)result);
        if (result != kIOReturnSuccess) LEAVE(result);
    }
    p->open = 1;
    p->opened = ++openings;
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_device_close)
{
    PLUGIN(kIOReturnBadArgument);
    if (!p->open) LEAVE(kIOReturnNotOpen);
    close_device(p);
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_device_removal)
{
    PLUGIN(kIOReturnBadArgument);
    p->removal = (struct callout){A(c, 1), A(c, 2), A(c, 3)};
    IOHIDDeviceRegisterRemovalCallback(p->host, A(c, 1) ? device_gone : NULL, p);
    LEAVE(kIOReturnSuccess);
}

static IOReturn read_element(struct plugin *p, IOHIDElementRef e, struct hid_event *out)
{
    if (p->fed) {
        uint32_t page = IOHIDElementGetUsagePage(e), usage = IOHIDElementGetUsage(e);
        int row = state_row(page, usage);
        *out = (struct hid_event){(uint32_t)IOHIDElementGetType(e), (uint32_t)IOHIDElementGetCookie(e), 0, 0};
        if (row < 0 || !(p->fed & kind_of(page))) return kIOReturnSuccess;
        out->value = state[row][usage].value;
        out->time = state[row][usage].time;
        return kIOReturnSuccess;
    }
    IOHIDValueRef value = NULL;
    IOReturn result = IOHIDDeviceGetValue(p->host, e, &value);
    if (result == kIOReturnSuccess && !value) result = kIOReturnError;
    if (result == kIOReturnSuccess) *out = event_of(value);
    return result;
}

static IOReturn get_element(struct plugin *p, uint32_t cookie, uint32_t out)
{
    IOHIDElementRef e = element_for(p, cookie);
    if (!p->open) return kIOReturnNotOpen;
    if (!e || !out) return kIOReturnBadArgument;
    struct hid_event event;
    IOReturn result = read_element(p, e, &event);
    if (result == kIOReturnSuccess) put_event(out, event);
    return result;
}

BRIDGE(b_device_get)
{
    PLUGIN(kIOReturnBadArgument);
    LEAVE(get_element(p, A(c, 1), A(c, 2)));
}

static void element_done(struct gcall *c, IOReturn result)
{
    uint32_t args[5] = {A(c, 5), (uint32_t)result, A(c, 6), A(c, 0), A(c, 1)};
    if (A(c, 4) && result == kIOReturnSuccess) cpu_call(A(c, 4), args, 5);
    R32(c, (uint32_t)result);
}

BRIDGE(b_device_query)
{
    pthread_mutex_lock(&lock);
    struct plugin *p = plugin_at(A(c, 0));
    IOReturn result = p ? get_element(p, A(c, 1), A(c, 2)) : kIOReturnBadArgument;
    pthread_mutex_unlock(&lock);
    element_done(c, result);
}

BRIDGE(b_device_set)
{
    pthread_mutex_lock(&lock);
    struct plugin *p = plugin_at(A(c, 0));
    IOHIDElementRef e = p ? element_for(p, A(c, 1)) : NULL;
    IOReturn result = !p || !e || !A(c, 2) ? kIOReturnBadArgument : !p->open ? kIOReturnNotOpen : p->fed ? kIOReturnUnsupported : kIOReturnSuccess;
    if (result == kIOReturnSuccess) {
        IOHIDValueRef value = IOHIDValueCreateWithIntegerValue(NULL, e, mach_absolute_time(), (int32_t)gr32(A(c, 2) + 8));
        result = value ? IOHIDDeviceSetValue(p->host, e, value) : kIOReturnNoMemory;
        if (value) CFRelease(value);
    }
    pthread_mutex_unlock(&lock);
    element_done(c, result);
}

static IOReturn set_started(struct queue *q, int on)
{
    if (!q->created) return kIOReturnError;
    if (q->host && on) IOHIDQueueStart(q->host);
    else if (q->host) IOHIDQueueStop(q->host);
    q->started = on;
    return kIOReturnSuccess;
}

static void all_queues(struct gcall *c, int on)
{
    PLUGIN(kIOReturnBadArgument);
    for (struct queue *q = p->queues; q; q = q->next)
        if (q->created) set_started(q, on);
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_device_start) { all_queues(c, 1); }
BRIDGE(b_device_stop) { all_queues(c, 0); }

BRIDGE(b_device_set_report)
{
    PLUGIN(kIOReturnBadArgument);
    if (!p->open) LEAVE(kIOReturnNotOpen);
    if (p->fed) LEAVE(kIOReturnUnsupported);
    if (!A(c, 3)) LEAVE(kIOReturnBadArgument);
    LEAVE(IOHIDDeviceSetReport(p->host, (IOHIDReportType)A(c, 1), A(c, 2), g2h(A(c, 3)), A(c, 4)));
}

BRIDGE(b_device_get_report)
{
    PLUGIN(kIOReturnBadArgument);
    if (!p->open) LEAVE(kIOReturnNotOpen);
    if (p->fed) LEAVE(kIOReturnUnsupported);
    if (!A(c, 3) || !A(c, 4)) LEAVE(kIOReturnBadArgument);
    CFIndex length = gr32(A(c, 4));
    IOReturn result = IOHIDDeviceGetReport(p->host, (IOHIDReportType)A(c, 1), A(c, 2), g2h(A(c, 3)), &length);
    if (result == kIOReturnSuccess) gw32(A(c, 4), (uint32_t)length);
    LEAVE(result);
}

static void put_number(CFMutableDictionaryRef d, CFStringRef key, int64_t value)
{
    int32_t small = (int32_t)value;
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberSInt32Type, &small);
    CFDictionarySetValue(d, key, n);
    CFRelease(n);
}

static void put_flag(CFMutableDictionaryRef d, CFStringRef key, Boolean value)
{
    CFDictionarySetValue(d, key, value ? kCFBooleanTrue : kCFBooleanFalse);
}

static CFDictionaryRef describe(IOHIDElementRef e)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    put_number(d, CFSTR(kIOHIDElementCookieKey), (uint32_t)IOHIDElementGetCookie(e));
    put_number(d, CFSTR(kIOHIDElementTypeKey), IOHIDElementGetType(e));
    put_number(d, CFSTR(kIOHIDElementUsagePageKey), IOHIDElementGetUsagePage(e));
    put_number(d, CFSTR(kIOHIDElementUsageKey), IOHIDElementGetUsage(e));
    put_number(d, CFSTR(kIOHIDElementReportIDKey), IOHIDElementGetReportID(e));
    if (IOHIDElementGetType(e) == kIOHIDElementTypeCollection) {
        put_number(d, CFSTR(kIOHIDElementCollectionTypeKey), IOHIDElementGetCollectionType(e));
        return d;
    }
    put_number(d, CFSTR(kIOHIDElementMinKey), IOHIDElementGetLogicalMin(e));
    put_number(d, CFSTR(kIOHIDElementMaxKey), IOHIDElementGetLogicalMax(e));
    put_number(d, CFSTR(kIOHIDElementScaledMinKey), IOHIDElementGetPhysicalMin(e));
    put_number(d, CFSTR(kIOHIDElementScaledMaxKey), IOHIDElementGetPhysicalMax(e));
    put_number(d, CFSTR(kIOHIDElementSizeKey), (int64_t)IOHIDElementGetReportSize(e) * IOHIDElementGetReportCount(e));
    put_number(d, CFSTR(kIOHIDElementReportSizeKey), IOHIDElementGetReportSize(e));
    put_number(d, CFSTR(kIOHIDElementReportCountKey), IOHIDElementGetReportCount(e));
    put_number(d, CFSTR(kIOHIDElementUnitKey), IOHIDElementGetUnit(e));
    put_number(d, CFSTR(kIOHIDElementUnitExponentKey), IOHIDElementGetUnitExponent(e));
    put_flag(d, CFSTR(kIOHIDElementIsArrayKey), IOHIDElementIsArray(e));
    put_flag(d, CFSTR(kIOHIDElementIsRelativeKey), IOHIDElementIsRelative(e));
    put_flag(d, CFSTR(kIOHIDElementIsWrappingKey), IOHIDElementIsWrapping(e));
    put_flag(d, CFSTR(kIOHIDElementIsNonLinearKey), IOHIDElementIsNonLinear(e));
    put_flag(d, CFSTR(kIOHIDElementHasPreferredStateKey), IOHIDElementHasPreferredState(e));
    put_flag(d, CFSTR(kIOHIDElementHasNullStateKey), IOHIDElementHasNullState(e));
    if (IOHIDElementGetName(e)) CFDictionarySetValue(d, CFSTR(kIOHIDElementNameKey), IOHIDElementGetName(e));
    return d;
}

BRIDGE(b_device_elements)
{
    if (!A(c, 2)) {
        R32(c, (uint32_t)kIOReturnBadArgument);
        return;
    }
    CFDictionaryRef match = A(c, 1) ? s32_cf_from_guest(A(c, 1)) : NULL;
    if (match && CFGetTypeID(match) != CFDictionaryGetTypeID()) match = NULL;
    PLUGIN(kIOReturnBadArgument);
    CFArrayRef found = IOHIDDeviceCopyMatchingElements(p->host, match, 0);
    CFMutableArrayRef list = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (CFIndex k = 0; found && k < CFArrayGetCount(found); ++k) {
        CFDictionaryRef d = describe((IOHIDElementRef)CFArrayGetValueAtIndex(found, k));
        CFArrayAppendValue(list, d);
        CFRelease(d);
    }
    if (found) CFRelease(found);
    gw32(A(c, 2), cf_give(list));
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_device_interrupts)
{
    PLUGIN(kIOReturnBadArgument);
    if (p->fed) LEAVE(kIOReturnUnsupported);
    if (!A(c, 1) || !A(c, 2)) LEAVE(kIOReturnBadArgument);
    p->report = (struct callout){A(c, 3), A(c, 4), A(c, 5)};
    IOHIDDeviceRegisterInputReportCallback(p->host, g2h(A(c, 1)), A(c, 2), A(c, 3) ? report_came : NULL, p);
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_queue_query)
{
    const void *id = &c->args[1];
    uint32_t out = A(c, 5);
    QUEUE(NO_INTERFACE);
    int ours = same_id(id, &unknown_id) || same_id(id, &queue_id);
    if (ours) ++q->refs;
    if (out) gw32(out, ours ? q->guest : 0);
    LEAVE(ours ? 0 : NO_INTERFACE);
}

BRIDGE(b_queue_add_ref)
{
    QUEUE(0);
    LEAVE(++q->refs);
}

BRIDGE(b_queue_release)
{
    QUEUE(0);
    unsigned left = --q->refs;
    if (!left) free_queue(q);
    LEAVE(left);
}

BRIDGE(b_queue_make_source)
{
    if (!A(c, 1)) {
        R32(c, (uint32_t)kIOReturnBadArgument);
        return;
    }
    QUEUE(kIOReturnBadArgument);
    gw32(A(c, 1), make_source(&q->when, q, schedule_queue, cancel_queue, perform_queue));
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_queue_source)
{
    QUEUE(0);
    LEAVE(q->when.source ? s32_cf_to_guest(q->when.source) : 0);
}

BRIDGE(b_queue_create)
{
    QUEUE(kIOReturnBadArgument);
    empty_queue(q);
    q->depth = !A(c, 2) ? DEFAULT_DEPTH : A(c, 2) > MAX_DEPTH ? MAX_DEPTH : A(c, 2);
    if (q->owner->fed) {
        q->events = calloc(q->depth, sizeof(*q->events));
    } else {
        q->host = IOHIDQueueCreate(NULL, q->owner->host, q->depth, 0);
        if (!q->host) LEAVE(kIOReturnNoMemory);
        if (q->callout.function) IOHIDQueueRegisterValueAvailableCallback(q->host, queue_ready, q);
        if (q->when.loop) IOHIDQueueScheduleWithRunLoop(q->host, q->when.loop, q->when.mode);
    }
    q->created = 1;
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_queue_dispose)
{
    QUEUE(kIOReturnBadArgument);
    if (!q->created) LEAVE(kIOReturnError);
    empty_queue(q);
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_queue_add)
{
    QUEUE(kIOReturnBadArgument);
    IOHIDElementRef e = element_for(q->owner, A(c, 1));
    if (!q->created) LEAVE(kIOReturnError);
    if (!e) LEAVE(kIOReturnBadArgument);
    if (holds(q, A(c, 1))) LEAVE(kIOReturnSuccess);
    uint32_t *cookies = realloc(q->cookies, (q->ncookies + 1) * sizeof(*cookies));
    if (!cookies) LEAVE(kIOReturnNoMemory);
    q->cookies = cookies;
    q->cookies[q->ncookies++] = A(c, 1);
    if (q->host) IOHIDQueueAddElement(q->host, e);
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_queue_remove)
{
    QUEUE(kIOReturnBadArgument);
    IOHIDElementRef e = element_for(q->owner, A(c, 1));
    if (!e || !holds(q, A(c, 1))) LEAVE(kIOReturnBadArgument);
    for (uint32_t k = 0; k < q->ncookies; ++k)
        if (q->cookies[k] == A(c, 1)) q->cookies[k] = q->cookies[--q->ncookies];
    if (q->host) IOHIDQueueRemoveElement(q->host, e);
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_queue_has)
{
    QUEUE(0);
    LEAVE(holds(q, A(c, 1)));
}

BRIDGE(b_queue_start)
{
    QUEUE(kIOReturnBadArgument);
    LEAVE(set_started(q, 1));
}

BRIDGE(b_queue_stop)
{
    QUEUE(kIOReturnBadArgument);
    LEAVE(set_started(q, 0));
}

BRIDGE(b_queue_next)
{
    QUEUE(kIOReturnBadArgument);
    if (!A(c, 1)) LEAVE(kIOReturnBadArgument);
    if (q->host) {
        IOHIDValueRef value = IOHIDQueueCopyNextValue(q->host);
        if (!value) LEAVE(kIOReturnUnderrun);
        put_event(A(c, 1), event_of(value));
        CFRelease(value);
        LEAVE(kIOReturnSuccess);
    }
    if (!q->count) LEAVE(kIOReturnUnderrun);
    put_event(A(c, 1), q->events[q->first]);
    q->first = (q->first + 1) % q->depth;
    --q->count;
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_queue_set_callout)
{
    QUEUE(kIOReturnBadArgument);
    q->callout = (struct callout){A(c, 1), A(c, 2), A(c, 3)};
    if (q->host) IOHIDQueueRegisterValueAvailableCallback(q->host, A(c, 1) ? queue_ready : NULL, q);
    LEAVE(kIOReturnSuccess);
}

BRIDGE(b_queue_get_callout)
{
    QUEUE(kIOReturnBadArgument);
    if (A(c, 1)) gw32(A(c, 1), q->callout.function);
    if (A(c, 2)) gw32(A(c, 2), q->callout.target);
    if (A(c, 3)) gw32(A(c, 3), q->callout.refcon);
    LEAVE(kIOReturnSuccess);
}

struct entry {
    bridge_fn fn;
    const char *name;
};

static const struct entry base_table[] = {{b_query, "QueryInterface"}, {b_add_ref, "AddRef"}, {b_release, "Release"}, {NULL, NULL},
                                          {b_success, "Probe"},        {b_success, "Start"},  {b_success, "Stop"}};

static const struct entry device_table[] = {
    {b_query, "QueryInterface"}, {b_add_ref, "AddRef"}, {b_release, "Release"},
    {b_device_make_source, "createAsyncEventSource"}, {b_device_source, "getAsyncEventSource"},
    {b_unsupported, "createAsyncPort"}, {b_none, "getAsyncPort"}, {b_device_open, "open"}, {b_device_close, "close"},
    {b_device_removal, "setRemovalCallback"}, {b_device_get, "getElementValue"}, {b_device_set, "setElementValue"},
    {b_device_query, "queryElementValue"}, {b_device_start, "startAllQueues"}, {b_device_stop, "stopAllQueues"},
    {NULL, "allocQueue"}, {b_none, "allocOutputTransaction"}, {b_device_set_report, "setReport"}, {b_device_get_report, "getReport"},
    {b_device_elements, "copyMatchingElements"}, {b_device_interrupts, "setInterruptReportHandlerCallback"},
};

static const struct entry queue_table[] = {
    {b_queue_query, "QueryInterface"}, {b_queue_add_ref, "AddRef"}, {b_queue_release, "Release"},
    {b_queue_make_source, "createAsyncEventSource"}, {b_queue_source, "getAsyncEventSource"},
    {b_unsupported, "createAsyncPort"}, {b_none, "getAsyncPort"}, {b_queue_create, "create"}, {b_queue_dispose, "dispose"},
    {b_queue_add, "addElement"}, {b_queue_remove, "removeElement"}, {b_queue_has, "hasElement"}, {b_queue_start, "start"},
    {b_queue_stop, "stop"}, {b_queue_next, "getNextEvent"}, {b_queue_set_callout, "setEventCallout"},
    {b_queue_get_callout, "getEventCallout"},
};

BRIDGE(b_device_queue);

static uint32_t interface_with(uint32_t *table, const struct entry *entries, unsigned count)
{
    if (!*table) {
        uint32_t made = gcalloc(SLOTS, 4);
        for (unsigned k = 0; k < count; ++k) {
            bridge_fn fn = entries[k].fn ? entries[k].fn : entries[k].name ? b_device_queue : NULL;
            gw32(made + 4 + 4 * k, fn ? bridge_callback(fn, entries[k].name) : 1);
        }
        *table = made;
    }
    uint32_t guest = gcalloc(2, 4);
    gw32(guest, *table);
    return guest;
}

#define INTERFACE(entries)                                                                                                       \
    ({                                                                                                                           \
        static uint32_t table_;                                                                                                  \
        interface_with(&table_, entries, sizeof(entries) / sizeof(entries[0]));                                                  \
    })

BRIDGE(b_device_queue)
{
    PLUGIN(0);
    struct queue *q = calloc(1, sizeof(*q));
    if (!q) LEAVE(0);
    q->refs = 1;
    q->owner = p;
    q->guest = INTERFACE(queue_table);
    q->next = p->queues;
    p->queues = q;
    LEAVE(q->guest);
}

static int is_type(uint32_t guest, const CFUUIDBytes *wanted)
{
    CFTypeRef id = guest ? s32_cf_from_guest(guest) : NULL;
    if (!id || CFGetTypeID(id) != CFUUIDGetTypeID()) return 0;
    CFUUIDBytes bytes = CFUUIDGetUUIDBytes(id);
    return same_id(&bytes, wanted);
}

BRIDGE(b_IOCreatePlugInInterfaceForService)
{
    io_service_t service = A(c, 0);
    if (!service || !A(c, 3) || !is_type(A(c, 1), &type_id) || !is_type(A(c, 2), &base_id)) {
        R32(c, (uint32_t)kIOReturnUnsupported);
        return;
    }
    gw32(A(c, 3), 0);
    IOHIDDeviceRef host = IOHIDDeviceCreate(NULL, service);
    CFArrayRef elements = host ? IOHIDDeviceCopyMatchingElements(host, NULL, 0) : NULL;
    if (!elements) {
        if (host) CFRelease(host);
        R32(c, (uint32_t)kIOReturnNoResources);
        return;
    }
    struct plugin *p = calloc(1, sizeof(*p));
    p->refs = 1;
    p->host = host;
    p->elements = elements;
    p->fed = s32_hid_fed_kind(host);
    pthread_mutex_lock(&lock);
    p->base = INTERFACE(base_table);
    p->device = INTERFACE(device_table);
    p->next = plugins;
    plugins = p;
    pthread_mutex_unlock(&lock);
    gw32(A(c, 3), p->base);
    if (A(c, 4)) gw32(A(c, 4), 0);
    s32_debug("iohid: a program uses a device's plug-in%s", p->fed ? "; it follows the program's events" : "");
    R32(c, kIOReturnSuccess);
}

BRIDGE(b_IODestroyPlugInInterface)
{
    pthread_mutex_lock(&lock);
    struct plugin *p = plugin_at(A(c, 0));
    if (p && !--p->refs) let_go(p);
    pthread_mutex_unlock(&lock);
    R32(c, kIOReturnSuccess);
}

static const struct bridge_def defs[] = {
    BFN("_IOCreatePlugInInterfaceForService", b_IOCreatePlugInInterfaceForService),
    BFN("_IODestroyPlugInInterface", b_IODestroyPlugInInterface),
};

void bridge_iohid_plugin_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
