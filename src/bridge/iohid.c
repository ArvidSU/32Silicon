#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#include "bridge.h"
#include "cf.h"
#include "handles.h"
#include "hid_pads.h"
#include "iokit.h"
#include "../log.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <IOKit/hid/IOHIDLib.h>
#include <IOKit/hid/IOHIDManager.h>
#include <IOKit/hidsystem/IOHIDLib.h>
#include <objc/runtime.h>
#include <mach/mach_time.h>
#include <stdlib.h>

enum { HID_BYTES_COPY = 0x48494442u };

static const void *typed(struct gcall *c, unsigned i, CFTypeID type)
{
    const void *object = A(c, i) ? s32_cf_from_guest(A(c, i)) : NULL;
    return object && CFGetTypeID(object) == type ? object : NULL;
}

#define MANAGER(i) ((IOHIDManagerRef)typed(c, i, IOHIDManagerGetTypeID()))
#define DEVICE(i) ((IOHIDDeviceRef)typed(c, i, IOHIDDeviceGetTypeID()))
#define ELEMENT(i) ((IOHIDElementRef)typed(c, i, IOHIDElementGetTypeID()))
#define VALUE(i) ((IOHIDValueRef)typed(c, i, IOHIDValueGetTypeID()))
#define QUEUE(i) ((IOHIDQueueRef)typed(c, i, IOHIDQueueGetTypeID()))
#define TRANSACTION(i) ((IOHIDTransactionRef)typed(c, i, IOHIDTransactionGetTypeID()))

static const void *object(struct gcall *c, unsigned i)
{
    return A(c, i) ? s32_cf_from_guest(A(c, i)) : NULL;
}

#define PAD(i) pad_device(object(c, i))
#define PAD_CLIENT(i) pad_device_client(object(c, i))
#define PAD_ELEMENT(i) pad_element(object(c, i))
#define PAD_VALUE_ARG(i) pad_value(object(c, i))
#define PAD_QUEUE_ARG(i) pad_queue_of(object(c, i))

static CFIndex index_arg(struct gcall *c, unsigned i)
{
    return (CFIndex)(int32_t)A(c, i);
}

static uint32_t cf_out(const void *host)
{
    return host ? s32_cf_to_guest(host) : 0;
}

static void callback_call(const struct iokit_target *t, IOReturn result, void *sender, const void *item)
{
    uint32_t args[4] = {t->context, (uint32_t)result, cf_out(sender), cf_out(item)};
    cpu_call(t->function, args, 4);
}

static void hid_callback(void *context, IOReturn result, void *sender)
{
    const struct iokit_target *t = context;
    uint32_t args[3] = {t->context, (uint32_t)result, cf_out(sender)};
    cpu_call(t->function, args, 3);
}

static void hid_value_callback(void *context, IOReturn result, void *sender, IOHIDValueRef value)
{
    callback_call(context, result, sender, value);
}

static void hid_device_callback(void *context, IOReturn result, void *sender, IOHIDDeviceRef device)
{
    callback_call(context, result, sender, device);
}

static void hid_multiple_callback(void *context, IOReturn result, void *sender, CFDictionaryRef multiple)
{
    callback_call(context, result, sender, multiple);
}

static void report_call(uint32_t function, uint32_t context, IOReturn result, void *sender, IOHIDReportType type,
                        uint32_t report_id, uint8_t *report, CFIndex length)
{
    uint32_t copy = 0, guest = 0;
    if (report && h_in_guest(report)) guest = h2g(report);
    else if (report && length > 0) guest = copy = gmemdup(report, (size_t)length);
    uint32_t args[7] = {context, (uint32_t)result, cf_out(sender), (uint32_t)type, report_id, guest, (uint32_t)length};
    cpu_call(function, args, 7);
    if (copy) gfree(copy);
}

static void hid_report_callback(void *context, IOReturn result, void *sender, IOHIDReportType type, uint32_t report_id,
                                uint8_t *report, CFIndex length)
{
    const struct iokit_target *t = context;
    report_call(t->function, t->context, result, sender, type, report_id, report, length);
}

static void manager_value_callback(void *context, IOReturn result, void *sender, IOHIDValueRef value)
{
    if (!pads_replace(IOHIDElementGetDevice(IOHIDValueGetElement(value)))) hid_value_callback(context, result, sender, value);
}

static void finish_open(IOHIDManagerRef manager);

static void manager_device_callback(void *context, IOReturn result, void *sender, IOHIDDeviceRef device)
{
    finish_open(sender);
    if (!pads_replace(device)) hid_device_callback(context, result, sender, device);
}

static void manager_report_callback(void *context, IOReturn result, void *sender, IOHIDReportType type, uint32_t report_id,
                                    uint8_t *report, CFIndex length)
{
    if (!pads_replace(sender)) hid_report_callback(context, result, sender, type, report_id, report, length);
}

void pads_call(struct iokit_target *t, enum pad_callback kind, const void *sender, const void *item)
{
    if (item) callback_call(t, kIOReturnSuccess, (void *)sender, item);
    else hid_callback(t, kIOReturnSuccess, (void *)sender);
}

void pads_call_report(struct iokit_target *t, const void *sender, uint32_t report, uint32_t buffer, CFIndex size,
                      const uint8_t *bytes, CFIndex length)
{
    if (buffer) {
        if (length > size) length = size;
        memcpy(g2h(buffer), bytes, (size_t)length);
        bytes = g2h(buffer);
    }
    report_call(t->function, t->context, kIOReturnSuccess, (void *)sender, kIOHIDReportTypeInput, report, (uint8_t *)bytes, length);
}

struct hid_once {
    uint32_t function;
    uint32_t context;
    CFIndex length;
    IOHIDValueRef value;
    CFDictionaryRef multiple;
    int refs;
    int called;
};

static struct hid_once *once_new(struct gcall *c, unsigned function)
{
    struct hid_once *o = calloc(1, sizeof(*o));
    if (!o) return NULL;
    o->function = A(c, function);
    o->context = A(c, function + 1);
    o->refs = 2;
    return o;
}

static void once_drop(struct hid_once *o)
{
    if (__atomic_sub_fetch(&o->refs, 1, __ATOMIC_ACQ_REL) == 0) free(o);
}

static void once_called(struct hid_once *o)
{
    if (!__atomic_exchange_n(&o->called, 1, __ATOMIC_ACQ_REL)) once_drop(o);
}

static void once_finish(struct hid_once *o, IOReturn r)
{
    if (r != kIOReturnSuccess) once_called(o);
    once_drop(o);
}

static void once_report(void *context, IOReturn result, void *sender, IOHIDReportType type, uint32_t report_id,
                        uint8_t *report, CFIndex length)
{
    struct hid_once *o = context;
    report_call(o->function, o->context, result, sender, type, report_id, report, length);
    once_called(o);
}

static void once_value(void *context, IOReturn result, void *sender, IOHIDValueRef value)
{
    struct hid_once *o = context;
    uint32_t args[4] = {o->context, (uint32_t)result, cf_out(sender), cf_out(value)};
    cpu_call(o->function, args, 4);
    once_called(o);
}

static void once_multiple(void *context, IOReturn result, void *sender, CFDictionaryRef multiple)
{
    struct hid_once *o = context;
    uint32_t args[4] = {o->context, (uint32_t)result, cf_out(sender), cf_out(multiple)};
    cpu_call(o->function, args, 4);
    once_called(o);
}

static struct iokit_target *target_arg(struct gcall *c, unsigned function)
{
    return iokit_target(A(c, function), A(c, function + 1));
}

#define CALLBACK_OR_NULL(t, fn) ((t) ? (fn) : NULL)

BRIDGE(b_type_manager) { R32(c, (uint32_t)IOHIDManagerGetTypeID()); }
BRIDGE(b_type_device) { R32(c, (uint32_t)IOHIDDeviceGetTypeID()); }
BRIDGE(b_type_element) { R32(c, (uint32_t)IOHIDElementGetTypeID()); }
BRIDGE(b_type_value) { R32(c, (uint32_t)IOHIDValueGetTypeID()); }
BRIDGE(b_type_queue) { R32(c, (uint32_t)IOHIDQueueGetTypeID()); }
BRIDGE(b_type_transaction) { R32(c, (uint32_t)IOHIDTransactionGetTypeID()); }

/* macOS keeps mice and keyboards from programs without this permission; they get theirs from their events. */
static int may_listen(void)
{
    static int known = -1;
    if (known < 0) known = !iokit_refuses_devices() && IOHIDCheckAccess(kIOHIDRequestTypeListenEvent) == kIOHIDAccessTypeGranted;
    return known;
}

struct fed_element {
    uint32_t page, usage;
    IOHIDDeviceRef device;
    IOHIDElementRef element;
    uint64_t until;
};

struct value_listener {
    uint64_t id, opened;
    IOHIDManagerRef manager; /* or a device by itself; its end is the listener's too */
    IOHIDDeviceRef device;
    struct iokit_target *target;
    CFRunLoopRef loop;
    CFStringRef mode;
    int open;
    CFTypeRef filter;
    struct fed_element *found;
    unsigned nfound;
    IOHIDElementRef hears;
    struct value_listener *next;
};

static pthread_mutex_t listeners_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static struct value_listener *listeners;
static uint64_t listener_ids;
static uint32_t changes = 1; /* of what is open and which devices that means */

static void forget_elements(struct value_listener *l)
{
    for (unsigned k = 0; k < l->nfound; ++k) {
        if (l->found[k].element) CFRelease(l->found[k].element);
        if (l->found[k].device) CFRelease(l->found[k].device);
    }
    l->nfound = 0;
}

static void follow(struct value_listener *l, int on)
{
    if (l->open == on || (on && may_listen())) return;
    l->open = on;
    l->opened = ++listener_ids;
    ++changes;
    s32_hid_follow(on);
}

static void listened_ended(void *of, void *info)
{
    (void)info;
    struct value_listener *l = of;
    pthread_mutex_lock(&listeners_lock);
    struct value_listener **at = &listeners;
    while (*at != l) at = &(*at)->next;
    *at = l->next;
    follow(l, 0);
    forget_elements(l);
    if (l->filter) CFRelease(l->filter);
    if (l->loop) CFRelease(l->loop);
    if (l->mode) CFRelease(l->mode);
    pthread_mutex_unlock(&listeners_lock);
    free(l->found);
    free(l);
}

