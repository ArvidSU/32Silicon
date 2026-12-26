// sdk: 10.6
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDLib.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

void s32_iohid_test_callback(int kind, void *function, void *context, CFTypeRef sender, CFTypeRef item, IOReturn result,
                             void *report, CFIndex length);

static void show(const char *label, CFTypeRef s)
{
    char b[256] = "(null)";
    if (s && CFGetTypeID(s) == CFStringGetTypeID()) CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
    printf("%s %s\n", label, b);
}

static void number(CFMutableDictionaryRef d, const char *k, long v)
{
    CFStringRef key = CFStringCreateWithCString(NULL, k, kCFStringEncodingUTF8);
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberLongType, &v);
    CFDictionarySetValue(d, key, n);
    CFRelease(n);
    CFRelease(key);
}

static IOHIDElementRef make_element(long cookie, long page, long usage)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    number(d, kIOHIDElementCookieKey, cookie);
    number(d, kIOHIDElementTypeKey, kIOHIDElementTypeInput_Misc);
    number(d, kIOHIDElementUsagePageKey, page);
    number(d, kIOHIDElementUsageKey, usage);
    number(d, kIOHIDElementMinKey, -127);
    number(d, kIOHIDElementMaxKey, 127);
    number(d, kIOHIDElementSizeKey, 8);
    CFDictionarySetValue(d, CFSTR(kIOHIDElementNameKey), CFSTR("Stick X"));
    IOHIDElementRef e = IOHIDElementCreateWithDictionary(NULL, d);
    CFRelease(d);
    return e;
}

static struct {
    int calls;
    void *context;
    IOReturn result;
    void *sender;
    void *item;
    IOHIDReportType type;
    uint32_t id;
    uint8_t *report;
    CFIndex length;
    uint8_t first;
} seen;

static void plain_callback(void *context, IOReturn result, void *sender)
{
    seen.calls++;
    seen.context = context;
    seen.result = result;
    seen.sender = sender;
}

static void value_callback(void *context, IOReturn result, void *sender, IOHIDValueRef value)
{
    plain_callback(context, result, sender);
    seen.item = value;
}

static void device_callback(void *context, IOReturn result, void *sender, IOHIDDeviceRef device)
{
    plain_callback(context, result, sender);
    seen.item = device;
}

static void multiple_callback(void *context, IOReturn result, void *sender, CFDictionaryRef multiple)
{
    plain_callback(context, result, sender);
    seen.item = (void *)multiple;
}

static void report_callback(void *context, IOReturn result, void *sender, IOHIDReportType type, uint32_t id, uint8_t *report,
                            CFIndex length)
{
    plain_callback(context, result, sender);
    seen.type = type;
    seen.id = id;
    seen.report = report;
    seen.length = length;
    seen.first = report && length ? report[0] : 0;
}

