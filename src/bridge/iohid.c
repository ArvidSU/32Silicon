#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#include "bridge.h"
#include "cf.h"
#include "handles.h"
#include "hid_pads.h"
#include "iokit.h"
#include "../log.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDLib.h>
#include <IOKit/hid/IOHIDManager.h>
#include <objc/runtime.h>
#include <mach/mach_time.h>
#include <pthread.h>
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

#define PAD(i) pad_of(object(c, i))
#define PAD_ELEMENT(i) pad_element_of(object(c, i))
#define PAD_QUEUE_ARG(i) pad_queue_of(object(c, i))

static const void *pad_value(struct gcall *c, unsigned i)
{
    const void *v = object(c, i);
    return pad_is_value(v) ? v : NULL;
}

static struct pad_client *client_of(const void *owner, enum pad_client_kind kind)
{
    pads_start();
    return pads_client(owner, kind, 1);
}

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

static void manager_device_callback(void *context, IOReturn result, void *sender, IOHIDDeviceRef device)
{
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

static void finish_open(IOHIDManagerRef manager)
{
    uint64_t state = open_state(manager);
    if (!(state & OPEN_PENDING)) return;
    set_open_state(manager, (uint32_t)state & OPEN_MATCHED, 0);
    IOReturn result = IOHIDManagerOpen(manager, (IOOptionBits)(state >> 32));
    if (result != kIOReturnSuccess) s32_debug("iohid: deferred IOHIDManagerOpen returned 0x%08x", (unsigned)result);
}

BRIDGE(b_IOHIDManagerOpen)
{
    IOHIDManagerRef m = MANAGER(0);
    uint64_t state = m ? open_state(m) : 0;
    if (m) pads_client_open(client_of(m, PAD_MANAGER), 1);
    if (!m) R32(c, (uint32_t)kIOReturnBadArgument);
    else if (iokit_refuses_devices()) {
        set_open_state(m, ((uint32_t)state & OPEN_MATCHED) | OPEN_UNOPENED, 0);
        R32(c, (uint32_t)kIOReturnSuccess);
    } else if (!(state & OPEN_MATCHED)) {
        set_open_state(m, OPEN_PENDING, A(c, 1));
        R32(c, (uint32_t)kIOReturnSuccess);
    } else R32(c, (uint32_t)IOHIDManagerOpen(m, A(c, 1)));
}

BRIDGE(b_IOHIDManagerClose)
{
    IOHIDManagerRef m = MANAGER(0);
    uint64_t state = m ? open_state(m) : 0;
    if (m) pads_client_open(client_of(m, PAD_MANAGER), 0);
    if (state & (OPEN_UNOPENED | OPEN_PENDING)) {
        set_open_state(m, (uint32_t)state & OPEN_MATCHED, 0);
        R32(c, (uint32_t)kIOReturnSuccess);
        return;
    }
    R32(c, m ? (uint32_t)IOHIDManagerClose(m, A(c, 1)) : (uint32_t)kIOReturnBadArgument);
}

static void matched(IOHIDManagerRef manager)
{
    uint64_t state = open_state(manager);
    set_open_state(manager, (uint32_t)state | OPEN_MATCHED, (IOOptionBits)(state >> 32));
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
    struct pad_client *client = client_of(m, PAD_MANAGER);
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
    pads_client_match(client_of(m, PAD_MANAGER), list);
    if (list) CFRelease(list);
    matched(m);
}

BRIDGE(b_IOHIDManagerSetDeviceMatchingMultiple)
{
    IOHIDManagerRef m = MANAGER(0);
    if (!m) return;
    CFArrayRef list = cf_array_of_objects(object(c, 1));
    IOHIDManagerSetDeviceMatchingMultiple(m, list);
    pads_client_match(client_of(m, PAD_MANAGER), list);
    if (list) CFRelease(list);
    matched(m);
}

BRIDGE(b_IOHIDManagerSetInputValueMatching)
{
    IOHIDManagerRef m = MANAGER(0);
    if (!m) return;
    const void *match = object(c, 1);
    IOHIDManagerSetInputValueMatching(m, match);
    CFArrayRef list = match ? CFArrayCreate(NULL, &match, 1, &kCFTypeArrayCallBacks) : NULL;
    pads_client_match_values(client_of(m, PAD_MANAGER), list);
    if (list) CFRelease(list);
}

BRIDGE(b_IOHIDManagerSetInputValueMatchingMultiple)
{
    IOHIDManagerRef m = MANAGER(0);
    if (!m) return;
    CFArrayRef list = cf_array_of_objects(object(c, 1));
    IOHIDManagerSetInputValueMatchingMultiple(m, list);
    pads_client_match_values(client_of(m, PAD_MANAGER), list);
    if (list) CFRelease(list);
}

struct value_listener {
    IOHIDManagerRef manager;
    struct iokit_target *target;
    CFRunLoopRef loop;
    CFStringRef mode;
    struct value_listener *next;
};

static pthread_mutex_t listeners_lock = PTHREAD_MUTEX_INITIALIZER;
static struct value_listener *listeners;

static struct value_listener *listener_for(IOHIDManagerRef m)
{
    for (struct value_listener *l = listeners; l; l = l->next) {
        if (l->manager == m) return l;
    }
    struct value_listener *l = calloc(1, sizeof(*l));
    l->manager = (IOHIDManagerRef)CFRetain(m);
    l->next = listeners;
    listeners = l;
    return l;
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
        IOHIDElementRef element = keyboard_element(l->manager, usage);
        if (!element) continue;
        IOHIDValueRef value = IOHIDValueCreateWithIntegerValue(NULL, element, mach_absolute_time(), down ? 1 : 0);
        CFRelease(element);
        struct iokit_target *target = l->target;
        IOHIDManagerRef manager = l->manager;
        CFRetain(manager);
        CFRunLoopPerformBlock(l->loop, l->mode, ^{
            hid_value_callback(target, kIOReturnSuccess, (void *)manager, value);
            CFRelease(value);
            CFRelease(manager);
        });
        CFRunLoopWakeUp(l->loop);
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
        pads_client_schedule(client_of(m, PAD_MANAGER), loop, mode, 1);
        pthread_mutex_lock(&listeners_lock);
        struct value_listener *l = listener_for(m);
        l->loop = loop;
        l->mode = mode;
        pthread_mutex_unlock(&listeners_lock);
    }
}