static void end_with(const void *listened, struct value_listener *l)
{
    static const void *key = &key;
    static CFAllocatorRef ending;
    if (!ending) {
        CFAllocatorContext context = {.deallocate = listened_ended};
        ending = CFAllocatorCreate(NULL, &context);
    }
    CFDataRef mark = CFDataCreateWithBytesNoCopy(NULL, (const UInt8 *)l, sizeof(*l), ending);
    objc_setAssociatedObject((id)(uintptr_t)listened, key, (id)(uintptr_t)mark, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    CFRelease(mark);
}

static struct value_listener *listener_of(IOHIDManagerRef m, IOHIDDeviceRef d)
{
    for (struct value_listener *l = listeners; l; l = l->next) {
        if (l->manager == m && l->device == d) return l;
    }
    struct value_listener *l = calloc(1, sizeof(*l));
    l->id = ++listener_ids;
    l->manager = m;
    l->device = d;
    l->next = listeners;
    listeners = l;
    end_with(m ? (const void *)m : (const void *)d, l);
    return l;
}

static struct value_listener *listener_for(IOHIDManagerRef m) { return listener_of(m, NULL); }

static void follow_manager(IOHIDManagerRef manager, int on)
{
    pthread_mutex_lock(&listeners_lock);
    follow(listener_for(manager), on);
    pthread_mutex_unlock(&listeners_lock);
}

static void put_on(struct value_listener *l, CFRunLoopRef loop, CFStringRef mode)
{
    if (loop) CFRetain(loop);
    if (mode) CFRetain(mode);
    if (l->loop) CFRelease(l->loop);
    if (l->mode) CFRelease(l->mode);
    l->loop = loop;
    l->mode = mode;
}

static void set_loop(IOHIDManagerRef manager, IOHIDDeviceRef device, CFRunLoopRef loop, CFStringRef mode)
{
    pthread_mutex_lock(&listeners_lock);
    put_on(listener_of(manager, device), loop, mode);
    pthread_mutex_unlock(&listeners_lock);
}

static int on_loop(IOHIDManagerRef manager, CFRunLoopRef loop, CFStringRef mode)
{
    pthread_mutex_lock(&listeners_lock);
    struct value_listener *l = listener_for(manager);
    int on = l->loop && CFEqual(l->loop, loop) && CFEqual(l->mode, mode);
    pthread_mutex_unlock(&listeners_lock);
    return on;
}

static void set_target(IOHIDManagerRef manager, IOHIDDeviceRef device, struct iokit_target *target)
{
    pthread_mutex_lock(&listeners_lock);
    listener_of(manager, device)->target = target;
    pthread_mutex_unlock(&listeners_lock);
}

static void set_filter(IOHIDManagerRef manager, IOHIDDeviceRef device, CFTypeRef filter)
{
    pthread_mutex_lock(&listeners_lock);
    struct value_listener *l = listener_of(manager, device);
    if (l->filter) CFRelease(l->filter);
    l->filter = filter ? CFRetain(filter) : NULL;
    forget_elements(l);
    pthread_mutex_unlock(&listeners_lock);
}

static IOHIDElementRef look_in(IOHIDDeviceRef device, CFDictionaryRef filter, uint32_t page, uint32_t usage)
{
    if (!s32_hid_fed_kind(device)) return NULL;
    CFArrayRef all = IOHIDDeviceCopyMatchingElements(device, filter, 0);
    IOHIDElementRef found = NULL;
    for (CFIndex k = 0; all && !found && k < CFArrayGetCount(all); ++k) {
        IOHIDElementRef e = (IOHIDElementRef)CFArrayGetValueAtIndex(all, k);
        if (IOHIDElementGetType(e) <= kIOHIDElementTypeInput_ScanCodes && IOHIDElementGetUsagePage(e) == page && IOHIDElementGetUsage(e) == usage)
            found = (IOHIDElementRef)CFRetain(e);
    }
    if (all) CFRelease(all);
    return found;
}

static IOHIDElementRef look_filtered(IOHIDDeviceRef device, CFTypeRef filter, uint32_t page, uint32_t usage)
{
    if (!filter || CFGetTypeID(filter) == CFDictionaryGetTypeID()) return look_in(device, filter, page, usage);
    IOHIDElementRef found = NULL;
    for (CFIndex k = 0; !found && k < CFArrayGetCount(filter); ++k) {
        CFTypeRef one = CFArrayGetValueAtIndex(filter, k);
        if (one && CFGetTypeID(one) == CFDictionaryGetTypeID()) found = look_in(device, one, page, usage);
    }
    return found;
}

/* a mouse or keyboard proper before other devices with buttons or keys in them */
static struct fed_element look_through(IOHIDManagerRef manager, CFTypeRef filter, uint32_t page, uint32_t usage)
{
    struct fed_element found = {page, usage, NULL, NULL, 0};
    CFSetRef devices = IOHIDManagerCopyDevices(manager);
    CFIndex n = devices ? CFSetGetCount(devices) : 0;
    const void **list = calloc((size_t)n + 1, sizeof(*list));
    if (n) CFSetGetValues(devices, list);
    for (CFIndex k = 0; k < 2 * n && !found.element; ++k) {
        IOHIDDeviceRef d = (IOHIDDeviceRef)list[k % n];
        if (s32_hid_made_for(d, page) != (k < n)) continue;
        found.element = look_filtered(d, filter, page, usage);
        if (found.element) found.device = (IOHIDDeviceRef)CFRetain(d);
    }
    free(list);
    if (devices) CFRelease(devices);
    return found;
}

static int has_device(IOHIDManagerRef manager, IOHIDDeviceRef d)
{
    CFSetRef devices = IOHIDManagerCopyDevices(manager);
    int has = devices && CFSetContainsValue(devices, d);
    if (devices) CFRelease(devices);
    return has;
}

/* As in IOKit, unscheduling or closing a manager takes its devices off the run loop too, and closing it closes them. */
static void stop_manager(IOHIDManagerRef manager, int close)
{
    pthread_mutex_lock(&listeners_lock);
    struct value_listener *whole = listener_for(manager);
    int scheduled = whole->loop != NULL, opened = close && whole->open;
    for (struct value_listener *l = scheduled || opened ? listeners : NULL; l; l = l->next) {
        if (l != whole && (!l->device || !has_device(manager, l->device))) continue;
        if (scheduled) put_on(l, NULL, NULL);
        if (opened) follow(l, 0);
    }
    pthread_mutex_unlock(&listeners_lock);
}

static IOHIDElementRef listened_element(struct value_listener *l, uint32_t page, uint32_t usage)
{
    enum { ASK_AGAIN = 1000000000 };
    uint64_t now = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    unsigned at = 0;
    while (at < l->nfound && (l->found[at].page != page || l->found[at].usage != usage)) ++at;
    if (at < l->nfound && l->found[at].device && !has_device(l->manager, l->found[at].device)) {
        forget_elements(l);
        at = 0;
    }
    if (at < l->nfound && (l->found[at].element || l->found[at].until > now)) return l->found[at].element;
    if (at == l->nfound) {
        struct fed_element *more = realloc(l->found, (at + 1) * sizeof(*more));
        if (!more) return NULL;
        l->found = more;
        ++l->nfound;
    }
    if (l->device) l->found[at] = (struct fed_element){page, usage, NULL, look_filtered(l->device, l->filter, page, usage), 0};
    else l->found[at] = look_through(l->manager, l->filter, page, usage);
    l->found[at].until = now + ASK_AGAIN;
    return l->found[at].element;
}

static void told(uint64_t id, int open, IOHIDValueRef value)
{
    pthread_mutex_lock(&listeners_lock);
    struct value_listener *l = listeners;
    while (l && l->id != id) l = l->next;
    struct iokit_target *target = l && l->loop && l->open >= open ? l->target : NULL;
    const void *sender = !target ? NULL : CFRetain(l->device ? (const void *)l->device : (const void *)l->manager);
    int managed = target && l->manager;
    pthread_mutex_unlock(&listeners_lock);
    if (!target) return;
    hid_value_callback(target, kIOReturnSuccess, (void *)(uintptr_t)sender, value);
    CFRelease(sender);
    if (managed) pads_manager_released(sender);
}

static void tell(struct value_listener *l, IOHIDElementRef element, int32_t value_now)
{
    IOHIDValueRef value = IOHIDValueCreateWithIntegerValue(NULL, element, mach_absolute_time(), value_now);
    uint64_t id = l->id;
    int open = l->open;
    CFRunLoopPerformBlock(l->loop, l->mode, ^{
        told(id, open, value);
        CFRelease(value);
    });
    CFRunLoopWakeUp(l->loop);
}

static int speaks_before(const struct value_listener *a, const struct value_listener *b, uint32_t page)
{
    int first = s32_hid_made_for(a->device, page), second = s32_hid_made_for(b->device, page);
    return first != second ? first : a->opened < b->opened;
}

/* Every manager hears of it. Of the devices a program has opened one by one, one speaks. */
void s32_iohid_feed(uint32_t page, uint32_t usage, int32_t value)
{
    pthread_mutex_lock(&listeners_lock);
    struct value_listener *speaker = NULL;
    for (struct value_listener *l = listeners; l; l = l->next)
        l->hears = l->open && l->target && l->loop ? listened_element(l, page, usage) : NULL;
    for (struct value_listener *l = listeners; l; l = l->next)
        if (l->hears && l->device && (!speaker || speaks_before(l, speaker, page))) speaker = l;
    for (struct value_listener *l = listeners; l; l = l->next) {
        if (l->hears && (!l->device || IOHIDDeviceGetService(l->device) == IOHIDDeviceGetService(speaker->device))) tell(l, l->hears, value);
    }
    pthread_mutex_unlock(&listeners_lock);
}

static const void *manager_properties_key = &manager_properties_key;

static CFMutableDictionaryRef manager_properties(IOHIDManagerRef manager, int create)
{
    CFMutableDictionaryRef d =
        (CFMutableDictionaryRef)(uintptr_t)objc_getAssociatedObject((id)(uintptr_t)manager, manager_properties_key);
    if (d || !create) return d;
    d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    objc_setAssociatedObject((id)(uintptr_t)manager, manager_properties_key, (id)(uintptr_t)d,
                             OBJC_ASSOCIATION_RETAIN);
    CFRelease(d);
    return d;
}

BRIDGE(b_IOHIDManagerCreate)
{
    IOOptionBits options = A(c, 1) & ~(IOOptionBits)kIOHIDManagerOptionUsePersistentProperties;
    RGIVE(c, IOHIDManagerCreate(kCFAllocatorDefault, options));
}

static const void *manager_open_key = &manager_open_key;

enum { OPEN_UNOPENED = 1u << 0, OPEN_PENDING = 1u << 1, OPEN_MATCHED = 1u << 2 };

static uint64_t open_state(IOHIDManagerRef manager)
{
    CFNumberRef n = (CFNumberRef)(uintptr_t)objc_getAssociatedObject((id)(uintptr_t)manager, manager_open_key);
    int64_t v = 0;
    if (n) CFNumberGetValue(n, kCFNumberSInt64Type, &v);
    return (uint64_t)v;
}

static void set_open_state(IOHIDManagerRef manager, uint32_t flags, IOOptionBits options)
{
    int64_t v = (int64_t)((uint64_t)options << 32 | flags);
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &v);
    objc_setAssociatedObject((id)(uintptr_t)manager, manager_open_key, (id)(uintptr_t)n, OBJC_ASSOCIATION_RETAIN);
    CFRelease(n);
}

