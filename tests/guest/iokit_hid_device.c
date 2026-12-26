// sdk: 10.6
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/hid/IOHIDLib.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <stdio.h>
#include <stdlib.h>

static CFNumberRef number(int v) { return CFNumberCreate(NULL, kCFNumberIntType, &v); }

static CFDictionaryRef two(CFStringRef a, int x, CFStringRef b, int y)
{
    const void *keys[] = {a, b}, *values[] = {number(x), number(y)};
    CFDictionaryRef d = CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(values[0]);
    CFRelease(values[1]);
    return d;
}

static int kind(CFTypeRef o)
{
    if (!o) return 0;
    CFTypeID t = CFGetTypeID(o);
    return t == CFStringGetTypeID() ? 1 : t == CFNumberGetTypeID() ? 2 : t == CFArrayGetTypeID() ? 3 : t == CFDictionaryGetTypeID() ? 4 : 5;
}

static int calls;
static void any(void *context, IOReturn result, void *sender) { ++calls; }
static void value_came(void *context, IOReturn result, void *sender, IOHIDValueRef value) { ++calls; }
static void device_came(void *context, IOReturn result, void *sender, IOHIDDeviceRef device)
{
    ++*(int *)context;
    if (result || !sender || CFGetTypeID(device) != IOHIDDeviceGetTypeID()) printf("device callback wrong\n");
}
static void report_came(void *context, IOReturn result, void *sender, IOHIDReportType type, uint32_t id, uint8_t *report, CFIndex n) { ++calls; }

