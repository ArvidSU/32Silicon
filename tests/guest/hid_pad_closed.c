// sdk: 10.6
/* Closing or unscheduling a manager takes it and its devices off the run loop, and only an open manager gets values. The first
   line is what a Mac answers for its mice, with each 1 being their number. */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDLib.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <stdio.h>

int s32_iohid_test_report(int pad, const uint8_t *bytes, CFIndex length);
int s32_iohid_test_connect(int pad, int connected);

struct record { int found, lost, values, device_lost, device_values; IOHIDDeviceRef device; int schedules, closes; };

#define OTHER_MODE CFSTR("another mode")

static void device_lost(void *context, IOReturn result, void *sender) { ++((struct record *)context)->device_lost; }
static void device_value(void *context, IOReturn result, void *sender, IOHIDValueRef v) { ++((struct record *)context)->device_values; }
static void lost(void *context, IOReturn result, void *sender, IOHIDDeviceRef d) { ++((struct record *)context)->lost; }
static void value(void *context, IOReturn result, void *sender, IOHIDValueRef v)
{
    struct record *r = context;
    ++r->values;
    if (sender != r->device) printf("a value of another manager's device\n");
}

static void found(void *context, IOReturn result, void *sender, IOHIDDeviceRef d)
{
    struct record *r = context;
    ++r->found;
    r->device = d;
    IOHIDDeviceRegisterRemovalCallback(d, device_lost, r);
    IOHIDDeviceRegisterInputValueCallback(d, device_value, r);
    if (r->schedules) IOHIDDeviceScheduleWithRunLoop(d, CFRunLoopGetCurrent(), OTHER_MODE);
    if (r->closes) IOHIDManagerClose(sender, 0);
}

static void run(void)
{
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
    CFRunLoopRunInMode(OTHER_MODE, 0.02, false);
}

static IOHIDManagerRef manager(struct record *r)
{
    int page = 1, usage = 5;
    const void *keys[] = {CFSTR(kIOHIDDeviceUsagePageKey), CFSTR(kIOHIDDeviceUsageKey)};
    const void *vals[] = {CFNumberCreate(NULL, kCFNumberIntType, &page), CFNumberCreate(NULL, kCFNumberIntType, &usage)};
    IOHIDManagerRef m = IOHIDManagerCreate(NULL, 0);
    IOHIDManagerSetDeviceMatching(m, CFDictionaryCreate(NULL, keys, vals, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    IOHIDManagerRegisterDeviceMatchingCallback(m, found, r);
    IOHIDManagerRegisterDeviceRemovalCallback(m, lost, r);
    IOHIDManagerRegisterInputValueCallback(m, value, r);
    IOHIDManagerScheduleWithRunLoop(m, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    return m;
}

static void show(const char *what, struct record *r)
{
    run();
    printf("  %s: found %d, lost %d, values %d, the device's lost %d, values %d\n", what, r->found, r->lost, r->values, r->device_lost, r->device_values);
    r->found = r->lost = r->values = r->device_lost = r->device_values = 0;
}

static void press_a(void)
{
    static const uint8_t down[17] = {1, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0, 0, 0, 0, 1}, up[17] = {1, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0x80};
    s32_iohid_test_report(0, down, 17);
    s32_iohid_test_report(0, up, 17);
}

static void off_and_on(void)
{
    s32_iohid_test_connect(0, 0);
    run();
    s32_iohid_test_connect(0, 1);
}

int main(void)
{
    static struct record a, b, c, d, e, f, g, h, k;
    IOHIDManagerRef m = manager(&a);
    run();
    printf("found when scheduled %d", a.found);
    m = manager(&b);
    IOHIDManagerUnscheduleFromRunLoop(m, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    run();
    printf(", unscheduled %d", b.found);
    m = manager(&c);
    IOHIDManagerUnscheduleFromRunLoop(m, CFRunLoopGetCurrent(), OTHER_MODE);
    run();
    printf(", unscheduled from another mode %d", c.found);
    m = manager(&d);
    printf(", close says %x, closed", (unsigned)IOHIDManagerClose(m, 0));
    run();
    printf(" %d", d.found);
    CFRelease(manager(&e));
    run();
    printf(", released %d\n", e.found);

    printf("released, then the pad goes and comes\n");
    e.found = 0;
    off_and_on();
    show("released", &e);
    show("closed before", &d);

    for (int apart = 0; apart < 2; ++apart) {
        static struct record r;
        printf("%s, open\n", apart ? "device scheduled in another mode" : "device left to the manager");
        r.schedules = apart;
        m = manager(&r);
        IOHIDManagerOpen(m, 0);
        run();
        press_a();
        show("A pressed and let go", &r);
        off_and_on();
        show("pad off and on", &r);
        press_a();
        IOHIDManagerClose(m, 0);
        show("A, then closed", &r);
        press_a();
        off_and_on();
        press_a();
        show("closed: A, off and on, A", &r);
        CFRelease(m);
        off_and_on();
        show("released: off and on", &r);
    }

    printf("two managers\n");
    IOHIDManagerRef one = manager(&f), two = manager(&g);
    run();
    printf("  the same device %d\n", f.device == g.device);
    IOHIDManagerOpen(one, 0);
    press_a();
    show("first, open", &f);
    show("second, not open", &g);
    IOHIDManagerOpen(two, 0);
    IOHIDManagerClose(one, 0);
    press_a();
    show("first, closed", &f);
    show("second, open", &g);
    off_and_on();
    show("first, off and on", &f);
    show("second, off and on", &g);

    printf("the second unscheduled and scheduled again\n");
    IOHIDManagerUnscheduleFromRunLoop(two, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    press_a();
    show("unscheduled", &g);
    IOHIDManagerScheduleWithRunLoop(two, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    press_a();
    show("scheduled", &g);
    IOHIDDeviceUnscheduleFromRunLoop(g.device, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    press_a();
    show("only its device unscheduled", &g);

    printf("closed in its matching callback\n");
    h.closes = 1;
    m = manager(&h);
    IOHIDManagerOpen(m, 0);
    run();
    press_a();
    off_and_on();
    show("then A, off and on", &h);

    printf("a manager that only lists its devices\n");
    for (int n = 0; n < 300; ++n) {
        m = manager(&k);
        IOHIDManagerUnscheduleFromRunLoop(m, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        CFSetRef set = IOHIDManagerCopyDevices(m);
        k.schedules += (int)CFSetGetCount(set);
        CFRelease(set);
        CFRelease(m);
    }
    printf("  300 times: %d devices\n", k.schedules);
    return 0;
}
