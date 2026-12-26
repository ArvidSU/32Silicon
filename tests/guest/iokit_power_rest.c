// sdk: 10.6
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOBSD.h>
#include <IOKit/pwr_mgt/IOPMLib.h>
#include <IOKit/ps/IOPowerSources.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

IOReturn IOPMGetThermalWarningLevel(uint32_t *level);
IOReturn IOPMCopyCPUPowerStatus(CFDictionaryRef *status);

static void text(const char *label, CFStringRef s)
{
    char b[256] = "none";
    if (s) CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
    printf("%s %s\n", label, b);
}

static int level(CFStringRef type)
{
    CFDictionaryRef all = NULL;
    if (IOPMCopyAssertionsStatus(&all) || !all) return -1;
    CFNumberRef n = CFDictionaryGetValue(all, type);
    int v = -2;
    if (n) CFNumberGetValue(n, kCFNumberIntType, &v);
    CFRelease(all);
    return v;
}

int main(void)
{
    IOPMAssertionID a = 0, b = 0;
    printf("no display sleep %x", IOPMAssertionCreate(kIOPMAssertionTypeNoDisplaySleep, kIOPMAssertionLevelOn, &a));
    printf(" id %d in force %d\n", a != 0, level(kIOPMAssertionTypeNoDisplaySleep) > 0);
    printf("no idle sleep %x", IOPMAssertionCreateWithName(kIOPMAssertionTypeNoIdleSleep, kIOPMAssertionLevelOn, CFSTR("a game"), &b));
    printf(" id %d another %d in force %d\n", b != 0, a != b, level(kIOPMAssertionTypeNoIdleSleep) > 0);
    CFDictionaryRef by = NULL;
    printf("by process %x", IOPMCopyAssertionsByProcess(&by));
    int pid = getpid();
    CFNumberRef me = CFNumberCreate(NULL, kCFNumberIntType, &pid);
    CFArrayRef mine = by ? CFDictionaryGetValue(by, me) : NULL;
    printf(" mine %ld\n", mine ? (long)CFArrayGetCount(mine) : -1L);
    for (CFIndex k = 0; mine && k < CFArrayGetCount(mine); ++k) {
        CFDictionaryRef d = CFArrayGetValueAtIndex(mine, k);
        CFStringRef name = CFDictionaryGetValue(d, CFSTR("AssertName"));
        if (name && CFEqual(name, CFSTR("a game"))) {
            CFNumberRef n = CFDictionaryGetValue(d, CFSTR("AssertLevel"));
            int v = -1;
            if (n) CFNumberGetValue(n, kCFNumberIntType, &v);
            text("named", CFDictionaryGetValue(d, CFSTR("AssertType")));
            printf("level %d\n", v);
        }
    }
    printf("release %x %x again %x zero %x\n", IOPMAssertionRelease(a), IOPMAssertionRelease(b), IOPMAssertionRelease(a), IOPMAssertionRelease(0));
    IOPMAssertionID c = 77;
    printf("type unknown %x\n", IOPMAssertionCreate(CFSTR("S32Unknown"), kIOPMAssertionLevelOn, &c) != 0);
    c = 77;
    printf("no type %x left %d\n", IOPMAssertionCreate(NULL, kIOPMAssertionLevelOn, &c), c == 77);
    printf("no id %x\n", IOPMAssertionCreate(kIOPMAssertionTypeNoIdleSleep, kIOPMAssertionLevelOn, NULL));
    c = 0;
    printf("level off %x id %d", IOPMAssertionCreateWithName(kIOPMAssertionTypeNoIdleSleep, kIOPMAssertionLevelOff, CFSTR("off"), &c), c != 0);
    printf(" release %x\n", IOPMAssertionRelease(c));
    c = 0;
    printf("no name %x\n", IOPMAssertionCreateWithName(kIOPMAssertionTypeNoIdleSleep, kIOPMAssertionLevelOn, NULL, &c));
    if (c) IOPMAssertionRelease(c);
    printf("status nowhere %x by process nowhere %x\n", IOPMCopyAssertionsStatus(NULL), IOPMCopyAssertionsByProcess(NULL));

    printf("sleep enabled %d\n", IOPMSleepEnabled());
    uint32_t warning = 99;
    IOReturn r = IOPMGetThermalWarningLevel(&warning);
    printf("thermal %d left %d\n", r == 0 || r == kIOReturnNotFound, r ? warning == 99 : warning < 99);
    CFDictionaryRef cpu = (CFDictionaryRef)-1;
    r = IOPMCopyCPUPowerStatus(&cpu);
    printf("cpu power %d left %d\n", r == 0 || r == kIOReturnNotFound, r ? cpu == (CFDictionaryRef)-1 || !cpu : CFGetTypeID(cpu) == CFDictionaryGetTypeID());
    int advice = IOGetSystemLoadAdvisory();
    printf("load advice %d\n", advice >= 1 && advice <= 3);
    CFDictionaryRef detail = IOCopySystemLoadAdvisoryDetailed();
    printf("detail %d with the user's part %d\n", detail != NULL, detail && CFDictionaryGetValue(detail, kIOSystemLoadAdvisoryUserLevelKey) != NULL);
    CFArrayRef events = IOPMCopyScheduledPowerEvents();
    printf("events %d\n", !events || CFGetTypeID(events) == CFArrayGetTypeID());

    io_registry_entry_t root = IORegistryGetRootEntry(kIOMasterPortDefault);
    io_string_t path;
    memset(path, 0, sizeof path);
    printf("root path %x %s\n", IORegistryEntryGetPath(root, kIOServicePlane, path), path);
    printf("root in planes %d %d\n", IORegistryEntryInPlane(root, kIOServicePlane), IORegistryEntryInPlane(root, "S32Plane"));
    io_registry_entry_t back = IORegistryEntryFromPath(kIOMasterPortDefault, path);
    printf("back from the path %d\n", back && IOObjectIsEqualTo(back, root));
    io_service_t resources = IOServiceGetMatchingService(kIOMasterPortDefault, IOServiceMatching("IOResources"));
    printf("resources %d retained %d kernel %d\n", resources != 0, IOObjectGetRetainCount(resources) > 0, IOObjectGetKernelRetainCount(resources) > 0);
    memset(path, 0, sizeof path);
    r = IORegistryEntryGetPath(resources, kIOServicePlane, path);
    printf("resources path %x %s\n", r, path);
    uint64_t id = 0, id2 = 0;
    printf("id %x %d", IORegistryEntryGetRegistryEntryID(resources, &id), id != 0);
    io_service_t by_id = IOServiceGetMatchingService(kIOMasterPortDefault, IORegistryEntryIDMatching(id));
    IORegistryEntryGetRegistryEntryID(by_id, &id2);
    printf(" found by it %d the same %d %d\n", by_id != 0, id == id2, IOObjectIsEqualTo(by_id, resources));
    io_name_t name;
    memset(name, 0, sizeof name);
    r = IORegistryEntryGetLocationInPlane(resources, kIOServicePlane, name);
    printf("location %x '%s'\n", r, name);
    char buffer[64];
    uint32_t size = sizeof buffer;
    memset(buffer, 0, sizeof buffer);
    r = IORegistryEntryGetProperty(resources, "IOClass", buffer, &size);
    printf("property %x size %u\n", r, (unsigned)size);
    size = sizeof buffer;
    r = IORegistryEntryGetProperty(resources, "S32None", buffer, &size);
    printf("no property %x size %u\n", r, (unsigned)size);
    io_iterator_t it = 0;
    r = IORegistryEntryGetParentIterator(resources, kIOServicePlane, &it);
    io_registry_entry_t parent = IOIteratorNext(it);
    printf("parents %x first %d second %d\n", r, parent != 0, IOIteratorNext(it) != 0);
    io_iterator_t whole = 0;
    r = IORegistryCreateIterator(kIOMasterPortDefault, kIOServicePlane, 0, &whole);
    int first = 0, below = 0;
    while (IOIteratorNext(whole)) ++first;
    printf("walk %x some %d", r, first > 0);
    IOIteratorReset(whole);
    io_registry_entry_t top = IOIteratorNext(whole);
    printf(" top %d enter %x", top != 0, IORegistryIteratorEnterEntry(whole));
    while (IOIteratorNext(whole)) ++below;
    printf(" below %d leave %x", below > 0, IORegistryIteratorExitEntry(whole));
    printf(" too far %x\n", IORegistryIteratorExitEntry(whole));
    uint32_t busy = 99;
    printf("busy %x %d", IOServiceGetBusyState(resources, &busy), busy < 99);
    busy = 99;
    printf(" all %x %d\n", IOKitGetBusyState(kIOMasterPortDefault, &busy), busy < 99);
    text("superclass", IOObjectCopySuperclassForClass(CFSTR("IOHIDDevice")));
    text("superclass of a root", IOObjectCopySuperclassForClass(CFSTR("OSObject")));
    text("superclass of nothing", IOObjectCopySuperclassForClass(CFSTR("S32None")));
    text("bundle", IOObjectCopyBundleIdentifierForClass(CFSTR("IOHIDDevice")));
    boolean_t matches = 99;
    printf("matches %x %d", IOServiceMatchPropertyTable(resources, IOServiceMatching("IOResources"), &matches), matches);
    printf(" other %x %d\n", IOServiceMatchPropertyTable(resources, IOServiceMatching("IOHIDDevice"), &matches), matches);
    CFMutableDictionaryRef bsd = IOBSDNameMatching(kIOMasterPortDefault, 0, "disk0");
    text("bsd name", CFDictionaryGetValue(bsd, CFSTR(kIOBSDNameKey)));
    CFMutableDictionaryRef of = IOOpenFirmwarePathMatching(kIOMasterPortDefault, 0, "/pci");
    printf("firmware path %d\n", of != NULL);
    return 0;
}