/* The program's events serve mice and keyboards, and the runtime reads the pads it translates. If a manager has nothing else, the
   host's stays closed, so that macOS does not ask the person; finish_open looks again when there are other devices. */
static int served(IOHIDManagerRef manager, IOOptionBits *options)
{
    CFSetRef devices = IOHIDManagerCopyDevices(manager);
    CFIndex n = devices ? CFSetGetCount(devices) : 0, fed = 0, pads = 0;
    const void **list = calloc((size_t)n + 1, sizeof(*list));
    if (n) CFSetGetValues(devices, list);
    for (CFIndex k = 0; k < n; ++k) {
        IOHIDDeviceRef d = (IOHIDDeviceRef)list[k];
        *options = pads_open_options(d, *options);
        if (pads_replace(d)) ++pads;
        else if (!may_listen() && s32_hid_fed_kind(d)) ++fed;
    }
    free(list);
    if (devices) CFRelease(devices);
    return fed && fed + pads == n;
}

static IOReturn open_manager(IOHIDManagerRef manager, IOOptionBits options)
{
    IOOptionBits asked = options;
    follow_manager(manager, 1);
    if (!served(manager, &options)) return IOHIDManagerOpen(manager, options);
    set_open_state(manager, (uint32_t)open_state(manager) | OPEN_UNOPENED, asked);
    return kIOReturnSuccess;
}

static void finish_open(IOHIDManagerRef manager)
{
    uint64_t state = open_state(manager);
    if (!(state & OPEN_PENDING) && (!(state & OPEN_UNOPENED) || iokit_refuses_devices())) return;
    set_open_state(manager, (uint32_t)state & OPEN_MATCHED, 0);
    IOReturn result = open_manager(manager, (IOOptionBits)(state >> 32));
    if (result != kIOReturnSuccess) s32_debug("iohid: deferred IOHIDManagerOpen returned 0x%08x", (unsigned)result);
}

BRIDGE(b_IOHIDManagerOpen)
{
    IOHIDManagerRef m = MANAGER(0);
    uint64_t state = m ? open_state(m) : 0;
    if (m) pads_client_open(pads_manager(m), 1);
    if (!m) R32(c, (uint32_t)kIOReturnBadArgument);
    else if (iokit_refuses_devices()) {
        set_open_state(m, ((uint32_t)state & OPEN_MATCHED) | OPEN_UNOPENED, 0);
        follow_manager(m, 1);
        R32(c, (uint32_t)kIOReturnSuccess);
    } else if (!(state & OPEN_MATCHED)) {
        set_open_state(m, OPEN_PENDING, A(c, 1));
        R32(c, (uint32_t)kIOReturnSuccess);
    } else R32(c, (uint32_t)open_manager(m, A(c, 1)));
}

BRIDGE(b_IOHIDManagerClose)
{
    IOHIDManagerRef m = MANAGER(0);
    uint64_t state = m ? open_state(m) : 0;
    if (m) pads_client_open(pads_manager(m), 0);
    if (m) stop_manager(m, 1);
    if (state & (OPEN_UNOPENED | OPEN_PENDING)) {
        set_open_state(m, (uint32_t)state & OPEN_MATCHED, 0);
        IOHIDManagerClose(m, A(c, 1));
        R32(c, (uint32_t)kIOReturnSuccess);
        return;
    }
    R32(c, m ? (uint32_t)IOHIDManagerClose(m, A(c, 1)) : (uint32_t)kIOReturnBadArgument);
}

static void matched(IOHIDManagerRef manager)
{
    uint64_t state = open_state(manager);
    set_open_state(manager, (uint32_t)state | OPEN_MATCHED, (IOOptionBits)(state >> 32));
    pthread_mutex_lock(&listeners_lock);
    ++changes;
    pthread_mutex_unlock(&listeners_lock);
    finish_open(manager);
}

BRIDGE(b_IOHIDManagerGetProperty)
{
    IOHIDManagerRef m = MANAGER(0);
    CFStringRef key = object(c, 1);
    RCF(c, m && key ? IOHIDManagerGetProperty(m, key) : NULL);
}

BRIDGE(b_IOHIDManagerSetProperty)
{
    IOHIDManagerRef m = MANAGER(0);
    CFStringRef key = object(c, 1);
    CFTypeRef value = object(c, 2);
    Boolean ok = m && key && value ? IOHIDManagerSetProperty(m, key, value) : false;
    if (ok) CFDictionarySetValue(manager_properties(m, 1), key, value);
    RBOOL(c, ok);
}

BRIDGE(b_IOHIDManagerSaveToPropertyDomain)
{
    IOHIDManagerRef m = MANAGER(0);
    CFStringRef application = object(c, 1), user = object(c, 2), host = object(c, 3);
    CFDictionaryRef properties = m ? manager_properties(m, 0) : NULL;
    if (!properties || !application || !user || !host) return;
    CFIndex count = CFDictionaryGetCount(properties);
    const void **keys = calloc((size_t)(count ? count : 1), 2 * sizeof(void *));
    if (!keys) return;
    const void **values = keys + (count ? count : 1);
    CFDictionaryGetKeysAndValues(properties, keys, values);
    for (CFIndex k = 0; k < count; ++k) s32_prefs_set_value(keys[k], values[k], application, user, host);
    s32_prefs_synchronize(application, user, host);
    free(keys);
}

BRIDGE(b_IOHIDManagerCopyDevices)
{
    IOHIDManagerRef m = MANAGER(0);
    if (!m) {
        R32(c, 0);
        return;
    }
    finish_open(m);
    struct pad_client *client = pads_manager(m);
    CFSetRef host = IOHIDManagerCopyDevices(m);
    RGIVE(c, pads_copy_devices(client, host));
    if (host) CFRelease(host);
}

BRIDGE(b_IOHIDManagerSetDeviceMatching)
{
    IOHIDManagerRef m = MANAGER(0);
    if (!m) return;
    const void *match = object(c, 1);
    IOHIDManagerSetDeviceMatching(m, match);
    CFArrayRef list = match ? CFArrayCreate(NULL, &match, 1, &kCFTypeArrayCallBacks) : NULL;
    pads_client_match(pads_manager(m), list);
    if (list) CFRelease(list);
    matched(m);
}

BRIDGE(b_IOHIDManagerSetDeviceMatchingMultiple)
{
    IOHIDManagerRef m = MANAGER(0);
    if (!m) return;
    CFArrayRef list = cf_array_of_objects(object(c, 1));
    IOHIDManagerSetDeviceMatchingMultiple(m, list);
    pads_client_match(pads_manager(m), list);
    if (list) CFRelease(list);
    matched(m);
}

BRIDGE(b_IOHIDManagerSetInputValueMatching)
{
    IOHIDManagerRef m = MANAGER(0);
    if (!m) return;
    const void *match = object(c, 1);
    IOHIDManagerSetInputValueMatching(m, match);
    set_filter(m, NULL, match);
    CFArrayRef list = match ? CFArrayCreate(NULL, &match, 1, &kCFTypeArrayCallBacks) : NULL;
    pads_client_match_values(pads_manager(m), list);
    if (list) CFRelease(list);
}

BRIDGE(b_IOHIDManagerSetInputValueMatchingMultiple)
{
    IOHIDManagerRef m = MANAGER(0);
    if (!m) return;
    CFArrayRef list = cf_array_of_objects(object(c, 1));
    IOHIDManagerSetInputValueMatchingMultiple(m, list);
    set_filter(m, NULL, list);
    pads_client_match_values(pads_manager(m), list);
    if (list) CFRelease(list);
}

static IOHIDElementRef keyboard_element(IOHIDManagerRef m, uint32_t usage)
{
    CFSetRef devices = IOHIDManagerCopyDevices(m);
    if (!devices) return NULL;
    CFIndex n = CFSetGetCount(devices);
    const void **list = calloc((size_t)n + 1, sizeof(*list));
    CFSetGetValues(devices, list);
    int page = kHIDPage_KeyboardOrKeypad, use = (int)usage;
    CFNumberRef page_number = CFNumberCreate(NULL, kCFNumberIntType, &page), use_number = CFNumberCreate(NULL, kCFNumberIntType, &use);
    const void *keys[2] = {CFSTR(kIOHIDElementUsagePageKey), CFSTR(kIOHIDElementUsageKey)};
    const void *values[2] = {page_number, use_number};
    CFDictionaryRef match = CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    IOHIDElementRef found = NULL;
    for (CFIndex k = 0; k < n && !found; ++k) {
        CFArrayRef elements = IOHIDDeviceCopyMatchingElements((IOHIDDeviceRef)list[k], match, 0);
        if (elements && CFArrayGetCount(elements)) found = (IOHIDElementRef)CFRetain(CFArrayGetValueAtIndex(elements, 0));
        if (elements) CFRelease(elements);
    }
    CFRelease(match);
    CFRelease(page_number);
    CFRelease(use_number);
    free(list);
    CFRelease(devices);
    return found;
}

int s32_iohid_key(uint32_t usage, int down)
{
    int delivered = 0;
    pthread_mutex_lock(&listeners_lock);
    for (struct value_listener *l = listeners; l; l = l->next) {
        if (!l->target || !l->loop) continue;
        IOHIDElementRef element = l->device ? look_in(l->device, NULL, kHIDPage_KeyboardOrKeypad, usage) : keyboard_element(l->manager, usage);
        if (!element) continue;
        tell(l, element, down ? 1 : 0);
        CFRelease(element);
        ++delivered;
    }
    pthread_mutex_unlock(&listeners_lock);
    return delivered;
}

BRIDGE(b_IOHIDManagerScheduleWithRunLoop)
{
    IOHIDManagerRef m = MANAGER(0);
    CFRunLoopRef loop = (CFRunLoopRef)object(c, 1);
    CFStringRef mode = object(c, 2);
    if (m) finish_open(m);
    if (m && loop && mode) {
        IOHIDManagerScheduleWithRunLoop(m, loop, mode);
        set_loop(m, NULL, loop, mode);
        pads_client_schedule(pads_manager(m), loop, mode, 1);
    }
}

