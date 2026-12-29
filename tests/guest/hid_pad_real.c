// sdk: 10.6
/* The pads of today as they are, for programs that know them. */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDLib.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <stdio.h>

int s32_iohid_test_report(int pad, const uint8_t *bytes, CFIndex length);

static int property(IOHIDDeviceRef d, CFStringRef key)
{
    CFNumberRef v = IOHIDDeviceGetProperty(d, key);
    int n = -1;
    if (v) CFNumberGetValue(v, kCFNumberIntType, &n);
    return n;
}

static void device_found(void *context, IOReturn result, void *sender, IOHIDDeviceRef d)
{
    char name[64] = "";
    CFStringGetCString(IOHIDDeviceGetProperty(d, CFSTR(kIOHIDProductKey)), name, sizeof(name), kCFStringEncodingUTF8);
    CFArrayRef all = IOHIDDeviceCopyMatchingElements(d, NULL, 0);
    printf("%04x:%04x %s, %d-byte reports\n", property(d, CFSTR(kIOHIDVendorIDKey)), property(d, CFSTR(kIOHIDProductIDKey)), name,
           property(d, CFSTR(kIOHIDMaxInputReportSizeKey)));
    for (CFIndex k = 0; k < CFArrayGetCount(all); ++k) {
        IOHIDElementRef e = (IOHIDElementRef)CFArrayGetValueAtIndex(all, k);
        if (IOHIDElementGetType(e) > kIOHIDElementTypeInput_ScanCodes || IOHIDElementGetUsagePage(e) == kHIDPage_Button) continue;
        printf("  %x:%x, %d to %d, %d bits, null %d\n", (unsigned)IOHIDElementGetUsagePage(e), (unsigned)IOHIDElementGetUsage(e),
               (int)IOHIDElementGetLogicalMin(e), (int)IOHIDElementGetLogicalMax(e), (int)IOHIDElementGetReportSize(e), IOHIDElementHasNullState(e));
    }
}

static void value_came(void *context, IOReturn result, void *sender, IOHIDValueRef v)
{
    IOHIDElementRef e = IOHIDValueGetElement(v);
    printf("  %x:%x = %d\n", (unsigned)IOHIDElementGetUsagePage(e), (unsigned)IOHIDElementGetUsage(e), (int)IOHIDValueGetIntegerValue(v));
}

int main(void)
{
    IOHIDManagerRef m = IOHIDManagerCreate(NULL, kIOHIDOptionsTypeNone);
    int page = 1, usage = 5;
    const void *keys[] = {CFSTR(kIOHIDDeviceUsagePageKey), CFSTR(kIOHIDDeviceUsageKey)};
    const void *values[] = {CFNumberCreate(NULL, kCFNumberIntType, &page), CFNumberCreate(NULL, kCFNumberIntType, &usage)};
    IOHIDManagerSetDeviceMatching(m, CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    IOHIDManagerRegisterDeviceMatchingCallback(m, device_found, NULL);
    IOHIDManagerRegisterInputValueCallback(m, value_came, NULL);
    IOHIDManagerScheduleWithRunLoop(m, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    IOHIDManagerOpen(m, 0);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    static const uint8_t start[] = {1, 0xeb, 0x7e, 0x5f, 0x80, 0xeb, 0x7f, 0x85, 0x80, 0, 0, 0, 0, 0, 0, 8, 0};
    printf("Start\n");
    s32_iohid_test_report(0, start, sizeof(start));
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    return 0;
}
