#include "bridge.h"
#include "handles.h"
#include "iokit.h"
#include "window.h"
#include "../footprint.h"
#include "../log.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/pwr_mgt/IOPMLib.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/mman.h>

enum { G_IO_RETURN_UNSUPPORTED = (int32_t)0xe00002c7 };

static const void *host_cf(uint32_t guest)
{
    return guest ? s32_cf_from_guest(guest) : NULL;
}

static uint32_t guest_cf(const void *host)
{
    return host ? s32_cf_to_guest(host) : 0;
}

static pthread_mutex_t target_lock = PTHREAD_MUTEX_INITIALIZER;
static struct iokit_target *targets;

struct iokit_target *iokit_target(uint32_t function, uint32_t context)
{
    if (!function) return NULL;
    pthread_mutex_lock(&target_lock);
    struct iokit_target *t = targets;
    while (t && (t->function != function || t->context != context)) t = t->next;
    if (!t && (t = calloc(1, sizeof(*t)))) {
        t->function = function;
        t->context = context;
        t->next = targets;
        targets = t;
    }
    pthread_mutex_unlock(&target_lock);
    return t;
}

int iokit_refuses_devices(void)
{
    return s32_headless();
}

uint32_t iokit_alias(uint64_t host, uint64_t size, uint32_t want, int fixed, int prot, uint32_t *start_out, uint32_t *span_out)
{
    uint64_t hp = gmem_host_page();
    uint64_t first = host & ~(hp - 1), offset = host - first;
    uint64_t span = (offset + size + hp - 1) & ~(hp - 1);
    if (!host || !size || span >= UINT64_C(0x100000000)) return 0;
    if (fixed && ((want & (hp - 1)) != offset || want < offset || !gmem_is_free(want - (uint32_t)offset, (uint32_t)span)))
        return 0;
    uint32_t start = gmem_reserve(fixed ? want - (uint32_t)offset : 0, (uint32_t)span, (uint32_t)hp, prot, fixed);
    if (!start) return 0;
    if (gmem_share_hook) gmem_share_hook();
    mach_vm_address_t target = (mach_vm_address_t)(uintptr_t)g2h(start);
    vm_prot_t cur = 0, max = 0;
    if (mach_vm_remap(mach_task_self(), &target, span, 0, VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE, mach_task_self(), first,
                      FALSE, &cur, &max, VM_INHERIT_NONE) != KERN_SUCCESS ||
        target != (mach_vm_address_t)(uintptr_t)g2h(start)) {
        iokit_alias_release(start, (uint32_t)span);
        return 0;
    }
    if (start_out) *start_out = start;
    if (span_out) *span_out = (uint32_t)span;
    return start + (uint32_t)offset;
}

void iokit_alias_release(uint32_t start, uint32_t span)
{
    if (!start || !span) return;
    mmap(g2h(start), span, PROT_NONE, MAP_ANON | MAP_PRIVATE | MAP_FIXED, S32_VM(S32_VM_GUEST), 0);
    gmem_forget(start, span);
}

BRIDGE(b_IOMasterPort)
{
    mach_port_t port = MACH_PORT_NULL;
    kern_return_t r = IOMasterPort(MACH_PORT_NULL, &port);
    if (A(c, 1)) gw32(A(c, 1), port);
    R32(c, (uint32_t)r);
}

BRIDGE(b_host_get_io_master)
{
    mach_port_t port = MACH_PORT_NULL;
    kern_return_t r = A(c, 0) == mach_host_self() ? IOMasterPort(MACH_PORT_NULL, &port) : KERN_INVALID_HOST;
    if (A(c, 1)) gw32(A(c, 1), port);
    R32(c, (uint32_t)r);
}

BRIDGE(b_IOServiceMatching) { R32(c, guest_cf(IOServiceMatching(AS(c, 0)))); }
BRIDGE(b_IOServiceNameMatching) { R32(c, guest_cf(IOServiceNameMatching(AS(c, 0)))); }
BRIDGE(b_IOBSDNameMatching)
{
    CFMutableDictionaryRef dictionary = IOBSDNameMatching(A(c, 0), A(c, 1), AS(c, 2));
    if (dictionary) CFDictionarySetValue(dictionary, CFSTR(kIOProviderClassKey), CFSTR(kIOServiceClass));
    R32(c, guest_cf(dictionary));
}

static CFDictionaryRef consumed_dictionary(uint32_t guest)
{
    CFDictionaryRef dictionary = host_cf(guest);
    if (dictionary) CFRetain(dictionary);
    return dictionary;
}