int main(void)
{
    IOHIDManagerRef m = IOHIDManagerCreate(NULL, kIOHIDOptionsTypeNone);
    CFDictionaryRef mice = two(CFSTR(kIOHIDDeviceUsagePageKey), kHIDPage_GenericDesktop, CFSTR(kIOHIDDeviceUsageKey), kHIDUsage_GD_Mouse);
    IOHIDManagerSetDeviceMatching(m, mice);
    int came = 0;
    IOHIDManagerRegisterDeviceMatchingCallback(m, device_came, &came);
    IOHIDManagerScheduleWithRunLoop(m, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.3, false);
    CFSetRef set = IOHIDManagerCopyDevices(m);
    long n = set ? CFSetGetCount(set) : 0;
    printf("a mouse %d, the callback told of each %d\n", n > 0, came == n);
    if (!n) return 0;
    const void **all = calloc((size_t)n, sizeof(*all));
    CFSetGetValues(set, all);

    IOHIDDeviceRef d = NULL;
    IOHIDElementRef button = NULL, x = NULL;
    CFDictionaryRef want_button = two(CFSTR(kIOHIDElementUsagePageKey), kHIDPage_Button, CFSTR(kIOHIDElementUsageKey), 1);
    CFDictionaryRef want_x = two(CFSTR(kIOHIDElementUsagePageKey), kHIDPage_GenericDesktop, CFSTR(kIOHIDElementUsageKey), kHIDUsage_GD_X);
    for (long k = 0; k < n && !x; ++k) {
        d = (IOHIDDeviceRef)all[k];
        CFArrayRef a = IOHIDDeviceCopyMatchingElements(d, want_button, 0), b = IOHIDDeviceCopyMatchingElements(d, want_x, 0);
        if (a && b && CFArrayGetCount(a) && CFArrayGetCount(b)) {
            button = (IOHIDElementRef)CFArrayGetValueAtIndex(a, 0);
            x = (IOHIDElementRef)CFArrayGetValueAtIndex(b, 0);
        }
    }
    printf("button and x %d\n", button && x);
    if (!x) return 0;

    printf("type %d same twice %d\n", CFGetTypeID(d) == IOHIDDeviceGetTypeID(), CFGetTypeID(d) == CFGetTypeID(all[0]));
    printf("conforms mouse %d joystick %d gamepad %d\n", IOHIDDeviceConformsTo(d, kHIDPage_GenericDesktop, kHIDUsage_GD_Mouse),
           IOHIDDeviceConformsTo(d, kHIDPage_GenericDesktop, kHIDUsage_GD_Joystick),
           IOHIDDeviceConformsTo(d, kHIDPage_GenericDesktop, kHIDUsage_GD_GamePad));
    printf("properties: vendor %d product %d usage page %d transport %d max input %d pairs %d none %d\n",
           kind(IOHIDDeviceGetProperty(d, CFSTR(kIOHIDVendorIDKey))), kind(IOHIDDeviceGetProperty(d, CFSTR(kIOHIDProductIDKey))),
           kind(IOHIDDeviceGetProperty(d, CFSTR(kIOHIDPrimaryUsagePageKey))), kind(IOHIDDeviceGetProperty(d, CFSTR(kIOHIDTransportKey))),
           kind(IOHIDDeviceGetProperty(d, CFSTR(kIOHIDMaxInputReportSizeKey))),
           kind(IOHIDDeviceGetProperty(d, CFSTR(kIOHIDDeviceUsagePairsKey))), kind(IOHIDDeviceGetProperty(d, CFSTR("S32Nothing"))));
    printf("service %d\n", IOHIDDeviceGetService(d) != 0);
    printf("own property %d back %d\n", IOHIDDeviceSetProperty(d, CFSTR("S32Own"), CFSTR("yes")),
           kind(IOHIDDeviceGetProperty(d, CFSTR("S32Own"))));

    CFArrayRef list = IOHIDDeviceCopyMatchingElements(d, NULL, 0);
    long count = list ? CFArrayGetCount(list) : 0;
    int cookies = 1, owners = 1, ordered = 1, collections = 0, inputs = 0;
    for (long k = 0; k < count; ++k) {
        IOHIDElementRef e = (IOHIDElementRef)CFArrayGetValueAtIndex(list, k);
        if (IOHIDElementGetDevice(e) != d) owners = 0;
        if (IOHIDElementGetLogicalMin(e) > IOHIDElementGetLogicalMax(e)) ordered = 0;
        if (IOHIDElementGetType(e) == kIOHIDElementTypeCollection) ++collections;
        else if (IOHIDElementGetType(e) <= kIOHIDElementTypeInput_ScanCodes) ++inputs;
        for (long j = 0; j < k; ++j)
            if (IOHIDElementGetCookie((IOHIDElementRef)CFArrayGetValueAtIndex(list, j)) == IOHIDElementGetCookie(e)) cookies = 0;
    }
    printf("elements %d collections %d inputs %d cookies differ %d owner %d ranges %d\n", count > 3, collections > 0, inputs > 2, cookies, owners, ordered);
    printf("button: type %d page %u usage %u range %ld %ld size %u relative %d array %d\n", IOHIDElementGetType(button),
           (unsigned)IOHIDElementGetUsagePage(button), (unsigned)IOHIDElementGetUsage(button), (long)IOHIDElementGetLogicalMin(button),
           (long)IOHIDElementGetLogicalMax(button), (unsigned)IOHIDElementGetReportSize(button), IOHIDElementIsRelative(button), IOHIDElementIsArray(button));
    IOHIDElementRef parent = IOHIDElementGetParent(button);
    int depth = 0, child = 0;
    for (IOHIDElementRef p = parent; p && depth < 20; p = IOHIDElementGetParent(p)) ++depth;
    CFArrayRef children = parent ? IOHIDElementGetChildren(parent) : NULL;
    for (CFIndex k = 0; children && k < CFArrayGetCount(children); ++k) child |= CFArrayGetValueAtIndex(children, k) == button;
    printf("button's parent: a collection %d, has it as a child %d, not at the top %d\n",
           parent && IOHIDElementGetType(parent) == kIOHIDElementTypeCollection, child, depth > 0);
    CFDictionaryRef want_cookie = two(CFSTR(kIOHIDElementCookieKey), (int)(uintptr_t)IOHIDElementGetCookie(button), CFSTR(kIOHIDElementUsageKey), 1);
    CFArrayRef by_cookie = IOHIDDeviceCopyMatchingElements(d, want_cookie, 0);
    printf("by cookie %ld the same %d\n", by_cookie ? (long)CFArrayGetCount(by_cookie) : -1L,
           by_cookie && CFArrayGetCount(by_cookie) == 1 && CFArrayGetValueAtIndex(by_cookie, 0) == button);

    IOHIDValueRef v = (IOHIDValueRef)-1;
    printf("value before open %x left %d\n", IOHIDDeviceGetValue(d, button, &v), v == (IOHIDValueRef)-1);
    CFDictionaryRef both = (CFDictionaryRef)-1;
    const void *pair[] = {button, x};
    CFArrayRef wanted = CFArrayCreate(NULL, pair, 2, &kCFTypeArrayCallBacks);
    printf("values before open %x\n", IOHIDDeviceCopyValueMultiple(d, wanted, &both));
    IOHIDValueRef one = IOHIDValueCreateWithIntegerValue(NULL, button, 1000, 1);
    printf("set an input before open %x\n", IOHIDDeviceSetValue(d, button, one));
    printf("made value %ld of %ld bytes, its element %d\n", (long)IOHIDValueGetIntegerValue(one), (long)IOHIDValueGetLength(one), IOHIDValueGetElement(one) == button);
    printf("close before open %x\n", IOHIDDeviceClose(d, 0));

    CFDictionaryRef raw[] = {want_button, want_x};
    CFArrayRef unowned = CFArrayCreate(NULL, (const void **)raw, 2, NULL);
    IOHIDDeviceSetInputValueMatching(d, want_button);
    IOHIDDeviceSetInputValueMatchingMultiple(d, unowned);
    IOHIDDeviceSetInputValueMatching(d, NULL);
    IOHIDManagerSetInputValueMatchingMultiple(m, unowned);
    IOHIDManagerSetInputValueMatching(m, NULL);
    uint8_t report[64];
    IOHIDDeviceRegisterInputValueCallback(d, value_came, NULL);
    IOHIDDeviceRegisterInputReportCallback(d, report, sizeof report, report_came, NULL);
    IOHIDDeviceRegisterRemovalCallback(d, any, NULL);
    IOHIDDeviceScheduleWithRunLoop(d, CFRunLoopGetCurrent(), CFSTR("own mode"));
    CFRunLoopRunInMode(CFSTR("own mode"), 0.05, false);
    IOHIDDeviceUnscheduleFromRunLoop(d, CFRunLoopGetCurrent(), CFSTR("own mode"));
    IOHIDDeviceRegisterInputValueCallback(d, NULL, NULL);
    IOHIDDeviceRegisterRemovalCallback(d, NULL, NULL);
    printf("closed device called back %d times\n", calls);

    IOHIDQueueRef q = IOHIDQueueCreate(NULL, d, 8, 0);
    printf("queue %d type %d depth %ld device %d\n", q != NULL, q && CFGetTypeID(q) == IOHIDQueueGetTypeID(), (long)IOHIDQueueGetDepth(q), IOHIDQueueGetDevice(q) == d);
    IOHIDQueueSetDepth(q, 20);
    IOHIDQueueAddElement(q, button);
    IOHIDQueueAddElement(q, x);
    printf("depth %ld has the button %d x %d parent %d\n", (long)IOHIDQueueGetDepth(q), IOHIDQueueContainsElement(q, button),
           IOHIDQueueContainsElement(q, x), IOHIDQueueContainsElement(q, parent));
    IOHIDQueueRemoveElement(q, x);
    printf("x taken out %d %d\n", IOHIDQueueContainsElement(q, button), IOHIDQueueContainsElement(q, x));
    IOHIDQueueRegisterValueAvailableCallback(q, any, NULL);
    IOHIDQueueScheduleWithRunLoop(q, CFRunLoopGetCurrent(), CFSTR("own mode"));
    IOHIDQueueStart(q);
    printf("next value %d", IOHIDQueueCopyNextValue(q) != NULL);
    CFAbsoluteTime before = CFAbsoluteTimeGetCurrent();
    IOHIDValueRef late = IOHIDQueueCopyNextValueWithTimeout(q, 0.2);
    double waited = CFAbsoluteTimeGetCurrent() - before;
    printf(" with a timeout %d waited %d\n", late != NULL, waited > 0.1 && waited < 2);
    IOHIDQueueStop(q);
    IOHIDQueueUnscheduleFromRunLoop(q, CFRunLoopGetCurrent(), CFSTR("own mode"));
    CFRelease(q);

    IOHIDTransactionRef t = IOHIDTransactionCreate(NULL, d, kIOHIDTransactionDirectionTypeInput, 0);
    printf("transaction %d type %d direction %d device %d\n", t != NULL, t && CFGetTypeID(t) == IOHIDTransactionGetTypeID(), IOHIDTransactionGetDirection(t), IOHIDTransactionGetDevice(t) == d);
    IOHIDTransactionAddElement(t, button);
    printf("input holds a button %d x %d\n", IOHIDTransactionContainsElement(t, button), IOHIDTransactionContainsElement(t, x));
    printf("value of it %d\n", IOHIDTransactionGetValue(t, button, 0) != NULL);
    IOHIDTransactionSetDirection(t, kIOHIDTransactionDirectionTypeOutput);
    printf("direction %d still there %d\n", IOHIDTransactionGetDirection(t), IOHIDTransactionContainsElement(t, button));
    IOHIDTransactionSetValue(t, button, one, 0);
    IOHIDValueRef kept = IOHIDTransactionGetValue(t, button, 0);
    printf("value set %d the same %d default %d\n", kept != NULL, kept == one, IOHIDTransactionGetValue(t, button, kIOHIDTransactionOptionDefaultOutputValue) != NULL);
    IOHIDTransactionSetValue(t, button, one, kIOHIDTransactionOptionDefaultOutputValue);
    printf("default set %d\n", IOHIDTransactionGetValue(t, button, kIOHIDTransactionOptionDefaultOutputValue) == one);
    IOHIDTransactionClear(t);
    printf("cleared: there %d value %d\n", IOHIDTransactionContainsElement(t, button), IOHIDTransactionGetValue(t, button, 0) != NULL);
    IOHIDTransactionRemoveElement(t, button);
    printf("taken out %d\n", IOHIDTransactionContainsElement(t, button));
    IOHIDTransactionScheduleWithRunLoop(t, CFRunLoopGetCurrent(), CFSTR("own mode"));
    IOHIDTransactionUnscheduleFromRunLoop(t, CFRunLoopGetCurrent(), CFSTR("own mode"));
    CFRelease(t);

    IOHIDManagerUnscheduleFromRunLoop(m, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFRelease(m);
    printf("done\n");
    return 0;
}