BRIDGE(b_IOHIDManagerUnscheduleFromRunLoop)
{
    IOHIDManagerRef m = MANAGER(0);
    CFRunLoopRef loop = (CFRunLoopRef)object(c, 1);
    CFStringRef mode = object(c, 2);
    if (m && loop && mode) {
        IOHIDManagerUnscheduleFromRunLoop(m, loop, mode);
        if (on_loop(m, loop, mode)) stop_manager(m, 0);
        pads_client_schedule(pads_manager(m), loop, mode, 0);
    }
}

BRIDGE(b_IOHIDManagerRegisterDeviceMatchingCallback)
{
    IOHIDManagerRef m = MANAGER(0);
    struct iokit_target *t = target_arg(c, 1);
    if (m) IOHIDManagerRegisterDeviceMatchingCallback(m, CALLBACK_OR_NULL(t, manager_device_callback), t);
    if (m) pads_client_callback(pads_manager(m), PAD_FOUND, t);
}

BRIDGE(b_IOHIDManagerRegisterDeviceRemovalCallback)
{
    IOHIDManagerRef m = MANAGER(0);
    struct iokit_target *t = target_arg(c, 1);
    if (m) IOHIDManagerRegisterDeviceRemovalCallback(m, CALLBACK_OR_NULL(t, manager_device_callback), t);
    if (m) pads_client_callback(pads_manager(m), PAD_LOST, t);
}

BRIDGE(b_IOHIDManagerRegisterInputValueCallback)
{
    IOHIDManagerRef m = MANAGER(0);
    struct iokit_target *t = target_arg(c, 1);
    if (!m) return;
    IOHIDManagerRegisterInputValueCallback(m, CALLBACK_OR_NULL(t, manager_value_callback), t);
    set_target(m, NULL, t);
    pads_client_callback(pads_manager(m), PAD_VALUE, t);
}

BRIDGE(b_IOHIDManagerRegisterInputReportCallback)
{
    IOHIDManagerRef m = MANAGER(0);
    struct iokit_target *t = target_arg(c, 1);
    if (m) IOHIDManagerRegisterInputReportCallback(m, CALLBACK_OR_NULL(t, manager_report_callback), t);
    if (m) pads_client_callback(pads_manager(m), PAD_REPORT, t);
}

BRIDGE(b_IOHIDDeviceCreate)
{
    if (A(c, 1) && iokit_refuses_devices()) {
        R32(c, 0);
        return;
    }
    RGIVE(c, IOHIDDeviceCreate(kCFAllocatorDefault, A(c, 1)));
}

