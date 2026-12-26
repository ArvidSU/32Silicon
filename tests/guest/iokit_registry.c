// sdk: 10.6
// Reading the I/O registry, notification ports and power messages without opening a device.
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOBSD.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOMessage.h>
#include <IOKit/pwr_mgt/IOPMLib.h>
#include <mach/mach.h>
#include <stdio.h>
#include <string.h>

static void show_dictionary(const char *label, CFDictionaryRef d)
{
    if (!d) {
        printf("%s: null\n", label);
        return;
    }
    CFIndex n = CFDictionaryGetCount(d);
    const void *keys[8], *values[8];
    if (n > 8) n = 8;
    CFDictionaryGetKeysAndValues(d, keys, values);
    printf("%s: count %d", label, (int)CFDictionaryGetCount(d));
    for (CFIndex k = 0; k < n; ++k) {
        char key[100] = "", value[100] = "(not a string)";
        CFStringGetCString(keys[k], key, sizeof(key), kCFStringEncodingUTF8);
        if (CFGetTypeID(values[k]) == CFStringGetTypeID()) CFStringGetCString(values[k], value, sizeof(value), kCFStringEncodingUTF8);
        printf(" %s=%s", key, value);
    }
    printf(" retained %d\n", (int)CFGetRetainCount(d));
}

static int called;
static void matched(void *context, io_iterator_t i)
{
    ++called;
}
static void power(void *context, io_service_t service, natural_t message, void *argument)
{
    ++called;
}

