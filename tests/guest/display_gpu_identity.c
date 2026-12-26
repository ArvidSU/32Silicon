// sdk: 10.6
// Every program's display IOKit service is a virtual IODisplayConnect with video memory whose parent is a
// PCI display controller: Feral's GetDeviceinfo walks to vendor-id (DiRT 3 crashes on an unknown vendor)
// and Zuma's Revenge reads IOFBMemorySize to decide on hi-res art.
#include <ApplicationServices/ApplicationServices.h>
#include <IOKit/IOKitLib.h>
#include <stdio.h>

static unsigned data_word(io_registry_entry_t entry, CFStringRef key)
{
    CFDataRef data = IORegistryEntryCreateCFProperty(entry, key, kCFAllocatorDefault, 0);
    unsigned value = 0;
    if (data && CFDataGetLength(data) >= 4) CFDataGetBytes(data, CFRangeMake(0, 4), (UInt8 *)&value);
    if (data) CFRelease(data);
    return value;
}

int main(void)
{
    io_service_t display = CGDisplayIOServicePort(CGMainDisplayID());
    printf("display service: %d\n", display != 0);
    io_name_t name = "";
    IOObjectGetClass(display, name);
    printf("class %s, conforms to IOService %d\n", name, IOObjectConformsTo(display, "IOService"));
    CFNumberRef memory = IORegistryEntryCreateCFProperty(display, CFSTR("IOFBMemorySize"), kCFAllocatorDefault, 0);
    SInt32 bytes = 0;
    if (memory && CFGetTypeID(memory) == CFNumberGetTypeID()) CFNumberGetValue(memory, kCFNumberSInt32Type, &bytes);
    printf("video memory %d MB\n", (int)(bytes >> 20));
    if (memory) CFRelease(memory);
    io_registry_entry_t entry = display, parent = 0;
    int steps = 0;
    while (!(data_word(entry, CFSTR("class-code")) & 0xff0000) && steps < 8 &&
           IORegistryEntryGetParentEntry(entry, kIOServicePlane, &parent) == KERN_SUCCESS) {
        entry = parent;
        ++steps;
    }
    printf("display controller after %d step(s): class-code %06x\n", steps, data_word(entry, CFSTR("class-code")));
    printf("vendor-id %04x device-id %04x\n", data_word(entry, CFSTR("vendor-id")), data_word(entry, CFSTR("device-id")));
    CFDataRef model = IORegistryEntryCreateCFProperty(entry, CFSTR("model"), kCFAllocatorDefault, 0);
    printf("model %s\n", model ? (const char *)CFDataGetBytePtr(model) : "(none)");
    CFTypeRef found = IORegistryEntrySearchCFProperty(display, kIOServicePlane, CFSTR("vendor-id"), kCFAllocatorDefault,
                                                     kIORegistryIterateRecursively | kIORegistryIterateParents);
    printf("search from the display finds vendor-id: %d\n", found != NULL);
    printf("root has no parent: %d\n", IORegistryEntryGetParentEntry(entry, kIOServicePlane, &parent) != KERN_SUCCESS);
    IOObjectRelease(display);
    return 0;
}