BRIDGE(b_IOHIDDeviceGetService)
{
    if (PAD(0)) {
        R32(c, 0);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    R32(c, d ? IOHIDDeviceGetService(d) : 0);
}

static int follow_device(IOHIDDeviceRef d, int on)
{
    pthread_mutex_lock(&listeners_lock);
    struct value_listener *l = listener_of(NULL, d);
    int was = l->open;
    follow(l, on);
    pthread_mutex_unlock(&listeners_lock);
    return was;
}

static int followed(IOHIDDeviceRef d)
{
    static const void *key = &key;
    if (may_listen() || !s32_hid_fed_kind(d)) return 0;
    pthread_mutex_lock(&listeners_lock);
    CFNumberRef known = (CFNumberRef)(uintptr_t)objc_getAssociatedObject((id)(uintptr_t)d, key);
    int64_t v = 0;
    if (known) CFNumberGetValue(known, kCFNumberSInt64Type, &v);
    if (v >> 1 != changes) {
        int found = 0;
        for (struct value_listener *l = listeners; l && !found; l = l->next) found = l->open && (l->device ? l->device == d : has_device(l->manager, d));
        v = (int64_t)changes << 1 | found;
        CFNumberRef n = CFNumberCreate(NULL, kCFNumberSInt64Type, &v);
        objc_setAssociatedObject((id)(uintptr_t)d, key, (id)(uintptr_t)n, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        CFRelease(n);
    }
    pthread_mutex_unlock(&listeners_lock);
    return (int)(v & 1);
}

/* the same value until there is a new one, as the host does it */
static uint32_t fed_value(IOHIDElementRef e)
{
    static const void *key = &key;
    uint64_t time = 0;
    int32_t now = s32_hid_state(IOHIDElementGetUsagePage(e), IOHIDElementGetUsage(e), &time);
    pthread_mutex_lock(&listeners_lock);
    IOHIDValueRef value = (IOHIDValueRef)(uintptr_t)objc_getAssociatedObject((id)(uintptr_t)e, key);
    if (!value || IOHIDValueGetTimeStamp(value) != time || IOHIDValueGetIntegerValue(value) != now) {
        value = IOHIDValueCreateWithIntegerValue(NULL, e, time, now);
        objc_setAssociatedObject((id)(uintptr_t)e, key, (id)(uintptr_t)value, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        CFRelease(value);
    }
    uint32_t guest = cf_out(value);
    pthread_mutex_unlock(&listeners_lock);
    return guest;
}

BRIDGE(b_IOHIDDeviceOpen)
{
    if (PAD(0)) {
        pads_client_open(PAD_CLIENT(0), 1);
        R32(c, (uint32_t)kIOReturnSuccess);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    if (!d) R32(c, (uint32_t)kIOReturnBadArgument);
    else if (!may_listen() && s32_hid_fed_kind(d)) {
        follow_device(d, 1);
        R32(c, (uint32_t)kIOReturnSuccess);
    } else if (iokit_refuses_devices()) R32(c, (uint32_t)kIOReturnNotPermitted);
    else R32(c, (uint32_t)IOHIDDeviceOpen(d, pads_open_options(d, A(c, 1))));
}

BRIDGE(b_IOHIDDeviceClose)
{
    if (PAD(0)) {
        pads_client_open(PAD_CLIENT(0), 0);
        R32(c, (uint32_t)kIOReturnSuccess);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    if (d && follow_device(d, 0)) {
        R32(c, (uint32_t)kIOReturnSuccess);
        return;
    }
    R32(c, d ? (uint32_t)IOHIDDeviceClose(d, A(c, 1)) : (uint32_t)kIOReturnBadArgument);
}

BRIDGE(b_IOHIDDeviceConformsTo)
{
    if (PAD(0)) {
        RBOOL(c, pad_conforms(PAD(0), A(c, 1), A(c, 2)));
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    RBOOL(c, d && IOHIDDeviceConformsTo(d, A(c, 1), A(c, 2)));
}

BRIDGE(b_IOHIDDeviceGetProperty)
{
    if (PAD(0)) {
        RCF(c, A(c, 1) ? pad_property(PAD(0), object(c, 1)) : NULL);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    CFStringRef key = object(c, 1);
    RCF(c, d && key ? IOHIDDeviceGetProperty(d, key) : NULL);
}

BRIDGE(b_IOHIDDeviceSetProperty)
{
    if (PAD(0)) {
        int ok = object(c, 1) && object(c, 2);
        if (ok) pad_set_property(PAD(0), object(c, 1), object(c, 2));
        RBOOL(c, ok);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    CFStringRef key = object(c, 1);
    CFTypeRef value = object(c, 2);
    RBOOL(c, d && key && IOHIDDeviceSetProperty(d, key, value));
}

BRIDGE(b_IOHIDDeviceCopyMatchingElements)
{
    if (PAD(0)) {
        RGIVE(c, pad_copy_elements(PAD(0), object(c, 1)));
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    RGIVE(c, d ? IOHIDDeviceCopyMatchingElements(d, object(c, 1), A(c, 2)) : NULL);
}

BRIDGE(b_IOHIDDeviceScheduleWithRunLoop)
{
    IOHIDDeviceRef d = DEVICE(0);
    CFRunLoopRef loop = (CFRunLoopRef)object(c, 1);
    CFStringRef mode = object(c, 2);
    if (d && loop && mode) {
        IOHIDDeviceScheduleWithRunLoop(d, loop, mode);
        set_loop(NULL, d, loop, mode);
    } else if (PAD(0) && loop && mode) pads_client_schedule(PAD_CLIENT(0), loop, mode, 1);
}

BRIDGE(b_IOHIDDeviceUnscheduleFromRunLoop)
{
    IOHIDDeviceRef d = DEVICE(0);
    CFRunLoopRef loop = (CFRunLoopRef)object(c, 1);
    CFStringRef mode = object(c, 2);
    if (d && loop && mode) {
        IOHIDDeviceUnscheduleFromRunLoop(d, loop, mode);
        set_loop(NULL, d, NULL, NULL);
    } else if (PAD(0) && loop && mode) pads_client_schedule(PAD_CLIENT(0), loop, mode, 0);
}

BRIDGE(b_IOHIDDeviceRegisterRemovalCallback)
{
    IOHIDDeviceRef d = DEVICE(0);
    struct iokit_target *t = target_arg(c, 1);
    if (d) IOHIDDeviceRegisterRemovalCallback(d, CALLBACK_OR_NULL(t, hid_callback), t);
    else if (PAD(0)) pads_client_callback(PAD_CLIENT(0), PAD_LOST, t);
}

BRIDGE(b_IOHIDDeviceRegisterInputValueCallback)
{
    IOHIDDeviceRef d = DEVICE(0);
    struct iokit_target *t = target_arg(c, 1);
    if (PAD(0)) pads_client_callback(PAD_CLIENT(0), PAD_VALUE, t);
    if (!d) return;
    IOHIDDeviceRegisterInputValueCallback(d, CALLBACK_OR_NULL(t, hid_value_callback), t);
    set_target(NULL, d, t);
}

BRIDGE(b_IOHIDDeviceRegisterInputReportCallback)
{
    IOHIDDeviceRef d = DEVICE(0);
    struct iokit_target *t = target_arg(c, 3);
    if (d) IOHIDDeviceRegisterInputReportCallback(d, AP(c, 1), index_arg(c, 2), CALLBACK_OR_NULL(t, hid_report_callback), t);
    else if (PAD(0)) {
        pads_client_buffer(PAD_CLIENT(0), A(c, 1), index_arg(c, 2));
        pads_client_callback(PAD_CLIENT(0), PAD_REPORT, t);
    }
}

BRIDGE(b_IOHIDDeviceSetInputValueMatching)
{
    IOHIDDeviceRef d = DEVICE(0);
    const void *match = object(c, 1);
    if (d) {
        IOHIDDeviceSetInputValueMatching(d, match);
        set_filter(NULL, d, match);
    } else if (PAD(0)) {
        CFArrayRef list = match ? CFArrayCreate(NULL, &match, 1, &kCFTypeArrayCallBacks) : NULL;
        pads_client_match_values(PAD_CLIENT(0), list);
        if (list) CFRelease(list);
    }
}

BRIDGE(b_IOHIDDeviceSetInputValueMatchingMultiple)
{
    IOHIDDeviceRef d = DEVICE(0);
    if (!d && !PAD(0)) return;
    CFArrayRef list = cf_array_of_objects(object(c, 1));
    if (d) {
        IOHIDDeviceSetInputValueMatchingMultiple(d, list);
        set_filter(NULL, d, list);
    } else pads_client_match_values(PAD_CLIENT(0), list);
    if (list) CFRelease(list);
}

BRIDGE(b_IOHIDDeviceSetValue)
{
    if (PAD(0)) {
        R32(c, (uint32_t)kIOReturnUnsupported);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    IOHIDElementRef e = ELEMENT(1);
    IOHIDValueRef v = VALUE(2);
    R32(c, d && e && v ? (uint32_t)IOHIDDeviceSetValue(d, e, v) : (uint32_t)kIOReturnBadArgument);
}

BRIDGE(b_IOHIDDeviceSetValueMultiple)
{
    if (PAD(0)) {
        R32(c, (uint32_t)kIOReturnUnsupported);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    CFDictionaryRef multiple = object(c, 1);
    R32(c, d && multiple ? (uint32_t)IOHIDDeviceSetValueMultiple(d, multiple) : (uint32_t)kIOReturnBadArgument);
}

BRIDGE(b_IOHIDDeviceSetValueWithCallback)
{
    if (PAD(0)) {
        R32(c, (uint32_t)kIOReturnUnsupported);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    IOHIDElementRef e = ELEMENT(1);
    IOHIDValueRef v = VALUE(2);
    struct iokit_target *t = target_arg(c, 5);
    R32(c, d && e && v ? (uint32_t)IOHIDDeviceSetValueWithCallback(d, e, v, AD(c, 3), CALLBACK_OR_NULL(t, hid_value_callback), t)
                       : (uint32_t)kIOReturnBadArgument);
}

BRIDGE(b_IOHIDDeviceSetValueMultipleWithCallback)
{
    if (PAD(0)) {
        R32(c, (uint32_t)kIOReturnUnsupported);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    CFDictionaryRef multiple = object(c, 1);
    struct iokit_target *t = target_arg(c, 4);
    R32(c, d && multiple ? (uint32_t)IOHIDDeviceSetValueMultipleWithCallback(d, multiple, AD(c, 2),
                                                                             CALLBACK_OR_NULL(t, hid_multiple_callback), t)
                         : (uint32_t)kIOReturnBadArgument);
}

static void get_pad_value(struct gcall *c)
{
    const void *value = PAD_ELEMENT(1) && A(c, 2) ? pad_current_value(PAD(0), PAD_ELEMENT(1)) : NULL;
    if (value) gw32(A(c, 2), cf_out(value));
    R32(c, (uint32_t)(value ? kIOReturnSuccess : kIOReturnBadArgument));
}

BRIDGE(b_IOHIDDeviceGetValue)
{
    if (PAD(0)) {
        get_pad_value(c);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    IOHIDElementRef e = ELEMENT(1);
    IOHIDValueRef value = NULL;
    if (!d || !e || !A(c, 2)) {
        R32(c, (uint32_t)kIOReturnBadArgument);
        return;
    }
    IOReturn r = IOHIDDeviceGetValue(d, e, &value);
    if (r != kIOReturnSuccess && followed(d)) {
        gw32(A(c, 2), fed_value(e));
        R32(c, (uint32_t)kIOReturnSuccess);
        return;
    }
    if (r == kIOReturnSuccess) gw32(A(c, 2), cf_out(value));
    R32(c, (uint32_t)r);
}

BRIDGE(b_IOHIDDeviceGetValueWithCallback)
{
    if (PAD(0)) {
        get_pad_value(c);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    IOHIDElementRef e = ELEMENT(1);
    if (!d || !e || !A(c, 2)) {
        R32(c, (uint32_t)kIOReturnBadArgument);
        return;
    }
    IOHIDValueRef value = NULL;
    IOReturn r;
    if (!A(c, 5)) {
        r = IOHIDDeviceGetValueWithCallback(d, e, &value, AD(c, 3), NULL, NULL);
    } else {
        struct hid_once *o = once_new(c, 5);
        if (!o) {
            R32(c, (uint32_t)kIOReturnNoMemory);
            return;
        }
        r = IOHIDDeviceGetValueWithCallback(d, e, &o->value, AD(c, 3), once_value, o);
        value = __atomic_load_n(&o->value, __ATOMIC_ACQUIRE);
        once_finish(o, r);
    }
    if (r == kIOReturnSuccess && value) gw32(A(c, 2), cf_out(value));
    R32(c, (uint32_t)r);
}

BRIDGE(b_IOHIDDeviceCopyValueMultiple)
{
    if (PAD(0)) {
        R32(c, (uint32_t)kIOReturnUnsupported);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    CFDictionaryRef multiple = NULL;
    if (!d) {
        R32(c, (uint32_t)kIOReturnBadArgument);
        return;
    }
    CFArrayRef list = cf_array_of_objects(object(c, 1));
    IOReturn r = IOHIDDeviceCopyValueMultiple(d, list, A(c, 2) ? &multiple : NULL);
    if (list) CFRelease(list);
    if (r == kIOReturnSuccess && A(c, 2)) gw32(A(c, 2), multiple ? cf_give(multiple) : 0);
    R32(c, (uint32_t)r);
}

BRIDGE(b_IOHIDDeviceCopyValueMultipleWithCallback)
{
    if (PAD(0)) {
        R32(c, (uint32_t)kIOReturnUnsupported);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    if (!d) {
        R32(c, (uint32_t)kIOReturnBadArgument);
        return;
    }
    CFDictionaryRef multiple = NULL;
    IOReturn r;
    if (!A(c, 5)) {
        r = IOHIDDeviceCopyValueMultipleWithCallback(d, object(c, 1), A(c, 2) ? &multiple : NULL, AD(c, 3), NULL, NULL);
    } else {
        struct hid_once *o = once_new(c, 5);
        if (!o) {
            R32(c, (uint32_t)kIOReturnNoMemory);
            return;
        }
        r = IOHIDDeviceCopyValueMultipleWithCallback(d, object(c, 1), A(c, 2) ? &o->multiple : NULL, AD(c, 3),
                                                     once_multiple, o);
        multiple = __atomic_load_n(&o->multiple, __ATOMIC_ACQUIRE);
        once_finish(o, r);
    }
    if (r == kIOReturnSuccess && A(c, 2) && multiple) gw32(A(c, 2), cf_give(multiple));
    R32(c, (uint32_t)r);
}

BRIDGE(b_IOHIDDeviceSetReport)
{
    if (PAD(0)) {
        R32(c, (uint32_t)kIOReturnUnsupported);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    R32(c, d ? (uint32_t)IOHIDDeviceSetReport(d, A(c, 1), index_arg(c, 2), AP(c, 3), index_arg(c, 4))
             : (uint32_t)kIOReturnBadArgument);
}

BRIDGE(b_IOHIDDeviceSetReportWithCallback)
{
    if (PAD(0)) {
        R32(c, (uint32_t)kIOReturnUnsupported);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    struct iokit_target *t = target_arg(c, 7);
    R32(c, d ? (uint32_t)IOHIDDeviceSetReportWithCallback(d, A(c, 1), index_arg(c, 2), AP(c, 3), index_arg(c, 4), AD(c, 5),
                                                          CALLBACK_OR_NULL(t, hid_report_callback), t)
             : (uint32_t)kIOReturnBadArgument);
}

BRIDGE(b_IOHIDDeviceGetReport)
{
    if (PAD(0) && A(c, 3) && A(c, 4)) {
        CFIndex length = (int32_t)gr32(A(c, 4));
        IOReturn r = pad_get_report(PAD(0), A(c, 1), A(c, 2), AP(c, 3), &length);
        gw32(A(c, 4), (uint32_t)length);
        R32(c, (uint32_t)r);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    if (!d || !A(c, 4)) {
        R32(c, (uint32_t)kIOReturnBadArgument);
        return;
    }
    CFIndex length = (int32_t)gr32(A(c, 4));
    IOReturn r = IOHIDDeviceGetReport(d, A(c, 1), index_arg(c, 2), AP(c, 3), &length);
    gw32(A(c, 4), (uint32_t)length);
    R32(c, (uint32_t)r);
}

BRIDGE(b_IOHIDDeviceGetReportWithCallback)
{
    if (PAD(0)) {
        R32(c, (uint32_t)kIOReturnUnsupported);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    if (!d || !A(c, 4)) {
        R32(c, (uint32_t)kIOReturnBadArgument);
        return;
    }
    CFIndex length = (int32_t)gr32(A(c, 4));
    IOReturn r;
    if (!A(c, 7)) {
        r = IOHIDDeviceGetReport(d, A(c, 1), index_arg(c, 2), AP(c, 3), &length);
    } else {
        struct hid_once *o = once_new(c, 7);
        if (!o) {
            R32(c, (uint32_t)kIOReturnNoMemory);
            return;
        }
        o->length = length;
        r = IOHIDDeviceGetReportWithCallback(d, A(c, 1), index_arg(c, 2), AP(c, 3), &o->length, AD(c, 5), once_report, o);
        length = __atomic_load_n(&o->length, __ATOMIC_ACQUIRE);
        once_finish(o, r);
    }
    gw32(A(c, 4), (uint32_t)length);
    R32(c, (uint32_t)r);
}

#define ELEMENT_WORD(name, call, of_pad)                                                                                    \
    BRIDGE(name)                                                                                                       \
    {                                                                                                                  \
        IOHIDElementRef e = ELEMENT(0);                                                                                \
        const struct pad_element *p = e ? NULL : pad_element_info(PAD_ELEMENT(0));                                     \
        R32(c, e ? (uint32_t)call(e) : p ? (uint32_t)(of_pad) : 0);                                                    \
    }

#define ELEMENT_BOOL(name, call, of_pad)                                                                                    \
    BRIDGE(name)                                                                                                       \
    {                                                                                                                  \
        IOHIDElementRef e = ELEMENT(0);                                                                                \
        const struct pad_element *p = e ? NULL : pad_element_info(PAD_ELEMENT(0));                                     \
        RBOOL(c, e ? call(e) : p ? (of_pad) : 0);                                                                      \
    }

#define ELEMENT_OBJECT(name, call, of_pad)                                                                                  \
    BRIDGE(name)                                                                                                       \
    {                                                                                                                  \
        IOHIDElementRef e = ELEMENT(0);                                                                                \
        const void *p = e ? NULL : PAD_ELEMENT(0);                                                                     \
        RCF(c, e ? call(e) : p ? (of_pad) : NULL);                                                                     \
    }

ELEMENT_WORD(b_IOHIDElementGetCookie, IOHIDElementGetCookie, p->cookie)
ELEMENT_WORD(b_IOHIDElementGetType, IOHIDElementGetType, p->type)
ELEMENT_WORD(b_IOHIDElementGetCollectionType, IOHIDElementGetCollectionType, p->collection)
ELEMENT_WORD(b_IOHIDElementGetUsagePage, IOHIDElementGetUsagePage, p->page)
ELEMENT_WORD(b_IOHIDElementGetUsage, IOHIDElementGetUsage, p->usage)
ELEMENT_WORD(b_IOHIDElementGetUnit, IOHIDElementGetUnit, p->unit)
ELEMENT_WORD(b_IOHIDElementGetUnitExponent, IOHIDElementGetUnitExponent, p->unit_exponent)
ELEMENT_WORD(b_IOHIDElementGetReportID, IOHIDElementGetReportID, p->report)
ELEMENT_WORD(b_IOHIDElementGetReportSize, IOHIDElementGetReportSize, p->size * p->count)
ELEMENT_WORD(b_IOHIDElementGetReportCount, IOHIDElementGetReportCount, p->count)
ELEMENT_WORD(b_IOHIDElementGetLogicalMin, IOHIDElementGetLogicalMin, p->logical_min)
ELEMENT_WORD(b_IOHIDElementGetLogicalMax, IOHIDElementGetLogicalMax, p->logical_max)
ELEMENT_WORD(b_IOHIDElementGetPhysicalMin, IOHIDElementGetPhysicalMin, p->physical_min)
ELEMENT_WORD(b_IOHIDElementGetPhysicalMax, IOHIDElementGetPhysicalMax, p->physical_max)
ELEMENT_BOOL(b_IOHIDElementIsVirtual, IOHIDElementIsVirtual, 0)
ELEMENT_BOOL(b_IOHIDElementIsRelative, IOHIDElementIsRelative, p->flags >> 2 & 1)
ELEMENT_BOOL(b_IOHIDElementIsWrapping, IOHIDElementIsWrapping, p->flags >> 3 & 1)
ELEMENT_BOOL(b_IOHIDElementIsArray, IOHIDElementIsArray, 0)
ELEMENT_BOOL(b_IOHIDElementIsNonLinear, IOHIDElementIsNonLinear, p->flags >> 4 & 1)
ELEMENT_BOOL(b_IOHIDElementHasPreferredState, IOHIDElementHasPreferredState, !(p->flags >> 5 & 1))
ELEMENT_BOOL(b_IOHIDElementHasNullState, IOHIDElementHasNullState, p->flags >> 6 & 1)
ELEMENT_OBJECT(b_IOHIDElementGetName, IOHIDElementGetName, NULL)
ELEMENT_OBJECT(b_IOHIDElementGetDevice, IOHIDElementGetDevice, pad_element_device(p))
ELEMENT_OBJECT(b_IOHIDElementGetParent, IOHIDElementGetParent, pad_element_parent(p))
ELEMENT_OBJECT(b_IOHIDElementGetChildren, IOHIDElementGetChildren, pad_element_children(p))

BRIDGE(b_IOHIDElementCreateWithDictionary)
{
    CFDictionaryRef d = object(c, 1);
    RGIVE(c, d ? IOHIDElementCreateWithDictionary(kCFAllocatorDefault, d) : NULL);
}

BRIDGE(b_IOHIDElementCopyAttached)
{
    IOHIDElementRef e = ELEMENT(0);
    RGIVE(c, e ? IOHIDElementCopyAttached(e) : NULL);
}

BRIDGE(b_IOHIDElementAttach)
{
    IOHIDElementRef e = ELEMENT(0), other = ELEMENT(1);
    if (e && other) IOHIDElementAttach(e, other);
}

BRIDGE(b_IOHIDElementDetach)
{
    IOHIDElementRef e = ELEMENT(0), other = ELEMENT(1);
    if (e && other) IOHIDElementDetach(e, other);
}

BRIDGE(b_IOHIDElementGetProperty)
{
    const void *p = PAD_ELEMENT(0);
    if (p) {
        RCF(c, A(c, 1) ? pad_element_property(p, object(c, 1)) : NULL);
        return;
    }
    IOHIDElementRef e = ELEMENT(0);
    CFStringRef key = object(c, 1);
    RCF(c, e && key ? IOHIDElementGetProperty(e, key) : NULL);
}

BRIDGE(b_IOHIDElementSetProperty)
{
    const void *p = PAD_ELEMENT(0);
    if (p) {
        int ok = object(c, 1) && object(c, 2);
        if (ok) pad_element_set_property(p, object(c, 1), object(c, 2));
        RBOOL(c, ok);
        return;
    }
    IOHIDElementRef e = ELEMENT(0);
    CFStringRef key = object(c, 1);
    CFTypeRef value = object(c, 2);
    RBOOL(c, e && key && value && IOHIDElementSetProperty(e, key, value));
}

BRIDGE(b_IOHIDValueCreateWithIntegerValue)
{
    if (PAD_ELEMENT(1)) {
        RGIVE(c, pad_value_create_integer(PAD_ELEMENT(1), s32_time_to_host((uint64_t)AQ(c, 2)), (int32_t)A(c, 4)));
        return;
    }
    IOHIDElementRef e = ELEMENT(1);
    RGIVE(c, e ? IOHIDValueCreateWithIntegerValue(kCFAllocatorDefault, e, s32_time_to_host((uint64_t)AQ(c, 2)), index_arg(c, 4)) : NULL);
}

BRIDGE(b_IOHIDValueCreateWithBytes)
{
    if (PAD_ELEMENT(1)) {
        RGIVE(c, A(c, 4) && index_arg(c, 5) > 0
                     ? pad_value_create(PAD_ELEMENT(1), s32_time_to_host((uint64_t)AQ(c, 2)), AP(c, 4), index_arg(c, 5)) : NULL);
        return;
    }
    IOHIDElementRef e = ELEMENT(1);
    CFIndex length = index_arg(c, 5);
    RGIVE(c, e && (A(c, 4) || !length) && length >= 0
                 ? IOHIDValueCreateWithBytes(kCFAllocatorDefault, e, s32_time_to_host((uint64_t)AQ(c, 2)), AP(c, 4), length)
                 : NULL);
}

BRIDGE(b_IOHIDValueCreateWithBytesNoCopy)
{
    if (PAD_ELEMENT(1)) {
        RGIVE(c, A(c, 4) && index_arg(c, 5) > 0
                     ? pad_value_create(PAD_ELEMENT(1), s32_time_to_host((uint64_t)AQ(c, 2)), AP(c, 4), index_arg(c, 5)) : NULL);
        return;
    }
    IOHIDElementRef e = ELEMENT(1);
    CFIndex length = index_arg(c, 5);
    RGIVE(c, e && (A(c, 4) || !length) && length >= 0
                 ? IOHIDValueCreateWithBytesNoCopy(kCFAllocatorDefault, e, s32_time_to_host((uint64_t)AQ(c, 2)), AP(c, 4), length)
                 : NULL);
}

int s32_hid_command_tab(uint32_t value)
{
    const void *object = value ? s32_cf_from_guest(value) : NULL;
    if (!object || CFGetTypeID(object) != IOHIDValueGetTypeID()) return 0;
    IOHIDElementRef e = IOHIDValueGetElement((IOHIDValueRef)object);
    return e && IOHIDElementGetUsagePage(e) == kHIDPage_KeyboardOrKeypad && IOHIDElementGetUsage(e) == kHIDUsage_KeyboardTab &&
           IOHIDValueGetIntegerValue((IOHIDValueRef)object) &&
           (CGEventSourceFlagsState(kCGEventSourceStateCombinedSessionState) & kCGEventFlagMaskCommand);
}

BRIDGE(b_IOHIDValueGetElement)
{
    IOHIDValueRef v = VALUE(0);
    const void *p = v ? NULL : PAD_VALUE_ARG(0);
    RCF(c, v ? (const void *)IOHIDValueGetElement(v) : p ? pad_value_element(p) : NULL);
}

BRIDGE(b_IOHIDValueGetTimeStamp)
{
    IOHIDValueRef v = VALUE(0);
    const void *p = v ? NULL : PAD_VALUE_ARG(0);
    R64(c, v ? s32_time_to_guest(IOHIDValueGetTimeStamp(v)) : p ? s32_time_to_guest(pad_value_time(p)) : 0);
}

BRIDGE(b_IOHIDValueGetLength)
{
    IOHIDValueRef v = VALUE(0);
    const void *p = v ? NULL : PAD_VALUE_ARG(0);
    R32(c, v ? (uint32_t)IOHIDValueGetLength(v) : p ? (uint32_t)CFDataGetLength(pad_value_bytes(p)) : 0);
}

BRIDGE(b_IOHIDValueGetIntegerValue)
{
    IOHIDValueRef v = VALUE(0);
    const void *p = v ? NULL : PAD_VALUE_ARG(0);
    R32(c, v ? (uint32_t)IOHIDValueGetIntegerValue(v) : p ? (uint32_t)pad_value_integer(p) : 0);
}

BRIDGE(b_IOHIDValueGetScaledValue)
{
    IOHIDValueRef v = VALUE(0);
    const void *p = v ? NULL : PAD_VALUE_ARG(0);
    RD(c, v ? IOHIDValueGetScaledValue(v, A(c, 1)) : p ? pad_value_scaled(p, A(c, 1)) : 0.0);
}

BRIDGE(b_IOHIDValueGetBytePtr)
{
    const void *p = PAD_VALUE_ARG(0);
    if (p) {
        CFDataRef data = pad_value_bytes(p);
        R32(c, cf_guest_copy(p, HID_BYTES_COPY, CFDataGetBytePtr(data), (uint32_t)CFDataGetLength(data)));
        return;
    }
    IOHIDValueRef v = VALUE(0);
    const uint8_t *bytes = v ? IOHIDValueGetBytePtr(v) : NULL;
    if (!bytes) {
        R32(c, 0);
        return;
    }
    if (h_in_guest(bytes)) {
        R32(c, h2g(bytes));
        return;
    }
    CFIndex length = IOHIDValueGetLength(v);
    R32(c, cf_guest_copy(v, HID_BYTES_COPY, bytes, length > 0 ? (uint32_t)length : 0));
}

BRIDGE(b_IOHIDQueueCreate)
{
    if (PAD(1)) {
        RGIVE(c, pad_queue_create(PAD(1), index_arg(c, 2)));
        return;
    }
    IOHIDDeviceRef d = DEVICE(1);
    RGIVE(c, d ? IOHIDQueueCreate(kCFAllocatorDefault, d, index_arg(c, 2), A(c, 3)) : NULL);
}

BRIDGE(b_IOHIDQueueGetDevice)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        RCF(c, pad_queue_device(p));
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    RCF(c, q ? IOHIDQueueGetDevice(q) : NULL);
}

BRIDGE(b_IOHIDQueueGetDepth)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        R32(c, (uint32_t)pad_queue_depth(p, -1));
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    R32(c, q ? (uint32_t)IOHIDQueueGetDepth(q) : 0);
}

BRIDGE(b_IOHIDQueueSetDepth)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        pad_queue_depth(p, index_arg(c, 1));
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    if (q) IOHIDQueueSetDepth(q, index_arg(c, 1));
}

BRIDGE(b_IOHIDQueueAddElement)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        if (PAD_ELEMENT(1)) pad_queue_element(p, PAD_ELEMENT(1), 1);
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    IOHIDElementRef e = ELEMENT(1);
    if (q && e) IOHIDQueueAddElement(q, e);
}

BRIDGE(b_IOHIDQueueRemoveElement)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        if (PAD_ELEMENT(1)) pad_queue_element(p, PAD_ELEMENT(1), 0);
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    IOHIDElementRef e = ELEMENT(1);
    if (q && e) IOHIDQueueRemoveElement(q, e);
}

BRIDGE(b_IOHIDQueueContainsElement)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        RBOOL(c, PAD_ELEMENT(1) && pad_queue_contains(p, PAD_ELEMENT(1)));
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    IOHIDElementRef e = ELEMENT(1);
    RBOOL(c, q && e && IOHIDQueueContainsElement(q, e));
}

BRIDGE(b_IOHIDQueueStart)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        pads_client_open(p, 1);
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    if (q) IOHIDQueueStart(q);
}

BRIDGE(b_IOHIDQueueStop)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        pads_client_open(p, 0);
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    if (q) IOHIDQueueStop(q);
}

BRIDGE(b_IOHIDQueueScheduleWithRunLoop)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        if (object(c, 1) && object(c, 2)) pads_client_schedule(p, (CFRunLoopRef)object(c, 1), object(c, 2), 1);
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    CFRunLoopRef loop = (CFRunLoopRef)object(c, 1);
    CFStringRef mode = object(c, 2);
    if (q && loop && mode) IOHIDQueueScheduleWithRunLoop(q, loop, mode);
}

BRIDGE(b_IOHIDQueueUnscheduleFromRunLoop)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        if (object(c, 1) && object(c, 2)) pads_client_schedule(p, (CFRunLoopRef)object(c, 1), object(c, 2), 0);
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    CFRunLoopRef loop = (CFRunLoopRef)object(c, 1);
    CFStringRef mode = object(c, 2);
    if (q && loop && mode) IOHIDQueueUnscheduleFromRunLoop(q, loop, mode);
}

BRIDGE(b_IOHIDQueueRegisterValueAvailableCallback)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        pads_client_callback(p, PAD_AVAILABLE, target_arg(c, 1));
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    struct iokit_target *t = target_arg(c, 1);
    if (q) IOHIDQueueRegisterValueAvailableCallback(q, CALLBACK_OR_NULL(t, hid_callback), t);
}

BRIDGE(b_IOHIDQueueCopyNextValue)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        RGIVE(c, pad_queue_copy_next(p, 0));
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    RGIVE(c, q ? IOHIDQueueCopyNextValue(q) : NULL);
}

BRIDGE(b_IOHIDQueueCopyNextValueWithTimeout)
{
    struct pad_client *p = PAD_QUEUE_ARG(0);
    if (p) {
        RGIVE(c, pad_queue_copy_next(p, AD(c, 1)));
        return;
    }
    IOHIDQueueRef q = QUEUE(0);
    RGIVE(c, q ? IOHIDQueueCopyNextValueWithTimeout(q, AD(c, 1)) : NULL);
}

BRIDGE(b_IOHIDTransactionCreate)
{
    IOHIDDeviceRef d = DEVICE(1);
    RGIVE(c, d ? IOHIDTransactionCreate(kCFAllocatorDefault, d, A(c, 2), A(c, 3)) : NULL);
}

BRIDGE(b_IOHIDTransactionGetDevice)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    RCF(c, t ? IOHIDTransactionGetDevice(t) : NULL);
}

BRIDGE(b_IOHIDTransactionGetDirection)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    R32(c, t ? IOHIDTransactionGetDirection(t) : 0);
}

BRIDGE(b_IOHIDTransactionSetDirection)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    if (t) IOHIDTransactionSetDirection(t, A(c, 1));
}

BRIDGE(b_IOHIDTransactionAddElement)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    IOHIDElementRef e = ELEMENT(1);
    if (t && e) IOHIDTransactionAddElement(t, e);
}

BRIDGE(b_IOHIDTransactionRemoveElement)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    IOHIDElementRef e = ELEMENT(1);
    if (t && e) IOHIDTransactionRemoveElement(t, e);
}

BRIDGE(b_IOHIDTransactionContainsElement)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    IOHIDElementRef e = ELEMENT(1);
    RBOOL(c, t && e && IOHIDTransactionContainsElement(t, e));
}

BRIDGE(b_IOHIDTransactionSetValue)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    IOHIDElementRef e = ELEMENT(1);
    IOHIDValueRef v = VALUE(2);
    if (t && e && v) IOHIDTransactionSetValue(t, e, v, A(c, 3));
}

BRIDGE(b_IOHIDTransactionGetValue)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    IOHIDElementRef e = ELEMENT(1);
    RCF(c, t && e ? IOHIDTransactionGetValue(t, e, A(c, 2)) : NULL);
}

BRIDGE(b_IOHIDTransactionCommit)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    R32(c, t ? (uint32_t)IOHIDTransactionCommit(t) : (uint32_t)kIOReturnBadArgument);
}