int main(void)
{
    mach_port_t master = 0;
    printf("master port %d valid %d again %d\n", IOMasterPort(MACH_PORT_NULL, &master), master != 0, IOMasterPort(bootstrap_port, &master));

    show_dictionary("by name", IOServiceNameMatching("disk"));
    show_dictionary("by class", IOServiceMatching("IOMedia"));
    CFDictionaryRef bsd = IOBSDNameMatching(master, 0, "disk0");
    show_dictionary("by bsd name", bsd);
    if (bsd) CFRelease(bsd);

    io_registry_entry_t root = IORegistryGetRootEntry(master);
    io_name_t name = "";
    printf("root %d name %d", root != 0, IORegistryEntryGetName(root, name));
    printf(" %s", name);
    IOObjectGetClass(root, name);
    printf(" class %s conforms %d %d\n", name, IOObjectConformsTo(root, "IORegistryEntry"), IOObjectConformsTo(root, "IOService"));
    printf("retain %d count %u", IOObjectRetain(root), (unsigned)IOObjectGetUserRetainCount(root));
    printf(" release %d count %u\n", IOObjectRelease(root), (unsigned)IOObjectGetUserRetainCount(root));

    io_registry_entry_t same = IORegistryEntryFromPath(master, kIOServicePlane ":/");
    printf("from path %d same as root %d bad path %d bad plane %d\n", same != 0, IOObjectIsEqualTo(root, same),
           IORegistryEntryFromPath(master, kIOServicePlane ":/no/such/entry"), IORegistryEntryFromPath(master, "NoPlane:/"));

    io_registry_entry_t child = 0, bad = 0x5555;
    printf("child %d %d", IORegistryEntryGetChildEntry(root, kIOServicePlane, &child), child != 0);
    printf(" parent of root %x", IORegistryEntryGetParentEntry(root, kIOServicePlane, &bad));
    printf(" bad plane %x\n", IORegistryEntryGetChildEntry(root, "NoPlane", &bad));
    io_registry_entry_t up = 0;
    printf("parent of child %d is root %d\n", IORegistryEntryGetParentEntry(child, kIOServicePlane, &up), IOObjectIsEqualTo(up, root));

    CFMutableDictionaryRef properties = NULL;
    printf("properties %d", IORegistryEntryCreateCFProperties(root, &properties, kCFAllocatorDefault, 0));
    printf(" has build version %d planes %d\n", properties && CFDictionaryContainsKey(properties, CFSTR("IOKitBuildVersion")),
           properties && CFDictionaryContainsKey(properties, CFSTR("IORegistryPlanes")));
    if (properties) CFRelease(properties);
    CFTypeRef one = IORegistryEntryCreateCFProperty(root, CFSTR("NoSuchProperty"), NULL, 0);
    printf("missing property %d null entry %x\n", one == NULL, IORegistryEntryCreateCFProperties(0, &properties, NULL, 0));

    io_iterator_t i = 0;
    printf("iterator %d valid %d", IORegistryEntryCreateIterator(root, kIOServicePlane, 0, &i), IOIteratorIsValid(i));
    io_object_t first = IOIteratorNext(i);
    printf(" first is the child %d", IOObjectIsEqualTo(first, child));
    int n = 0;
    io_object_t next;
    while ((next = IOIteratorNext(i))) {
        ++n;
        IOObjectRelease(next);
    }
    IOIteratorReset(i);
    next = IOIteratorNext(i);
    printf(" more siblings than 100 %d first again after reset %d\n", n > 100, IOObjectIsEqualTo(next, first));
    IOObjectRelease(next);
    IOObjectRelease(first);
    IOObjectRelease(i);
    printf("recursive");
    i = 0;
    printf(" %d", IORegistryEntryCreateIterator(root, kIOServicePlane, kIORegistryIterateRecursively, &i));
    for (n = 0; (next = IOIteratorNext(i)); ++n) IOObjectRelease(next);
    printf(" more than 20 %d null valid %d entry valid %d bad plane %x\n", n > 20, IOIteratorIsValid(0), IOIteratorIsValid(root),
           IORegistryEntryCreateIterator(root, "NoPlane", 0, &i));

    printf("services: none %x", IOServiceGetMatchingServices(master, IOServiceMatching("NoSuchClass"), &i));
    printf(" empty iterator %d", i ? (int)IOIteratorNext(i) : -1);
    printf(" null dictionary %x", IOServiceGetMatchingServices(master, NULL, &i));
    printf(" expert %x\n", IOServiceGetMatchingServices(master, IOServiceMatching("IOPlatformExpertDevice"), &i));
    next = IOIteratorNext(i);
    printf("platform expert %d only one %d\n", next != 0, IOIteratorNext(i) == 0);
    IOObjectRelease(next);
    IOObjectRelease(i);

    IONotificationPortRef port = IONotificationPortCreate(master);
    CFRunLoopSourceRef source = IONotificationPortGetRunLoopSource(port);
    printf("notification source %d the same again %d mach port %d\n", source != NULL && CFGetTypeID(source) == CFRunLoopSourceGetTypeID(),
           source == IONotificationPortGetRunLoopSource(port), IONotificationPortGetMachPort(port) != 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    printf("on the run loop %d\n", CFRunLoopContainsSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode));
    printf("notification %x", IOServiceAddMatchingNotification(port, kIOFirstMatchNotification, IOServiceMatching("NoSuchClass"), matched, NULL, &i));
    printf(" nothing there %d", IOIteratorNext(i) == 0);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    printf(" called %d\n", called);
    IOObjectRelease(i);
    IONotificationPortDestroy(port);

    io_object_t notifier = 0;
    IONotificationPortRef power_port = NULL;
    io_connect_t kernel = IORegisterForSystemPower(NULL, &power_port, power, &notifier);
    printf("power %d port %d notifier %d", kernel != 0, power_port != NULL, notifier != 0);
    printf(" source %d", power_port && IONotificationPortGetRunLoopSource(power_port) != NULL);
    printf(" allow a change nobody asked for %x", IOAllowPowerChange(kernel, 0));
    printf(" deregister %x cleared %d", IODeregisterForSystemPower(&notifier), notifier == 0);
    printf(" close %x\n", IOServiceClose(kernel));
    IONotificationPortDestroy(power_port);
    printf("null: allow %x close %x retain %x release %x\n", IOAllowPowerChange(0, 0), IOServiceClose(0), IOObjectRetain(0), IOObjectRelease(0));

    IOObjectRelease(child);
    IOObjectRelease(up);
    IOObjectRelease(same);
    IOObjectRelease(root);
    return 0;
}
