// sdk: 10.6
// framework: IOKit
// framework: ApplicationServices
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <IOKit/IOCFSerialize.h>
#include <IOKit/IOCFUnserialize.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOKitServer.h>
#include <IOKit/graphics/IOGraphicsLib.h>
#include <IOKit/graphics/IOGraphicsInterface.h>
#include <IOKit/hidsystem/IOHIDLib.h>
#include <IOKit/hidsystem/event_status_driver.h>
#include <IOKit/i2c/IOI2CInterface.h>
#include <IOKit/iokitmig.h>
#include <IOKit/kext/KextManager.h>
#include <IOKit/network/IONetworkLib.h>
#include <IOKit/ps/IOPowerSources.h>
#include <mach/mach.h>
#include <stdio.h>
#include <string.h>

IOReturn IOAccelFindAccelerator(io_service_t, io_service_t *, UInt32 *);

static void power(void *context) { (void)context; }

int main(void)
{
    mach_port_t master, root = 0, it = 0, entry = 0, one = 0;
    IOMasterPort(MACH_PORT_NULL, &master);
    io_name_t name = "", other = "";
    io_string_t path = "", text = "";
    boolean_t yes = 9;
    printf("root %x same %d\n", io_registry_get_root_entry(master, &root), IOObjectIsEqualTo(root, IORegistryGetRootEntry(master)));
    int r = io_object_get_class(root, name);
    IOObjectGetClass(root, other);
    printf("class %x same %d", r, !strcmp(name, other) && name[0]);
    r = io_registry_entry_get_name(root, name);
    IORegistryEntryGetName(root, other);
    printf(" name %x same %d", r, !strcmp(name, other) && name[0]);
    r = io_object_conforms_to(root, "IORegistryEntry", &yes);
    printf(" conforms %x %d", r, yes);
    r = io_object_conforms_to(root, "IOUSBDevice", &yes);
    printf(" %x %d\n", r, yes);
    uint32_t count = 0;
    r = io_object_get_retain_count(root, &count);
    printf("retained %x %d", r, count > 0);
    r = io_registry_entry_in_plane(root, "IOService", &yes);
    printf(" in plane %x %d", r, yes);
    r = io_registry_entry_get_path(root, "IOService", path);
    printf(" path %x %.10s", r, path);
    r = io_registry_entry_from_path(master, path, &entry);
    printf(" from path %x %d", r, IOObjectIsEqualTo(entry, root) != 0);
    r = io_registry_entry_from_path(master, "IOService:/no/such/thing", &entry);
    printf(" %x %d\n", r, entry != 0);

    r = io_registry_entry_get_child_iterator(root, "IOService", &it);
    printf("children %x", r);
    r = io_iterator_next(it, &one);
    printf(" first %x %d", r, one != 0);
    while (io_iterator_next(it, &entry) == 0) ;
    r = io_iterator_next(it, &entry);
    printf(" after the last %x %d", r, entry != 0);
    r = io_iterator_reset(it);
    printf(" reset %x", r);
    printf(" next %x", io_iterator_next(it, &entry));
    r = io_iterator_is_valid(it, &yes);
    printf(" valid %x %d\n", r, yes);

    io_buf_ptr_t data = NULL;
    mach_msg_type_number_t size = 0;
    r = io_registry_entry_get_properties(one, &data, &size);
    CFTypeRef o = data ? IOCFUnserialize(data, NULL, 0, NULL) : NULL;
    printf("properties %x %d", r, o && CFGetTypeID(o) == CFDictionaryGetTypeID() && CFDictionaryGetCount(o) > 0);
    if (data) printf(" given back %x", vm_deallocate(mach_task_self(), (vm_address_t)data, size));
    data = NULL;
    r = io_registry_entry_get_property(one, "IOPlatformUUID", &data, &size);
    printf(" one %x %d", r, data && !strncmp(data, "<string", 7));
    data = NULL;
    r = io_registry_entry_get_property(one, "no such property", &data, &size);
    printf(" none %x %d\n", r, data != NULL);
    io_struct_inband_t bytes = "";
    size = sizeof(bytes);
    r = io_registry_entry_get_property_bytes(one, "IOPlatformUUID", bytes, &size);
    printf("bytes %x %d", r, (int)size);
    r = io_registry_entry_get_property_recursively(root, "IOService", "IOPlatformUUID", kIORegistryIterateRecursively, &data, &size);
    printf(" below the root %x %d\n", r, data && !strncmp(data, "<string", 7));

    CFDictionaryRef match = IOServiceMatching("IOPlatformExpertDevice");
    CFDataRef table = IOCFSerialize(match, 0);
    memcpy(text, CFDataGetBytePtr(table), CFDataGetLength(table));
    printf("%s\n", text);
    it = 0;
    r = io_service_get_matching_services(master, text, &it);
    entry = IOIteratorNext(it);
    printf("matching %x %d", r, entry && IOObjectConformsTo(entry, "IOPlatformExpertDevice"));
    r = io_service_match_property_table(entry, text, &yes);
    printf(" the service matches %x %d", r, yes);
    kern_return_t result = 9;
    r = io_service_get_matching_services_ool(master, text, strlen(text) + 1, &result, &it);
    printf(" as data %x %x %d", r, result, IOIteratorNext(it) != 0);
    memset(text, 0, sizeof(text));
    r = io_make_matching(master, kIOBSDNameMatching, 0, "disk0", 6, text);
    printf("\nmade %x %s\n", r, text);
    uint32_t busy = 9;
    r = io_service_get_busy_state(root, &busy);
    printf("busy %x %d\n", r, busy != 9);
    r = io_object_get_superclass(master, "IOService", name);
    printf("superclass %x %s", r, name);
    r = io_object_get_superclass(master, "NoSuchClass", other);
    printf(" of none %x", r);
    r = io_object_get_bundle_identifier(master, "IOService", name);
    printf(" bundle %x %s\n", r, name);

    printf("nothing: %x %x %x", io_object_get_class(0, name), io_iterator_next(0, &entry), io_registry_entry_get_properties(0, &data, &size));
    int32_t in = 0;
    printf(" %x %x\n", io_connect_method_scalarI_scalarO(0, 0, &in, 1, NULL, &size), io_service_close(0));

    unsigned v[1024] = {0};
    UInt32 n = 5;
    void *ref = NULL;
    int quality = 0;
    printf("framebuffer: %x %x %x", IOFramebufferOpen(0, mach_task_self(), 0, &one), IOFBCreateSharedCursor(0, 1, 2, 3), IOFBSetBounds(0, (void *)v));
    printf(" %x %x", IOFBGetFramebufferInformationForAperture(0, 0, (void *)v), IOFBGetCurrentDisplayModeAndDepth(0, (void *)v, (void *)v));
    printf(" %x %x", IOFBSetGamma(0, 1, 256, 16, v), IOFBGetConnectState(0, (void *)&n));
    printf(" %x %d", IOFBGetNotificationMachPort(0), IOFBCreateDisplayModeDictionary(0, 1) != NULL);
    printf(" blitter %x", IOPSAllocateBlitEngine(0, &ref, &quality));
    printf(" accelerator %x\n", IOAccelFindAccelerator(0, &one, &n));
    float f = 5;
    CFDictionaryRef d = NULL;
    printf("display parameters: %x", IODisplayGetFloatParameter(0, 0, CFSTR(kIODisplayBrightnessKey), &f));
    printf(" %g %x %x", f, IODisplaySetFloatParameter(0, 0, CFSTR(kIODisplayBrightnessKey), 0.5f), IODisplayCopyParameters(0, 0, &d));
    printf(" %d %x\n", d != NULL, IODisplayCommitParameters(0, 0));
    IOItemCount buses = 5;
    printf("i2c: %x", IOFBGetI2CInterfaceCount(0, &buses));
    printf(" %d %x %x\n", (int)buses, IOFBCopyI2CInterfaceForBus(0, 0, &one), IOI2CInterfaceOpen(0, 0, (void *)&ref));
    printf("network: %x %x", IONetworkOpen(0, &one), IONetworkClose(0));
    printf(" %x %x\n", IONetworkGetDataHandle(0, "x", (void *)&n), IONetworkReadData(0, 0, (void *)v, &n));

    NXEventHandle h = NXOpenEventStatus();
    unsigned int words = 1024;
    int *info = NXEventSystemInfo(h, NX_EVS_DEVICE_INFO, (int *)v, &words);
    printf("devices %d %d\n", info == (int *)v, words >= 8 && words % 4 == 0);
    printf("event system: %x", IOHIDSetEventsEnable(0, 1));
    printf(" %x %x", IOHIDCreateSharedMemory(h, 1), IOHIDSetEventsEnable(h, 1));
    int number = -5;
    printf(" %x", IOHIDGetButtonEventNum(h, 1, &number));
    printf(" %d\n", number >= 0);

    CFURLRef url = KextManagerCreateURLForBundleIdentifier(NULL, CFSTR("com.apple.iokit.IOHIDFamily"));
    printf("kext %d", url != NULL && CFURLHasDirectoryPath(url));
    printf(" %d", KextManagerCreateURLForBundleIdentifier(NULL, CFSTR("no.such.kext")) != NULL);
    printf(" load %x\n", KextManagerLoadKextWithIdentifier(CFSTR("no.such.kext"), NULL));
    CFRunLoopSourceRef source = IOPSNotificationCreateRunLoopSource(power, NULL);
    printf("power %d source %d\n", IOPSGetBatteryWarningLevel(), source && CFRunLoopSourceIsValid(source));
    return 0;
}
