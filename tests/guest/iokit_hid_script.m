// sdk: 10.6
// The hidkey action of S32_INPUT_SCRIPT, for a keyboard that a program has opened by itself, without an IOHIDManager's callback.
#import <AppKit/AppKit.h>
#include <IOKit/hid/IOHIDLib.h>
#include <stdio.h>

static int values;
static void came(void *context, IOReturn result, void *sender, IOHIDValueRef v)
{
    IOHIDElementRef e = IOHIDValueGetElement(v);
    printf("usage %d/%d now %ld\n", (int)IOHIDElementGetUsagePage(e), (int)IOHIDElementGetUsage(e), (long)IOHIDValueGetIntegerValue(v));
    if (++values == 2) [NSApp terminate:nil];
}

int main(void)
{
    [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    IOHIDManagerRef m = IOHIDManagerCreate(NULL, 0);
    IOHIDManagerSetDeviceMatching(m, NULL);
    CFSetRef set = IOHIDManagerCopyDevices(m);
    const void *all[128];
    int n = set && CFSetGetCount(set) <= 128 ? (int)CFSetGetCount(set) : 0;
    if (n) CFSetGetValues(set, all);
    for (int k = 0; k < n; ++k) {
        IOHIDDeviceRef d = (IOHIDDeviceRef)all[k];
        if (!IOHIDDeviceConformsTo(d, kHIDPage_GenericDesktop, kHIDUsage_GD_Keyboard)) continue;
        IOHIDDeviceRegisterInputValueCallback(d, came, NULL);
        IOHIDDeviceScheduleWithRunLoop(d, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        printf("open %x\n", IOHIDDeviceOpen(d, 0));
        break;
    }
    [NSApp performSelector:@selector(terminate:) withObject:nil afterDelay:10];
    [NSApp run];
    return 0;
}