BRIDGE(b_IOServiceGetMatchingServices)
{
    io_iterator_t iterator = 0;
    kern_return_t r = IOServiceGetMatchingServices(A(c, 0), consumed_dictionary(A(c, 1)), &iterator);
    if (A(c, 2)) gw32(A(c, 2), iterator);
    R32(c, (uint32_t)r);
}

BRIDGE(b_IOServiceGetMatchingService) { R32(c, IOServiceGetMatchingService(A(c, 0), consumed_dictionary(A(c, 1)))); }
BRIDGE(b_IOIteratorNext) { R32(c, IOIteratorNext(A(c, 0))); }
BRIDGE(b_IOIteratorReset) { IOIteratorReset(A(c, 0)); }
BRIDGE(b_IOIteratorIsValid) { R32(c, (uint32_t)IOIteratorIsValid(A(c, 0))); }
enum { VIRTUAL_DISPLAY = 0x5332d003, VIRTUAL_GPU = 0x5332d103 };

static int virtual_entry(uint32_t object) { return object == VIRTUAL_DISPLAY || object == VIRTUAL_GPU; }

static int virtual_display_wanted(void)
{
    static int wanted = -1;
    if (wanted < 0) {
        const char *vendor = getenv("S32_GPU_VENDOR");
        wanted = !vendor || strcmp(vendor, "none") != 0;
    }
    return wanted;
}

uint32_t iokit_display_service(uint32_t display)
{
    (void)display;
    return virtual_display_wanted() ? VIRTUAL_DISPLAY : 0;
}

static CFDataRef data32(uint32_t value) { return CFDataCreate(NULL, (const UInt8 *)&value, 4); }

static CFDictionaryRef virtual_display, virtual_gpu;
static pthread_once_t virtual_once = PTHREAD_ONCE_INIT;

static void build_virtual(void)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, CFSTR("IOProviderClass"), CFSTR("IODisplayConnect"));
    int32_t framebuffer = 1024 * 1024 * 1024;
    CFNumberRef memory = CFNumberCreate(NULL, kCFNumberSInt32Type, &framebuffer);
    CFDictionarySetValue(d, CFSTR("IOFBMemorySize"), memory);
    CFRelease(memory);
    virtual_display = d;
    CFMutableDictionaryRef g = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    const char model[] = "AMD Radeon HD 6970M";
    CFDataRef values[] = {data32(0x030000), data32(0x1002), data32(0x6720), data32(0), data32(0x00b6106b), data32(0x106b),
                          CFDataCreate(NULL, (const UInt8 *)model, sizeof(model))};
    CFStringRef keys[] = {CFSTR("class-code"), CFSTR("vendor-id"), CFSTR("device-id"), CFSTR("revision-id"),
                          CFSTR("subsystem-id"), CFSTR("subsystem-vendor-id"), CFSTR("model")};
    for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); ++k) {
        CFDictionarySetValue(g, keys[k], values[k]);
        CFRelease(values[k]);
    }
    int megabytes = 1024;
    CFNumberRef vram = CFNumberCreate(NULL, kCFNumberIntType, &megabytes);
    CFDictionarySetValue(g, CFSTR("VRAM,totalMB"), vram);
    CFRelease(vram);
    virtual_gpu = g;
}

static CFDictionaryRef virtual_properties(uint32_t object)
{
    pthread_once(&virtual_once, build_virtual);
    return object == VIRTUAL_GPU ? virtual_gpu : virtual_display;
}

static const void *virtual_property(uint32_t object, CFStringRef key, int parents)
{
    for (; virtual_entry(object); object = object == VIRTUAL_DISPLAY && parents ? VIRTUAL_GPU : 0) {
        const void *value = CFDictionaryGetValue(virtual_properties(object), key);
        if (value) return CFRetain(value);
        if (!parents) break;
    }
    return NULL;
}

BRIDGE(b_IOObjectRelease) { R32(c, virtual_entry(A(c, 0)) ? KERN_SUCCESS : (uint32_t)IOObjectRelease(A(c, 0))); }
BRIDGE(b_IOObjectRetain) { R32(c, virtual_entry(A(c, 0)) ? KERN_SUCCESS : (uint32_t)IOObjectRetain(A(c, 0))); }
static const char *virtual_class(uint32_t object) { return object == VIRTUAL_GPU ? "IOPCIDevice" : "IODisplayConnect"; }

BRIDGE(b_IOObjectConformsTo)
{
    if (virtual_entry(A(c, 0))) {
        const char *name = AS(c, 1);
        R32(c, name && (!strcmp(name, virtual_class(A(c, 0))) || !strcmp(name, "IOService") ||
                        !strcmp(name, "IORegistryEntry")));
        return;
    }
    R32(c, (uint32_t)IOObjectConformsTo(A(c, 0), AS(c, 1)));
}