BRIDGE(b_IOHIDManagerUnscheduleFromRunLoop)
{
    IOHIDManagerRef m = MANAGER(0);
    CFRunLoopRef loop = (CFRunLoopRef)object(c, 1);
    CFStringRef mode = object(c, 2);
    if (m && loop && mode) {
        IOHIDManagerUnscheduleFromRunLoop(m, loop, mode);
        pads_client_schedule(client_of(m, PAD_MANAGER), loop, mode, 0);
    }
}

BRIDGE(b_IOHIDManagerRegisterDeviceMatchingCallback)
{
    IOHIDManagerRef m = MANAGER(0);
    struct iokit_target *t = target_arg(c, 1);
    if (m) IOHIDManagerRegisterDeviceMatchingCallback(m, CALLBACK_OR_NULL(t, manager_device_callback), t);
    if (m) pads_client_callback(client_of(m, PAD_MANAGER), PAD_FOUND, t);
}

BRIDGE(b_IOHIDManagerRegisterDeviceRemovalCallback)
{
    IOHIDManagerRef m = MANAGER(0);
    struct iokit_target *t = target_arg(c, 1);
    if (m) IOHIDManagerRegisterDeviceRemovalCallback(m, CALLBACK_OR_NULL(t, manager_device_callback), t);
    if (m) pads_client_callback(client_of(m, PAD_MANAGER), PAD_LOST, t);
}

BRIDGE(b_IOHIDManagerRegisterInputValueCallback)
{
    IOHIDManagerRef m = MANAGER(0);
    struct iokit_target *t = target_arg(c, 1);
    if (m) IOHIDManagerRegisterInputValueCallback(m, CALLBACK_OR_NULL(t, manager_value_callback), t);
    if (m) pads_client_callback(client_of(m, PAD_MANAGER), PAD_VALUE, t);
    if (m) {
        pthread_mutex_lock(&listeners_lock);
        listener_for(m)->target = t;
        pthread_mutex_unlock(&listeners_lock);
    }
}

