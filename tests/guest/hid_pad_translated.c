// sdk: 10.6
/* A program from before the pads of today knows them by vendor and product: they come as the wired Xbox 360 controller. */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDLib.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <stdio.h>
#include <stdlib.h>

int s32_iohid_test_report(int pad, const uint8_t *bytes, CFIndex length);
int s32_iohid_test_connect(int pad, int connected);

static CFNumberRef number(int v) { return CFNumberCreate(NULL, kCFNumberIntType, &v); }

static CFDictionaryRef two(CFStringRef a, int x, CFStringRef b, int y)
{
    const void *keys[] = {a, b}, *values[] = {number(x), number(y)};
    return CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static int property(IOHIDDeviceRef d, CFStringRef key)
{
    CFTypeRef v = IOHIDDeviceGetProperty(d, key);
    int n = -1;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberIntType, &n);
    return n;
}

static IOHIDDeviceRef devices[4];
static int found, lost, reports, available;

static int which(IOHIDDeviceRef d)
{
    for (int k = 0; k < found; ++k) if (devices[k] == d) return k;
    return -1;
}

static void device_found(void *context, IOReturn result, void *sender, IOHIDDeviceRef d)
{
    char text[128] = "";
    if (which(d) >= 0) printf("the same device again\n");
    devices[found++] = (IOHIDDeviceRef)CFRetain(d);
    CFStringRef name = IOHIDDeviceGetProperty(d, CFSTR(kIOHIDProductKey)), maker = IOHIDDeviceGetProperty(d, CFSTR(kIOHIDManufacturerKey));
    printf("found: device %d, sender %d, %04x:%04x, version %d, usage %d:%d\n", CFGetTypeID(d) == IOHIDDeviceGetTypeID(),
           sender == context, property(d, CFSTR(kIOHIDVendorIDKey)), property(d, CFSTR(kIOHIDProductIDKey)),
           property(d, CFSTR(kIOHIDVersionNumberKey)), property(d, CFSTR(kIOHIDPrimaryUsagePageKey)), property(d, CFSTR(kIOHIDPrimaryUsageKey)));
    CFStringGetCString(maker, text, sizeof(text), kCFStringEncodingUTF8);
    printf("  %s - ", text);
    CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
    printf("%s, %d-byte reports\n", text, property(d, CFSTR(kIOHIDMaxInputReportSizeKey)));
}

static void device_lost(void *context, IOReturn result, void *sender, IOHIDDeviceRef d)
{
    ++lost;
    printf("lost pad %d\n", which(d));
}

static void value_came(void *context, IOReturn result, void *sender, IOHIDValueRef v)
{
    IOHIDElementRef e = IOHIDValueGetElement(v);
    printf("  pad %d%s %x:%x = %d\n", which(IOHIDElementGetDevice(e)), sender == IOHIDElementGetDevice(e) ? "" : " from another",
           (unsigned)IOHIDElementGetUsagePage(e), (unsigned)IOHIDElementGetUsage(e), (int)IOHIDValueGetIntegerValue(v));
}

static int last_a, last_x, kept;
static void keep_last(void *context, IOReturn result, void *sender, IOHIDValueRef v)
{
    IOHIDElementRef e = IOHIDValueGetElement(v);
    ++kept;
    if (IOHIDElementGetUsagePage(e) == kHIDPage_Button) last_a = (int)IOHIDValueGetIntegerValue(v);
    else last_x = (int)IOHIDValueGetIntegerValue(v);
}

static void device_value(void *context, IOReturn result, void *sender, IOHIDValueRef v) { ++*(int *)context; }

static uint8_t buffer[20];
static void report_came(void *context, IOReturn result, void *sender, IOHIDReportType type, uint32_t id, uint8_t *report, CFIndex n)
{
    ++reports;
    printf("  report %u of %d bytes, in the program's buffer %d, starts %02x %02x\n", (unsigned)id, (int)n, report == buffer, report[0], report[1]);
}
static void queue_ready(void *context, IOReturn result, void *sender) { ++available; }

static void run(void) { CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false); }

static void send(const char *what, int pad, const char *hex)
{
    uint8_t bytes[96];
    int n = 0;
    for (unsigned v; sscanf(hex, "%2x", &v) == 1; hex += 2) bytes[n++] = (uint8_t)v;
    printf("%s\n", what);
    s32_iohid_test_report(pad, bytes, n);
    run();
}