BRIDGE(b_IOObjectGetClass)
{
    io_name_t name = "";
    kern_return_t r = virtual_entry(A(c, 0)) ? KERN_SUCCESS : IOObjectGetClass(A(c, 0), name);
    if (virtual_entry(A(c, 0))) strlcpy(name, virtual_class(A(c, 0)), sizeof(name));
    if (A(c, 1)) strlcpy(g2h(A(c, 1)), name, sizeof(io_name_t));
    R32(c, (uint32_t)r);
}

BRIDGE(b_IORegistryEntryGetName)
{
    io_name_t name = "";
    kern_return_t r = virtual_entry(A(c, 0)) ? KERN_SUCCESS : IORegistryEntryGetName(A(c, 0), name);
    if (virtual_entry(A(c, 0))) strlcpy(name, A(c, 0) == VIRTUAL_GPU ? "GFX0" : "display0", sizeof(name));
    if (A(c, 1)) strlcpy(g2h(A(c, 1)), name, sizeof(io_name_t));
    R32(c, (uint32_t)r);
}

BRIDGE(b_IORegistryEntryCreateCFProperty)
{
    CFStringRef key = host_cf(A(c, 1));
    if (virtual_entry(A(c, 0))) {
        R32(c, key ? guest_cf(virtual_property(A(c, 0), key, 0)) : 0);
        return;
    }
    R32(c, key ? guest_cf(IORegistryEntryCreateCFProperty(A(c, 0), key, kCFAllocatorDefault, A(c, 3))) : 0);
}

BRIDGE(b_IORegistryEntryCreateCFProperties)
{
    CFMutableDictionaryRef properties = NULL;
    kern_return_t r = virtual_entry(A(c, 0)) ? KERN_SUCCESS
                                             : IORegistryEntryCreateCFProperties(A(c, 0), &properties, kCFAllocatorDefault, A(c, 3));
    if (virtual_entry(A(c, 0))) properties = CFDictionaryCreateMutableCopy(NULL, 0, virtual_properties(A(c, 0)));
    if (A(c, 1)) gw32(A(c, 1), r == KERN_SUCCESS ? guest_cf(properties) : 0);
    R32(c, (uint32_t)r);
}

BRIDGE(b_IORegistryEntrySearchCFProperty)
{
    CFStringRef key = host_cf(A(c, 2));
    if (virtual_entry(A(c, 0))) {
        R32(c, key ? guest_cf(virtual_property(A(c, 0), key, (A(c, 4) & kIORegistryIterateParents) != 0)) : 0);
        return;
    }
    R32(c, key ? guest_cf(IORegistryEntrySearchCFProperty(A(c, 0), AS(c, 1), key, kCFAllocatorDefault, A(c, 4))) : 0);
}

BRIDGE(b_IORegistryEntryGetParentEntry)
{
    io_registry_entry_t parent = 0;
    kern_return_t r;
    if (virtual_entry(A(c, 0))) {
        parent = A(c, 0) == VIRTUAL_DISPLAY
                     ? VIRTUAL_GPU
                     : IOServiceGetMatchingService(kIOMasterPortDefault, IOServiceMatching("IOPlatformExpertDevice"));
        r = parent ? KERN_SUCCESS : kIOReturnNoDevice;
    } else {
        r = IORegistryEntryGetParentEntry(A(c, 0), AS(c, 1), &parent);
    }
    if (A(c, 2)) gw32(A(c, 2), parent);
    R32(c, (uint32_t)r);
}

BRIDGE(b_IOUnsupported) { R32(c, (uint32_t)G_IO_RETURN_UNSUPPORTED); }


struct power_registration {
    uint32_t callback;
    uint32_t refcon;
    IONotificationPortRef port;
    io_object_t notifier;
    io_connect_t root;
    uint32_t port_handle;
};

static void power_callback(void *context, io_service_t service, natural_t type, void *argument)
{
    struct power_registration *r = context;
    uint32_t args[4] = {r->refcon, service, type, (uint32_t)(uintptr_t)argument};
    cpu_call(r->callback, args, 4);
}

BRIDGE(b_IORegisterForSystemPower)
{
    struct power_registration *r = calloc(1, sizeof(*r));
    r->refcon = A(c, 0);
    r->callback = A(c, 2);
    r->root = IORegisterForSystemPower(r, &r->port, power_callback, &r->notifier);
    if (!r->root) {
        free(r);
        if (A(c, 1)) gw32(A(c, 1), 0);
        if (A(c, 3)) gw32(A(c, 3), 0);
        R32(c, 0);
        return;
    }
    r->port_handle = handle_for_opaque(r->port);
    if (A(c, 1)) gw32(A(c, 1), r->port_handle);
    if (A(c, 3)) gw32(A(c, 3), r->notifier);
    R32(c, r->root);
}

