// sdk: 10.6
// The mouse and the keyboard read through a HID plug-in interface, as games did before IOHIDManager: values asked for one
// by one, queues that are polled and queues that call back.
#include <ApplicationServices/ApplicationServices.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <IOKit/hid/IOHIDLib.h>
#include <IOKit/hid/IOHIDUsageTables.h>
#include <mach/mach_time.h>
#include <stdio.h>
#include <unistd.h>

typedef IOHIDDeviceInterface122 **Device;
typedef IOHIDQueueInterface **Queue;

static int number(CFDictionaryRef d, CFStringRef key)
{
    int v = -1;
    CFTypeRef n = CFDictionaryGetValue(d, key);
    if (n && CFGetTypeID(n) == CFNumberGetTypeID()) CFNumberGetValue(n, kCFNumberIntType, &v);
    return v;
}

static IOHIDElementCookie search(CFArrayRef list, int page, int usage)
{
    for (CFIndex k = 0; list && k < CFArrayGetCount(list); ++k) {
        CFDictionaryRef d = CFArrayGetValueAtIndex(list, k);
        CFTypeRef below = CFDictionaryGetValue(d, CFSTR(kIOHIDElementKey));
        IOHIDElementCookie found = below ? search(below, page, usage) : 0;
        if (found) return found;
        if (number(d, CFSTR(kIOHIDElementUsagePageKey)) == page && number(d, CFSTR(kIOHIDElementUsageKey)) == usage &&
            number(d, CFSTR(kIOHIDElementTypeKey)) <= kIOHIDElementTypeInput_ScanCodes)
            return (IOHIDElementCookie)(uintptr_t)number(d, CFSTR(kIOHIDElementCookieKey));
    }
    return 0;
}

static Device device_with(int usage, int page, int wanted, IOHIDElementCookie *cookie)
{
    CFMutableDictionaryRef match = IOServiceMatching(kIOHIDDeviceKey);
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberIntType, &usage);
    int desktop = kHIDPage_GenericDesktop;
    CFNumberRef p = CFNumberCreate(NULL, kCFNumberIntType, &desktop);
    CFDictionarySetValue(match, CFSTR(kIOHIDPrimaryUsageKey), n);
    CFDictionarySetValue(match, CFSTR(kIOHIDPrimaryUsagePageKey), p);
    io_iterator_t all = 0;
    IOServiceGetMatchingServices(kIOMasterPortDefault, match, &all);
    Device device = NULL;
    for (io_object_t service; !device && (service = IOIteratorNext(all)); IOObjectRelease(service)) {
        CFMutableDictionaryRef properties = NULL;
        IORegistryEntryCreateCFProperties(service, &properties, NULL, 0);
        CFArrayRef list = properties ? CFDictionaryGetValue(properties, CFSTR(kIOHIDElementKey)) : NULL;
        *cookie = search(list, page, wanted);
        IOCFPlugInInterface **plugin = NULL;
        SInt32 score = 0;
        if (!*cookie || IOCreatePlugInInterfaceForService(service, kIOHIDDeviceUserClientTypeID, kIOCFPlugInInterfaceID, &plugin, &score)) continue;
        Device refused = (Device)1;
        HRESULT no = (*plugin)->QueryInterface(plugin, CFUUIDGetUUIDBytes(CFUUIDGetConstantUUIDWithBytes(NULL, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16)), (LPVOID)&refused);
        HRESULT yes = (*plugin)->QueryInterface(plugin, CFUUIDGetUUIDBytes(kIOHIDDeviceInterfaceID122), (LPVOID)&device);
        printf("another interface %x %d, the device's %x %d\n", (unsigned)no, refused != NULL, (unsigned)yes, device != NULL);
        IODestroyPlugInInterface(plugin);
    }
    return device;
}

static void press(int button, int down)
{
    static const CGEventType types[2][2] = {{kCGEventLeftMouseUp, kCGEventLeftMouseDown}, {kCGEventRightMouseUp, kCGEventRightMouseDown}};
    CGEventRef e = CGEventCreateMouseEvent(NULL, types[button][down], CGPointMake(200, 200), button ? kCGMouseButtonRight : kCGMouseButtonLeft);
    CGEventPost(kCGHIDEventTap, e);
    CFRelease(e);
    usleep(50000);
}

static void type(int code, int down)
{
    CGEventRef e = CGEventCreateKeyboardEvent(NULL, code, down);
    CGEventPost(kCGHIDEventTap, e);
    CFRelease(e);
    usleep(50000);
}

static int is(Device d, IOHIDElementCookie cookie)
{
    IOHIDEventStruct e = {-1, 0, -1};
    IOReturn r = (*d)->getElementValue(d, cookie, &e);
    return r ? (int)r : e.elementCookie == cookie && !e.longValueSize ? e.value : -2;
}