BRIDGE(b_IOHIDTransactionCommitWithCallback)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    struct iokit_target *target = target_arg(c, 3);
    R32(c, t ? (uint32_t)IOHIDTransactionCommitWithCallback(t, AD(c, 1), CALLBACK_OR_NULL(target, hid_callback), target)
             : (uint32_t)kIOReturnBadArgument);
}

BRIDGE(b_IOHIDTransactionClear)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    if (t) IOHIDTransactionClear(t);
}

BRIDGE(b_IOHIDTransactionScheduleWithRunLoop)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    CFRunLoopRef loop = (CFRunLoopRef)object(c, 1);
    CFStringRef mode = object(c, 2);
    if (t && loop && mode) IOHIDTransactionScheduleWithRunLoop(t, loop, mode);
}

BRIDGE(b_IOHIDTransactionUnscheduleFromRunLoop)
{
    IOHIDTransactionRef t = TRANSACTION(0);
    CFRunLoopRef loop = (CFRunLoopRef)object(c, 1);
    CFStringRef mode = object(c, 2);
    if (t && loop && mode) IOHIDTransactionUnscheduleFromRunLoop(t, loop, mode);
}

BRIDGE(b_s32_iohid_test_callback)
{
    struct iokit_target *t = iokit_target(A(c, 1), A(c, 2));
    const void *sender = object(c, 3), *item = object(c, 4);
    if (!t) return;
    switch (A(c, 0)) {
    case 0: hid_callback(t, (IOReturn)A(c, 5), (void *)sender); break;
    case 1: hid_value_callback(t, (IOReturn)A(c, 5), (void *)sender, (IOHIDValueRef)item); break;
    case 2: hid_device_callback(t, (IOReturn)A(c, 5), (void *)sender, (IOHIDDeviceRef)item); break;
    case 3: hid_multiple_callback(t, (IOReturn)A(c, 5), (void *)sender, (CFDictionaryRef)item); break;
    case 4: hid_report_callback(t, (IOReturn)A(c, 5), (void *)sender, kIOHIDReportTypeInput, 3, AP(c, 6), index_arg(c, 7)); break;
    case 5: {
        CFIndex length = index_arg(c, 7);
        uint8_t *report = malloc(length > 0 ? (size_t)length : 1);
        if (!report) return;
        if (A(c, 6) && length > 0) memcpy(report, AP(c, 6), (size_t)length);
        hid_report_callback(t, (IOReturn)A(c, 5), (void *)sender, kIOHIDReportTypeInput, 3, report, length);
        free(report);
        break;
    }
    }
}