BRIDGE(b_IOHIDManagerRegisterInputReportCallback)
{
    IOHIDManagerRef m = MANAGER(0);
    struct iokit_target *t = target_arg(c, 1);
    if (m) IOHIDManagerRegisterInputReportCallback(m, CALLBACK_OR_NULL(t, manager_report_callback), t);
    if (m) pads_client_callback(client_of(m, PAD_MANAGER), PAD_REPORT, t);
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

BRIDGE(b_IOHIDDeviceOpen)
{
    if (PAD(0)) {
        pads_client_open(client_of(object(c, 0), PAD_DEVICE), 1);
        R32(c, (uint32_t)kIOReturnSuccess);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
    if (!d) R32(c, (uint32_t)kIOReturnBadArgument);
    else if (iokit_refuses_devices()) R32(c, (uint32_t)kIOReturnNotPermitted);
    else R32(c, (uint32_t)IOHIDDeviceOpen(d, A(c, 1)));
}

BRIDGE(b_IOHIDDeviceClose)
{
    if (PAD(0)) {
        pads_client_open(client_of(object(c, 0), PAD_DEVICE), 0);
        R32(c, (uint32_t)kIOReturnSuccess);
        return;
    }
    IOHIDDeviceRef d = DEVICE(0);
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
    if (d && loop && mode) IOHIDDeviceScheduleWithRunLoop(d, loop, mode);
    else if (PAD(0) && loop && mode) pads_client_schedule(client_of(object(c, 0), PAD_DEVICE), loop, mode, 1);
}

BRIDGE(b_IOHIDDeviceUnscheduleFromRunLoop)
{
    IOHIDDeviceRef d = DEVICE(0);
    CFRunLoopRef loop = (CFRunLoopRef)object(c, 1);
    CFStringRef mode = object(c, 2);
    if (d && loop && mode) IOHIDDeviceUnscheduleFromRunLoop(d, loop, mode);
    else if (PAD(0) && loop && mode) pads_client_schedule(client_of(object(c, 0), PAD_DEVICE), loop, mode, 0);
}

BRIDGE(b_IOHIDDeviceRegisterRemovalCallback)
{
    IOHIDDeviceRef d = DEVICE(0);
    struct iokit_target *t = target_arg(c, 1);
    if (d) IOHIDDeviceRegisterRemovalCallback(d, CALLBACK_OR_NULL(t, hid_callback), t);
    else if (PAD(0)) pads_client_callback(client_of(object(c, 0), PAD_DEVICE), PAD_LOST, t);
}

BRIDGE(b_IOHIDDeviceRegisterInputValueCallback)
{
    IOHIDDeviceRef d = DEVICE(0);
    struct iokit_target *t = target_arg(c, 1);
    if (d) IOHIDDeviceRegisterInputValueCallback(d, CALLBACK_OR_NULL(t, hid_value_callback), t);
    else if (PAD(0)) pads_client_callback(client_of(object(c, 0), PAD_DEVICE), PAD_VALUE, t);
}

BRIDGE(b_IOHIDDeviceRegisterInputReportCallback)
{
    IOHIDDeviceRef d = DEVICE(0);
    struct iokit_target *t = target_arg(c, 3);
    if (d) IOHIDDeviceRegisterInputReportCallback(d, AP(c, 1), index_arg(c, 2), CALLBACK_OR_NULL(t, hid_report_callback), t);
    else if (PAD(0)) {
        pads_client_buffer(client_of(object(c, 0), PAD_DEVICE), A(c, 1), index_arg(c, 2));
        pads_client_callback(client_of(object(c, 0), PAD_DEVICE), PAD_REPORT, t);
    }
}

BRIDGE(b_IOHIDDeviceSetInputValueMatching)
{
    IOHIDDeviceRef d = DEVICE(0);
    const void *match = object(c, 1);
    if (d) IOHIDDeviceSetInputValueMatching(d, match);
    else if (PAD(0)) {
        CFArrayRef list = match ? CFArrayCreate(NULL, &match, 1, &kCFTypeArrayCallBacks) : NULL;
        pads_client_match_values(client_of(object(c, 0), PAD_DEVICE), list);
        if (list) CFRelease(list);
    }
}

BRIDGE(b_IOHIDDeviceSetInputValueMatchingMultiple)
{
    IOHIDDeviceRef d = DEVICE(0);
    if (!d && !PAD(0)) return;
    CFArrayRef list = cf_array_of_objects(object(c, 1));
    if (d) IOHIDDeviceSetInputValueMatchingMultiple(d, list);
    else pads_client_match_values(client_of(object(c, 0), PAD_DEVICE), list);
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
    struct pad_element *e = PAD_ELEMENT(1);
    const void *value = e && e->pad == PAD(0) && A(c, 2) ? pad_copy_value(e) : NULL;
    if (value) gw32(A(c, 2), cf_out(CFAutorelease(value)));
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
        struct pad_element *p = e ? NULL : PAD_ELEMENT(0);                                                             \
        R32(c, e ? (uint32_t)call(e) : p ? (uint32_t)(of_pad) : 0);                                                    \
    }

#define ELEMENT_BOOL(name, call, of_pad)                                                                                    \
    BRIDGE(name)                                                                                                       \
    {                                                                                                                  \
        IOHIDElementRef e = ELEMENT(0);                                                                                \
        struct pad_element *p = e ? NULL : PAD_ELEMENT(0);                                                             \
        RBOOL(c, e ? call(e) : p ? (of_pad) : 0);                                                                      \
    }

#define ELEMENT_OBJECT(name, call, of_pad)                                                                                  \
    BRIDGE(name)                                                                                                       \
    {                                                                                                                  \
        IOHIDElementRef e = ELEMENT(0);                                                                                \
        struct pad_element *p = e ? NULL : PAD_ELEMENT(0);                                                             \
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
ELEMENT_OBJECT(b_IOHIDElementGetDevice, IOHIDElementGetDevice, pad_object(p->pad))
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
    struct pad_element *p = PAD_ELEMENT(0);
    if (p) {
        RCF(c, A(c, 1) && p->properties ? CFDictionaryGetValue(p->properties, object(c, 1)) : NULL);
        return;
    }
    IOHIDElementRef e = ELEMENT(0);
    CFStringRef key = object(c, 1);
    RCF(c, e && key ? IOHIDElementGetProperty(e, key) : NULL);
}

BRIDGE(b_IOHIDElementSetProperty)
{
    struct pad_element *p = PAD_ELEMENT(0);
    if (p) {
        int ok = object(c, 1) && object(c, 2);
        if (ok && !p->properties) p->properties = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (ok) CFDictionarySetValue(p->properties, object(c, 1), object(c, 2));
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

BRIDGE(b_IOHIDValueGetElement)
{
    IOHIDValueRef v = VALUE(0);
    const void *p = v ? NULL : pad_value(c, 0);
    RCF(c, v ? (const void *)IOHIDValueGetElement(v) : p ? pad_value_element(p)->object : NULL);
}

BRIDGE(b_IOHIDValueGetTimeStamp)
{
    IOHIDValueRef v = VALUE(0);
    const void *p = v ? NULL : pad_value(c, 0);
    R64(c, v ? s32_time_to_guest(IOHIDValueGetTimeStamp(v)) : p ? s32_time_to_guest(pad_value_time(p)) : 0);
}

BRIDGE(b_IOHIDValueGetLength)
{
    IOHIDValueRef v = VALUE(0);
    const void *p = v ? NULL : pad_value(c, 0);
    R32(c, v ? (uint32_t)IOHIDValueGetLength(v) : p ? (uint32_t)CFDataGetLength(pad_value_bytes(p)) : 0);
}

BRIDGE(b_IOHIDValueGetIntegerValue)
{
    IOHIDValueRef v = VALUE(0);
    const void *p = v ? NULL : pad_value(c, 0);
    R32(c, v ? (uint32_t)IOHIDValueGetIntegerValue(v) : p ? (uint32_t)pad_value_integer(p) : 0);
}

BRIDGE(b_IOHIDValueGetScaledValue)
{
    IOHIDValueRef v = VALUE(0);
    const void *p = v ? NULL : pad_value(c, 0);
    RD(c, v ? IOHIDValueGetScaledValue(v, A(c, 1)) : p ? pad_value_scaled(p, A(c, 1)) : 0.0);
}

BRIDGE(b_IOHIDValueGetBytePtr)
{
    const void *p = pad_value(c, 0);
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
        RCF(c, pad_object(pad_queue_pad(p)));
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