int main(void)
{
    IOHIDElementRef e = make_element(7, kHIDPage_GenericDesktop, kHIDUsage_GD_X);
    printf("element %s typeid %d\n", e ? "ok" : "null", e ? CFGetTypeID(e) == IOHIDElementGetTypeID() : -1);
    printf("cookie %u type %d coll %d page %u usage %u\n", (unsigned)(uintptr_t)IOHIDElementGetCookie(e), IOHIDElementGetType(e),
           IOHIDElementGetCollectionType(e), (unsigned)IOHIDElementGetUsagePage(e), (unsigned)IOHIDElementGetUsage(e));
    printf("logical %ld %ld physical %ld %ld\n", (long)IOHIDElementGetLogicalMin(e), (long)IOHIDElementGetLogicalMax(e),
           (long)IOHIDElementGetPhysicalMin(e), (long)IOHIDElementGetPhysicalMax(e));
    printf("report size %u count %u id %u unit %u exp %u\n", (unsigned)IOHIDElementGetReportSize(e),
           (unsigned)IOHIDElementGetReportCount(e), (unsigned)IOHIDElementGetReportID(e), (unsigned)IOHIDElementGetUnit(e),
           (unsigned)IOHIDElementGetUnitExponent(e));
    printf("flags rel %d wrap %d nonlin %d null %d pref %d array %d virt %d\n", IOHIDElementIsRelative(e),
           IOHIDElementIsWrapping(e), IOHIDElementIsNonLinear(e), IOHIDElementHasNullState(e), IOHIDElementHasPreferredState(e),
           IOHIDElementIsArray(e), IOHIDElementIsVirtual(e));
    show("name", IOHIDElementGetName(e));
    printf("device %p parent %p children %p\n", (void *)IOHIDElementGetDevice(e), (void *)IOHIDElementGetParent(e),
           (void *)IOHIDElementGetChildren(e));
    printf("setprop %d\n", IOHIDElementSetProperty(e, CFSTR("S32Key"), CFSTR("S32Value")));
    show("getprop", IOHIDElementGetProperty(e, CFSTR("S32Key")));
    IOHIDElementRef e2 = make_element(9, kHIDPage_Button, 1);
    IOHIDElementAttach(e, e2);
    CFArrayRef attached = IOHIDElementCopyAttached(e);
    printf("attached %ld same %d\n", attached ? (long)CFArrayGetCount(attached) : -1L,
           attached && CFArrayGetCount(attached) ? CFArrayGetValueAtIndex(attached, 0) == e2 : -1);
    if (attached) CFRelease(attached);
    IOHIDElementDetach(e, e2);
    attached = IOHIDElementCopyAttached(e);
    printf("detached %ld\n", attached ? (long)CFArrayGetCount(attached) : -1L);
    if (attached) CFRelease(attached);

    // Guest times are nanoseconds; a whole number of host ticks (125 ns = 3 ticks here) survives the round trip.
    IOHIDValueRef v = IOHIDValueCreateWithIntegerValue(NULL, e, 123456789000ULL, 64);
    printf("value %s typeid %d\n", v ? "ok" : "null", v ? CFGetTypeID(v) == IOHIDValueGetTypeID() : -1);
    printf("int %ld len %ld ts %llu elem %d\n", (long)IOHIDValueGetIntegerValue(v), (long)IOHIDValueGetLength(v),
           (unsigned long long)IOHIDValueGetTimeStamp(v), IOHIDValueGetElement(v) == e);
    double scaled = IOHIDValueGetScaledValue(v, kIOHIDValueScaleTypePhysical);
    printf("scaled nan %d\n", scaled != scaled);
    CFRelease(v);
    uint8_t raw[4] = {0x81, 0x02, 0x03, 0x04};
    v = IOHIDValueCreateWithBytes(NULL, e, 125, raw, 4);
    const uint8_t *p = IOHIDValueGetBytePtr(v);
    printf("bytes ts %llu len %ld pointer %d copy %d stable %d\n", (unsigned long long)IOHIDValueGetTimeStamp(v),
           (long)IOHIDValueGetLength(v), p != NULL, p != raw, IOHIDValueGetBytePtr(v) == p);
    CFRelease(v);
    v = IOHIDValueCreateWithBytesNoCopy(NULL, e, 78, raw, 1);
    printf("nocopy same %d\n", IOHIDValueGetBytePtr(v) == raw);
    CFRelease(v);

    IOHIDManagerRef m = IOHIDManagerCreate(NULL, kIOHIDOptionsTypeNone);
    printf("manager %s typeid %d\n", m ? "ok" : "null", m ? CFGetTypeID(m) == IOHIDManagerGetTypeID() : -1);
    CFMutableDictionaryRef match = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    number(match, kIOHIDVendorIDKey, 0xfffe);
    number(match, kIOHIDProductIDKey, 0xfffd);
    IOHIDManagerSetDeviceMatching(m, match);
    CFSetRef devices = IOHIDManagerCopyDevices(m);
    printf("devices %ld\n", devices ? (long)CFSetGetCount(devices) : -1L);
    if (devices) CFRelease(devices);
    CFArrayRef multiple = CFArrayCreate(NULL, (const void **)&match, 1, &kCFTypeArrayCallBacks);
    IOHIDManagerSetDeviceMatchingMultiple(m, multiple);
    devices = IOHIDManagerCopyDevices(m);
    printf("devices multiple %ld\n", devices ? (long)CFSetGetCount(devices) : -1L);
    if (devices) CFRelease(devices);
    IOHIDManagerSetInputValueMatching(m, match);
    IOHIDManagerSetInputValueMatchingMultiple(m, multiple);
    printf("setprop %d\n", IOHIDManagerSetProperty(m, CFSTR("S32Key"), CFSTR("S32Value")));
    show("getprop", IOHIDManagerGetProperty(m, CFSTR("S32Key")));
    IOHIDManagerRegisterDeviceMatchingCallback(m, device_callback, (void *)0x1111);
    IOHIDManagerRegisterDeviceRemovalCallback(m, device_callback, (void *)0x2222);
    IOHIDManagerRegisterInputValueCallback(m, value_callback, (void *)0x3333);
    IOHIDManagerRegisterInputReportCallback(m, report_callback, (void *)0x4444);
    IOHIDManagerScheduleWithRunLoop(m, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    IOHIDManagerUnscheduleFromRunLoop(m, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    IOHIDManagerRegisterDeviceMatchingCallback(m, NULL, NULL);
    IOHIDManagerRegisterInputValueCallback(m, NULL, NULL);
    printf("callbacks during run %d\n", seen.calls);
    printf("open headless %08x close %08x\n", IOHIDManagerOpen(m, kIOHIDOptionsTypeNone), IOHIDManagerClose(m, kIOHIDOptionsTypeNone));
    IOHIDManagerRef early = IOHIDManagerCreate(NULL, kIOHIDOptionsTypeNone);
    IOReturn opened = IOHIDManagerOpen(early, kIOHIDOptionsTypeNone);
    IOHIDManagerSetDeviceMatchingMultiple(early, multiple);
    CFSetRef none = IOHIDManagerCopyDevices(early);
    printf("open before matching %08x devices %ld close %08x\n", opened, none ? (long)CFSetGetCount(none) : -1L,
           IOHIDManagerClose(early, kIOHIDOptionsTypeNone));
    if (none) CFRelease(none);
    CFRelease(early);
    printf("device create 0 %p\n", (void *)IOHIDDeviceCreate(NULL, MACH_PORT_NULL));
    printf("queue null device %p transaction null device %p\n", (void *)IOHIDQueueCreate(NULL, NULL, 8, 0),
           (void *)IOHIDTransactionCreate(NULL, NULL, kIOHIDTransactionDirectionTypeInput, 0));
    uint8_t report[8];
    CFIndex report_length = sizeof(report);
    printf("null device report %08x length %ld\n", IOHIDDeviceGetReport(NULL, kIOHIDReportTypeInput, 0, report, &report_length),
           (long)report_length);
    IOHIDManagerSaveToPropertyDomain(m, CFSTR("com.example.s32.hid"), kCFPreferencesCurrentUser, kCFPreferencesAnyHost, 0);
    CFPropertyListRef saved =
        CFPreferencesCopyValue(CFSTR("S32Key"), CFSTR("com.example.s32.hid"), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    show("saved", saved);
    if (saved) CFRelease(saved);
    printf("type ids distinct %d\n", IOHIDDeviceGetTypeID() != IOHIDQueueGetTypeID() &&
                                         IOHIDQueueGetTypeID() != IOHIDTransactionGetTypeID() && IOHIDDeviceGetTypeID() != 0);

    v = IOHIDValueCreateWithIntegerValue(NULL, e, 5, 3);
    s32_iohid_test_callback(0, plain_callback, (void *)0x5555, m, NULL, kIOReturnSuccess, NULL, 0);
    printf("plain calls %d context %p result %x sender %d\n", seen.calls, seen.context, seen.result, seen.sender == m);
    s32_iohid_test_callback(1, value_callback, (void *)0x6666, m, v, kIOReturnTimeout, NULL, 0);
    printf("value context %p result %x sender %d value %d\n", seen.context, seen.result, seen.sender == m, seen.item == v);
    s32_iohid_test_callback(2, device_callback, (void *)0x7777, m, NULL, kIOReturnSuccess, NULL, 0);
    printf("device context %p sender %d device %p\n", seen.context, seen.sender == m, seen.item);
    CFDictionaryRef values = CFDictionaryCreate(NULL, (const void **)&e, (const void **)&v, 1, &kCFTypeDictionaryKeyCallBacks,
                                                &kCFTypeDictionaryValueCallBacks);
    s32_iohid_test_callback(3, multiple_callback, (void *)0x8888, m, values, kIOReturnSuccess, NULL, 0);
    printf("multiple context %p dictionary %d lookup %d\n", seen.context, seen.item == values,
           seen.item && CFDictionaryGetValue(seen.item, e) == v);
    uint8_t buffer[6] = {9, 8, 7, 6, 5, 4};
    s32_iohid_test_callback(4, report_callback, (void *)0x9999, m, NULL, kIOReturnSuccess, buffer, 6);
    printf("report in guest context %p type %d id %u same %d length %ld first %u\n", seen.context, (int)seen.type, seen.id,
           seen.report == buffer, (long)seen.length, seen.first);
    s32_iohid_test_callback(5, report_callback, (void *)0xaaaa, m, NULL, kIOReturnSuccess, buffer, 6);
    printf("report copied context %p copy %d length %ld bytes %d\n", seen.context, seen.report != buffer, (long)seen.length,
           seen.first == 9);
    printf("total calls %d\n", seen.calls);

    CFRelease(values);
    CFRelease(v);
    CFRelease(multiple);
    CFRelease(match);
    CFRelease(m);
    CFRelease(e2);
    CFRelease(e);
    return 0;
}