BRIDGE(b_s32_iohid_test_report) { R32(c, (uint32_t)pads_test_report(A(c, 0), AP(c, 1), index_arg(c, 2))); }
BRIDGE(b_s32_iohid_test_connect) { R32(c, (uint32_t)pads_test_connect(A(c, 0), (int)A(c, 1))); }

static const struct bridge_def defs[] = {
    BFN("_IOHIDManagerGetTypeID", b_type_manager),
    BFN("_IOHIDDeviceGetTypeID", b_type_device),
    BFN("_IOHIDElementGetTypeID", b_type_element),
    BFN("_IOHIDValueGetTypeID", b_type_value),
    BFN("_IOHIDQueueGetTypeID", b_type_queue),
    BFN("_IOHIDTransactionGetTypeID", b_type_transaction),
    BFN("_IOHIDManagerCreate", b_IOHIDManagerCreate),
    BFN("_IOHIDManagerOpen", b_IOHIDManagerOpen),
    BFN("_IOHIDManagerClose", b_IOHIDManagerClose),
    BFN("_IOHIDManagerGetProperty", b_IOHIDManagerGetProperty),
    BFN("_IOHIDManagerSetProperty", b_IOHIDManagerSetProperty),
    BFN("_IOHIDManagerSaveToPropertyDomain", b_IOHIDManagerSaveToPropertyDomain),
    BFN("_IOHIDManagerCopyDevices", b_IOHIDManagerCopyDevices),
    BFN("_IOHIDManagerSetDeviceMatching", b_IOHIDManagerSetDeviceMatching),
    BFN("_IOHIDManagerSetDeviceMatchingMultiple", b_IOHIDManagerSetDeviceMatchingMultiple),
    BFN("_IOHIDManagerSetInputValueMatching", b_IOHIDManagerSetInputValueMatching),
    BFN("_IOHIDManagerSetInputValueMatchingMultiple", b_IOHIDManagerSetInputValueMatchingMultiple),
    BFN("_IOHIDManagerScheduleWithRunLoop", b_IOHIDManagerScheduleWithRunLoop),
    BFN("_IOHIDManagerUnscheduleFromRunLoop", b_IOHIDManagerUnscheduleFromRunLoop),
    BFN("_IOHIDManagerRegisterDeviceMatchingCallback", b_IOHIDManagerRegisterDeviceMatchingCallback),
    BFN("_IOHIDManagerRegisterDeviceRemovalCallback", b_IOHIDManagerRegisterDeviceRemovalCallback),
    BFN("_IOHIDManagerRegisterInputValueCallback", b_IOHIDManagerRegisterInputValueCallback),
    BFN("_IOHIDManagerRegisterInputReportCallback", b_IOHIDManagerRegisterInputReportCallback),
    BFN("_IOHIDDeviceCreate", b_IOHIDDeviceCreate),
    BFN("_IOHIDDeviceGetService", b_IOHIDDeviceGetService),
    BFN("_IOHIDDeviceOpen", b_IOHIDDeviceOpen),
    BFN("_IOHIDDeviceClose", b_IOHIDDeviceClose),
    BFN("_IOHIDDeviceConformsTo", b_IOHIDDeviceConformsTo),
    BFN("_IOHIDDeviceGetProperty", b_IOHIDDeviceGetProperty),
    BFN("_IOHIDDeviceSetProperty", b_IOHIDDeviceSetProperty),
    BFN("_IOHIDDeviceCopyMatchingElements", b_IOHIDDeviceCopyMatchingElements),
    BFN("_IOHIDDeviceScheduleWithRunLoop", b_IOHIDDeviceScheduleWithRunLoop),
    BFN("_IOHIDDeviceUnscheduleFromRunLoop", b_IOHIDDeviceUnscheduleFromRunLoop),
    BFN("_IOHIDDeviceRegisterRemovalCallback", b_IOHIDDeviceRegisterRemovalCallback),
    BFN("_IOHIDDeviceRegisterInputValueCallback", b_IOHIDDeviceRegisterInputValueCallback),
    BFN("_IOHIDDeviceRegisterInputReportCallback", b_IOHIDDeviceRegisterInputReportCallback),
    BFN("_IOHIDDeviceSetInputValueMatching", b_IOHIDDeviceSetInputValueMatching),
    BFN("_IOHIDDeviceSetInputValueMatchingMultiple", b_IOHIDDeviceSetInputValueMatchingMultiple),
    BFN("_IOHIDDeviceSetValue", b_IOHIDDeviceSetValue),
    BFN("_IOHIDDeviceSetValueMultiple", b_IOHIDDeviceSetValueMultiple),
    BFN("_IOHIDDeviceSetValueWithCallback", b_IOHIDDeviceSetValueWithCallback),
    BFN("_IOHIDDeviceSetValueMultipleWithCallback", b_IOHIDDeviceSetValueMultipleWithCallback),
    BFN("_IOHIDDeviceGetValue", b_IOHIDDeviceGetValue),
    BFN("_IOHIDDeviceGetValueWithCallback", b_IOHIDDeviceGetValueWithCallback),
    BFN("_IOHIDDeviceCopyValueMultiple", b_IOHIDDeviceCopyValueMultiple),
    BFN("_IOHIDDeviceCopyValueMultipleWithCallback", b_IOHIDDeviceCopyValueMultipleWithCallback),
    BFN("_IOHIDDeviceSetReport", b_IOHIDDeviceSetReport),
    BFN("_IOHIDDeviceSetReportWithCallback", b_IOHIDDeviceSetReportWithCallback),
    BFN("_IOHIDDeviceGetReport", b_IOHIDDeviceGetReport),
    BFN("_IOHIDDeviceGetReportWithCallback", b_IOHIDDeviceGetReportWithCallback),
    BFN("_IOHIDElementCreateWithDictionary", b_IOHIDElementCreateWithDictionary),
    BFN("_IOHIDElementGetDevice", b_IOHIDElementGetDevice),
    BFN("_IOHIDElementGetParent", b_IOHIDElementGetParent),
    BFN("_IOHIDElementGetChildren", b_IOHIDElementGetChildren),
    BFN("_IOHIDElementAttach", b_IOHIDElementAttach),
    BFN("_IOHIDElementDetach", b_IOHIDElementDetach),
    BFN("_IOHIDElementCopyAttached", b_IOHIDElementCopyAttached),
    BFN("_IOHIDElementGetCookie", b_IOHIDElementGetCookie),
    BFN("_IOHIDElementGetType", b_IOHIDElementGetType),
    BFN("_IOHIDElementGetCollectionType", b_IOHIDElementGetCollectionType),
    BFN("_IOHIDElementGetUsagePage", b_IOHIDElementGetUsagePage),
    BFN("_IOHIDElementGetUsage", b_IOHIDElementGetUsage),
    BFN("_IOHIDElementIsVirtual", b_IOHIDElementIsVirtual),
    BFN("_IOHIDElementIsRelative", b_IOHIDElementIsRelative),
    BFN("_IOHIDElementIsWrapping", b_IOHIDElementIsWrapping),
    BFN("_IOHIDElementIsArray", b_IOHIDElementIsArray),
    BFN("_IOHIDElementIsNonLinear", b_IOHIDElementIsNonLinear),
    BFN("_IOHIDElementHasPreferredState", b_IOHIDElementHasPreferredState),
    BFN("_IOHIDElementHasNullState", b_IOHIDElementHasNullState),
    BFN("_IOHIDElementGetName", b_IOHIDElementGetName),
    BFN("_IOHIDElementGetReportID", b_IOHIDElementGetReportID),
    BFN("_IOHIDElementGetReportSize", b_IOHIDElementGetReportSize),
    BFN("_IOHIDElementGetReportCount", b_IOHIDElementGetReportCount),
    BFN("_IOHIDElementGetUnit", b_IOHIDElementGetUnit),
    BFN("_IOHIDElementGetUnitExponent", b_IOHIDElementGetUnitExponent),
    BFN("_IOHIDElementGetLogicalMin", b_IOHIDElementGetLogicalMin),
    BFN("_IOHIDElementGetLogicalMax", b_IOHIDElementGetLogicalMax),
    BFN("_IOHIDElementGetPhysicalMin", b_IOHIDElementGetPhysicalMin),
    BFN("_IOHIDElementGetPhysicalMax", b_IOHIDElementGetPhysicalMax),
    BFN("_IOHIDElementGetProperty", b_IOHIDElementGetProperty),
    BFN("_IOHIDElementSetProperty", b_IOHIDElementSetProperty),
    BFN("_IOHIDValueCreateWithIntegerValue", b_IOHIDValueCreateWithIntegerValue),
    BFN("_IOHIDValueCreateWithBytes", b_IOHIDValueCreateWithBytes),
    BFN("_IOHIDValueCreateWithBytesNoCopy", b_IOHIDValueCreateWithBytesNoCopy),
    BFN("_IOHIDValueGetElement", b_IOHIDValueGetElement),
    BFN("_IOHIDValueGetTimeStamp", b_IOHIDValueGetTimeStamp),
    BFN("_IOHIDValueGetLength", b_IOHIDValueGetLength),
    BFN("_IOHIDValueGetBytePtr", b_IOHIDValueGetBytePtr),
    BFN("_IOHIDValueGetIntegerValue", b_IOHIDValueGetIntegerValue),
    BFN("_IOHIDValueGetScaledValue", b_IOHIDValueGetScaledValue),
    BFN("_IOHIDQueueCreate", b_IOHIDQueueCreate),
    BFN("_IOHIDQueueGetDevice", b_IOHIDQueueGetDevice),
    BFN("_IOHIDQueueGetDepth", b_IOHIDQueueGetDepth),
    BFN("_IOHIDQueueSetDepth", b_IOHIDQueueSetDepth),
    BFN("_IOHIDQueueAddElement", b_IOHIDQueueAddElement),
    BFN("_IOHIDQueueRemoveElement", b_IOHIDQueueRemoveElement),
    BFN("_IOHIDQueueContainsElement", b_IOHIDQueueContainsElement),
    BFN("_IOHIDQueueStart", b_IOHIDQueueStart),
    BFN("_IOHIDQueueStop", b_IOHIDQueueStop),
    BFN("_IOHIDQueueScheduleWithRunLoop", b_IOHIDQueueScheduleWithRunLoop),
    BFN("_IOHIDQueueUnscheduleFromRunLoop", b_IOHIDQueueUnscheduleFromRunLoop),
    BFN("_IOHIDQueueRegisterValueAvailableCallback", b_IOHIDQueueRegisterValueAvailableCallback),
    BFN("_IOHIDQueueCopyNextValue", b_IOHIDQueueCopyNextValue),
    BFN("_IOHIDQueueCopyNextValueWithTimeout", b_IOHIDQueueCopyNextValueWithTimeout),
    BFN("_IOHIDTransactionCreate", b_IOHIDTransactionCreate),
    BFN("_IOHIDTransactionGetDevice", b_IOHIDTransactionGetDevice),
    BFN("_IOHIDTransactionGetDirection", b_IOHIDTransactionGetDirection),
    BFN("_IOHIDTransactionSetDirection", b_IOHIDTransactionSetDirection),
    BFN("_IOHIDTransactionAddElement", b_IOHIDTransactionAddElement),
    BFN("_IOHIDTransactionRemoveElement", b_IOHIDTransactionRemoveElement),
    BFN("_IOHIDTransactionContainsElement", b_IOHIDTransactionContainsElement),
    BFN("_IOHIDTransactionSetValue", b_IOHIDTransactionSetValue),
    BFN("_IOHIDTransactionGetValue", b_IOHIDTransactionGetValue),
    BFN("_IOHIDTransactionCommit", b_IOHIDTransactionCommit),
    BFN("_IOHIDTransactionCommitWithCallback", b_IOHIDTransactionCommitWithCallback),
    BFN("_IOHIDTransactionClear", b_IOHIDTransactionClear),
    BFN("_IOHIDTransactionScheduleWithRunLoop", b_IOHIDTransactionScheduleWithRunLoop),
    BFN("_IOHIDTransactionUnscheduleFromRunLoop", b_IOHIDTransactionUnscheduleFromRunLoop),
    BFN("_s32_iohid_test_callback", b_s32_iohid_test_callback),
    BFN("_s32_iohid_test_report", b_s32_iohid_test_report),
    BFN("_s32_iohid_test_connect", b_s32_iohid_test_connect),
};

void bridge_iohid_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