static void drain(const char *label, Queue q, IOHIDElementCookie cookie)
{
    IOHIDEventStruct e;
    AbsoluteTime zero = {0, 0};
    IOReturn r;
    uint64_t now = mach_absolute_time();
    mach_timebase_info_data_t base;
    mach_timebase_info(&base);
    printf("%s:", label);
    while (!(r = (*q)->getNextEvent(q, &e, zero, 0))) {
        uint64_t when;
        memcpy(&when, &e.timestamp, 8);
        double age = ((double)now - (double)when) * base.numer / base.denom / 1e9;
        printf(" %d%s%s", (int)e.value, e.elementCookie == cookie ? "" : " of another", age >= 0 && age < 5 ? "" : " long ago");
    }
    printf(", then %x\n", r);
}

static IOHIDElementCookie followed;
static int right_target;
static void called(void *target, IOReturn result, void *refcon, void *sender)
{
    right_target = target == (void *)0x11 && refcon == (void *)0x22 && !result;
    drain("  called back", sender, followed);
}

int main(void)
{
    IOHIDElementCookie button, second = 0, key;
    Device mouse = device_with(kHIDUsage_GD_Mouse, kHIDPage_Button, 1, &button);
    if (!mouse) return printf("no mouse\n"), 0;
    CFArrayRef list = NULL;
    printf("elements %x", (*mouse)->copyMatchingElements(mouse, NULL, &list));
    printf(" button %d", search(list, kHIDPage_Button, 1) == button);
    second = search(list, kHIDPage_Button, 2);
    printf(" x %d\n", search(list, kHIDPage_GenericDesktop, kHIDUsage_GD_X) != 0);
    if (list) CFRelease(list);
    printf("before open: value %x close %x\n", is(mouse, button), (*mouse)->close(mouse));
    printf("open %x\n", (*mouse)->open(mouse, 0));
    printf("no such element %x\n", is(mouse, (IOHIDElementCookie)0x7fffff));
    printf("button %d", is(mouse, button));
    press(0, 1);
    printf(" pressed %d", is(mouse, button));
    press(1, 1);
    printf(" the right one too %d", second ? is(mouse, second) : 1);
    press(1, 0);
    press(0, 0);
    printf(" let go %d\n", is(mouse, button));

    Queue q = (*mouse)->allocQueue(mouse);
    printf("queue %d create %x", q != NULL, (*q)->create(q, 0, 8));
    printf(" has %d add %x has %d", (*q)->hasElement(q, button), (*q)->addElement(q, button, 0), (*q)->hasElement(q, button));
    printf(" start %x\n", (*q)->start(q));
    drain("nothing yet", q, button);
    press(0, 1);
    press(0, 0);
    press(1, 1);
    press(1, 0);
    drain("a click", q, button);
    (*q)->stop(q);
    press(0, 1);
    press(0, 0);
    drain("stopped", q, button);
    printf("dispose %x release %d\n", (*q)->dispose(q), (int)(*q)->Release(q));

    q = (*mouse)->allocQueue(mouse);
    CFRunLoopSourceRef source = NULL;
    IOHIDCallbackFunction back = NULL;
    void *target = NULL, *refcon = NULL;
    (*q)->create(q, 0, 8);
    (*q)->addElement(q, button, 0);
    printf("source %x %d", (*q)->createAsyncEventSource(q, &source), source != NULL && (*q)->getAsyncEventSource(q) == source);
    printf(" callout %x", (*q)->setEventCallout(q, called, (void *)0x11, (void *)0x22));
    (*q)->getEventCallout(q, &back, &target, &refcon);
    printf(" %d\n", back == called && target == (void *)0x11 && refcon == (void *)0x22);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    (*q)->start(q);
    followed = button;
    press(0, 1);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
    press(0, 0);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
    printf("the callback's arguments %d\n", right_target);
    CFRunLoopRemoveSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    CFRelease(source);
    printf("the source is still the queue's %d\n", (*q)->getAsyncEventSource(q) == source);
    (*q)->stop(q);
    (*q)->dispose(q);
    (*q)->Release(q);

    q = (*mouse)->allocQueue(mouse);
    (*q)->create(q, 0, 8);
    (*q)->addElement(q, button, 0);
    printf("close %x", (*mouse)->close(mouse));
    printf(" start while closed %x", (*q)->start(q));
    printf(" open %x\n", (*mouse)->open(mouse, 0));
    press(0, 1);
    press(0, 0);
    drain("a click", q, button);
    source = NULL;
    (*mouse)->createAsyncEventSource(mouse, &source);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    CFRunLoopRemoveSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    CFRelease(source);
    printf("close %x release %d\n", (*mouse)->close(mouse), (int)(*mouse)->Release(mouse));
    press(0, 1);
    press(0, 0);
    (*q)->stop(q);
    printf("the queue without its device: dispose %x", (*q)->dispose(q));
    drain("", q, button);
    (*q)->Release(q);

    Device keyboard = device_with(kHIDUsage_GD_Keyboard, kHIDPage_KeyboardOrKeypad, kHIDUsage_KeyboardSpacebar, &key);
    if (!keyboard) return printf("no keyboard\n"), 0;
    (*keyboard)->open(keyboard, 0);
    printf("space %d", is(keyboard, key));
    type(49, 1);
    printf(" pressed %d", is(keyboard, key));
    type(49, 0);
    printf(" let go %d\n", is(keyboard, key));
    (*keyboard)->close(keyboard);
    (*keyboard)->Release(keyboard);
    return 0;
}