BRIDGE(b_IODeregisterForSystemPower)
{
    io_object_t notifier = A(c, 0) ? gr32(A(c, 0)) : 0;
    R32(c, (uint32_t)IODeregisterForSystemPower(&notifier));
    if (A(c, 0)) gw32(A(c, 0), notifier);
}

BRIDGE(b_IOAllowPowerChange) { R32(c, (uint32_t)IOAllowPowerChange(A(c, 0), (intptr_t)(int32_t)A(c, 1))); }
BRIDGE(b_IOCancelPowerChange) { R32(c, (uint32_t)IOCancelPowerChange(A(c, 0), (intptr_t)(int32_t)A(c, 1))); }
BRIDGE(b_IOServiceClose)
{
    kern_return_t r = IOServiceClose(A(c, 0));
    if (r == KERN_SUCCESS) iokit_connect_closed(A(c, 0));
    R32(c, (uint32_t)r);
}

BRIDGE(b_IONotificationPortCreate)
{
    IONotificationPortRef port = IONotificationPortCreate(A(c, 0));
    R32(c, port ? handle_for_opaque(port) : 0);
}

BRIDGE(b_IONotificationPortGetRunLoopSource)
{
    IONotificationPortRef port = handle_host(A(c, 0));
    R32(c, port ? guest_cf(IONotificationPortGetRunLoopSource(port)) : 0);
}

BRIDGE(b_IONotificationPortDestroy)
{
    IONotificationPortRef port = handle_host(A(c, 0));
    if (!port) return;
    IONotificationPortDestroy(port);
    handle_drop(A(c, 0));
}

BRIDGE(b_SCDynamicStoreCopyProxies) { R32(c, guest_cf(SCDynamicStoreCopyProxies(NULL))); }

static const struct bridge_def defs[] = {
    BFN("_IOMasterPort", b_IOMasterPort),
    BFN("_IOMainPort", b_IOMasterPort),
    BFN("_host_get_io_master", b_host_get_io_master),
    BFN("_IOServiceMatching", b_IOServiceMatching),
    BFN("_IOServiceNameMatching", b_IOServiceNameMatching),
    BFN("_IOBSDNameMatching", b_IOBSDNameMatching),
    BFN("_IOServiceGetMatchingServices", b_IOServiceGetMatchingServices),
    BFN("_IOServiceGetMatchingService", b_IOServiceGetMatchingService),
    BFN("_IOIteratorNext", b_IOIteratorNext),
    BFN("_IOIteratorReset", b_IOIteratorReset),
    BFN("_IOIteratorIsValid", b_IOIteratorIsValid),
    BFN("_IOObjectRelease", b_IOObjectRelease),
    BFN("_IOObjectRetain", b_IOObjectRetain),
    BFN("_IOObjectConformsTo", b_IOObjectConformsTo),
    BFN("_IOObjectGetClass", b_IOObjectGetClass),
    BFN("_IORegistryEntryGetName", b_IORegistryEntryGetName),
    BFN("_IORegistryEntryCreateCFProperty", b_IORegistryEntryCreateCFProperty),
    BFN("_IORegistryEntryCreateCFProperties", b_IORegistryEntryCreateCFProperties),
    BFN("_IORegistryEntrySearchCFProperty", b_IORegistryEntrySearchCFProperty),
    BFN("_IORegistryEntryGetParentEntry", b_IORegistryEntryGetParentEntry),
    BFN("_IOCreatePlugInInterfaceForService", b_IOUnsupported),
    BFN("_IORegisterForSystemPower", b_IORegisterForSystemPower),
    BFN("_IODeregisterForSystemPower", b_IODeregisterForSystemPower),
    BFN("_IOAllowPowerChange", b_IOAllowPowerChange),
    BFN("_IOCancelPowerChange", b_IOCancelPowerChange),
    BFN("_IOServiceClose", b_IOServiceClose),
    BFN("_IONotificationPortCreate", b_IONotificationPortCreate),
    BFN("_IONotificationPortGetRunLoopSource", b_IONotificationPortGetRunLoopSource),
    BFN("_IONotificationPortDestroy", b_IONotificationPortDestroy),
    BFN("_SCDynamicStoreCopyProxies", b_SCDynamicStoreCopyProxies),
    BDATA("_kIOMasterPortDefault", 4, NULL),
    BDATA("_kIOMainPortDefault", 4, NULL),
};

void bridge_iokit_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
    bridge_iohid_register();
    bridge_forcefeedback_register();
    bridge_iokit_more_register();
    bridge_iokit_extra_register();
    bridge_iokit_mig_register();
    bridge_iohidsystem_register();
    bridge_iosurface_register();
}