static IOHIDElementRef element(IOHIDDeviceRef d, int page, int usage)
{
    CFArrayRef a = IOHIDDeviceCopyMatchingElements(d, two(CFSTR(kIOHIDElementUsagePageKey), page, CFSTR(kIOHIDElementUsageKey), usage), 0);
    return a && CFArrayGetCount(a) ? (IOHIDElementRef)CFArrayGetValueAtIndex(a, 0) : NULL;
}

int main(void)
{
    IOHIDManagerRef m = IOHIDManagerCreate(NULL, kIOHIDOptionsTypeNone);
    const void *kinds[] = {two(CFSTR(kIOHIDDeviceUsagePageKey), 1, CFSTR(kIOHIDDeviceUsageKey), 5),
                           two(CFSTR(kIOHIDDeviceUsagePageKey), 1, CFSTR(kIOHIDDeviceUsageKey), 4)};
    IOHIDManagerSetDeviceMatching(m, two(CFSTR(kIOHIDVendorIDKey), 0x045e, CFSTR(kIOHIDProductIDKey), 0x0b13));
    IOHIDManagerOpen(m, 0);
    CFSetRef set = IOHIDManagerCopyDevices(m);
    printf("by its real product: %d\n", set ? (int)CFSetGetCount(set) : 0);

    IOHIDManagerSetDeviceMatchingMultiple(m, CFArrayCreate(NULL, kinds, 2, &kCFTypeArrayCallBacks));
    IOHIDManagerRegisterDeviceMatchingCallback(m, device_found, m);
    IOHIDManagerRegisterDeviceRemovalCallback(m, device_lost, m);
    IOHIDManagerRegisterInputValueCallback(m, value_came, m);
    IOHIDManagerScheduleWithRunLoop(m, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    set = IOHIDManagerCopyDevices(m);
    printf("%d pads\n", set ? (int)CFSetGetCount(set) : 0);
    run();
    if (found < 2) return 1;

    IOHIDDeviceRef d = devices[0];
    CFArrayRef all = IOHIDDeviceCopyMatchingElements(d, NULL, 0);
    for (CFIndex k = 0; k < CFArrayGetCount(all); ++k) {
        IOHIDElementRef e = (IOHIDElementRef)CFArrayGetValueAtIndex(all, k);
        CFArrayRef children = IOHIDElementGetChildren(e);
        printf("%d: type %d, %x:%x, %d to %d, %d bits, parent %d, children %d\n", (int)IOHIDElementGetCookie(e), (int)IOHIDElementGetType(e),
               (unsigned)IOHIDElementGetUsagePage(e), (unsigned)IOHIDElementGetUsage(e), (int)IOHIDElementGetLogicalMin(e),
               (int)IOHIDElementGetLogicalMax(e), (int)IOHIDElementGetReportSize(e),
               IOHIDElementGetParent(e) ? (int)IOHIDElementGetCookie(IOHIDElementGetParent(e)) : 0, children ? (int)CFArrayGetCount(children) : 0);
    }

    /* the bytes that a real Xbox Wireless Controller sent for its Start, Back and Share buttons, and others laid out like them */
    send("sticks near the middle, Start", 0, "01eb7e5f80eb7f85800000000000000800");
    send("Back", 0, "01eb7e5f80eb7f85800000000000000400");
    send("Share, which the old pad does not have", 0, "01eb7e5f80eb7f85800000000000000001");
    send("A, X, right shoulder, up and right on the cross", 0, "01eb7e5f80eb7f85800000000002890000");
    send("left stick up and left, right stick down, both triggers", 0, "0100000000ff7fffffff03000200000000");
    send("the same again", 0, "0100000000ff7fffffff03000200000000");
    send("let go", 0, "010080008000800080000000000000000000");
    send("DualSense: Cross, L1, left on the cross", 1, "0180808080260100" "0000");
    send("DualSense: PS, Options, half pulled L2, right stick up", 1, "0180808000082001" "8000");
    send("DualSense in full reports: Triangle, R3, down", 1, "31108080808000ff0184800000000000");
    send("let go", 1, "018080808008000000" "00");

    IOHIDElementRef a = element(d, 9, 1), x = element(d, 1, 0x30);
    IOHIDValueRef v = NULL;
    int seen = 0;
    send("held A, stick right", 0, "01ffff0080008000800000000000010000");
    printf("asked: %x, A %d", (unsigned)IOHIDDeviceGetValue(d, a, &v), v ? (int)IOHIDValueGetIntegerValue(v) : -1);
    printf(", %x, X %d", (unsigned)IOHIDDeviceGetValue(d, x, &v), v ? (int)IOHIDValueGetIntegerValue(v) : -1);
    printf(", length %d, value %d\n", (int)IOHIDValueGetLength(v), CFGetTypeID(v) == IOHIDValueGetTypeID());
    IOHIDElementSetProperty(x, CFSTR(kIOHIDElementCalibrationMinKey), number(-100));
    IOHIDElementSetProperty(x, CFSTR(kIOHIDElementCalibrationMaxKey), number(100));
    printf("scaled %.0f, calibrated %.0f\n", IOHIDValueGetScaledValue(v, kIOHIDValueScaleTypePhysical),
           IOHIDValueGetScaledValue(v, kIOHIDValueScaleTypeCalibrated));

    IOHIDValueRef again = NULL;
    uint64_t when = IOHIDValueGetTimeStamp(v);
    for (int k = 0; k < 100000; ++k) IOHIDDeviceGetValue(d, x, &again);
    printf("polled: value %d, same time %d\n", (int)IOHIDValueGetIntegerValue(again), when && IOHIDValueGetTimeStamp(again) == when);

    IOHIDManagerRegisterInputValueCallback(m, keep_last, NULL);
    for (int k = 0; k <= 3000; ++k) {
        uint8_t bytes[17] = {1, (uint8_t)(k * 20), (uint8_t)(k * 20 >> 8), 0, 0x80, 0, 0x80, 0, 0x80, 0, 0, 0, 0, 0, (uint8_t)(k & 1), 0, 0};
        s32_iohid_test_report(0, bytes, sizeof(bytes));
    }
    run();
    printf("after 3001 reports at once: A %d, X %d, some steps %d\n", last_a, last_x, kept > 100 && kept <= 1024);
    send("held A, stick right", 0, "01ffff0080008000800000000000010000");

    IOHIDManagerRegisterInputValueCallback(m, NULL, NULL);
    IOHIDDeviceRegisterInputValueCallback(d, device_value, &seen);
    IOHIDDeviceRegisterInputReportCallback(d, buffer, sizeof(buffer), report_came, NULL);
    IOHIDQueueRef q = IOHIDQueueCreate(NULL, d, 8, 0);
    IOHIDQueueAddElement(q, a);
    IOHIDQueueRegisterValueAvailableCallback(q, queue_ready, NULL);
    IOHIDQueueScheduleWithRunLoop(q, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    IOHIDQueueStart(q);
    printf("queue of the pad %d, has A %d, X %d\n", IOHIDQueueGetDevice(q) == d, IOHIDQueueContainsElement(q, a), IOHIDQueueContainsElement(q, x));
    send("A let go, B pressed", 0, "01ffff0080008000800000000000020000");
    printf("the device's callback %d, the queue's %d\n", seen, available > 0);
    while ((v = IOHIDQueueCopyNextValue(q))) {
        printf("queued %x:%x = %d\n", (unsigned)IOHIDElementGetUsagePage(IOHIDValueGetElement(v)),
               (unsigned)IOHIDElementGetUsage(IOHIDValueGetElement(v)), (int)IOHIDValueGetIntegerValue(v));
        CFRelease(v);
    }
    CFRelease(q);
    CFIndex n = sizeof(buffer);
    printf("report asked for: %x, %d bytes, buttons %02x\n", (unsigned)IOHIDDeviceGetReport(d, kIOHIDReportTypeInput, 0, buffer, &n), (int)n, buffer[3]);
    printf("report sent: %x\n", (unsigned)IOHIDDeviceSetReport(d, kIOHIDReportTypeOutput, 0, buffer, 3));

    s32_iohid_test_connect(0, 0);
    run();
    set = IOHIDManagerCopyDevices(m);
    printf("%d pad left\n", (int)CFSetGetCount(set));
    s32_iohid_test_connect(0, 1);
    run();
    IOHIDManagerRegisterInputValueCallback(m, value_came, m);
    seen = 0;
    send("back as another device: A", 0, "010080008000800080000000000001000000");
    printf("calls for the device that went away %d\n", seen);
    IOHIDManagerClose(m, 0);
    send("closed", 0, "010080008000800080000000000000000000");
    printf("%d reports\n", reports);
    return 0;
}
