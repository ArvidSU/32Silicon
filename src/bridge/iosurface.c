#include "bridge.h"
#include "cf.h"
#include "iokit.h"
#include "../log.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdlib.h>

struct surface_alias {
    uintptr_t host;
    uint32_t guest;
    uint32_t start;
    uint32_t span;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static const void *alias_key = &alias_key;
static CFAllocatorRef release_allocator;

static void alias_deallocate(void *ptr, void *info)
{
    struct surface_alias *a = ptr;
    iokit_alias_release(a->start, a->span);
    free(a);
}

static void make_release_allocator(void)
{
    CFAllocatorContext context = {0};
    context.deallocate = alias_deallocate;
    release_allocator = CFAllocatorCreate(kCFAllocatorSystemDefault, &context);
}

static IOSurfaceRef surface_arg(struct gcall *c)
{
    const void *object = A(c, 0) ? s32_cf_from_guest(A(c, 0)) : NULL;
    return object && CFGetTypeID(object) == IOSurfaceGetTypeID() ? (IOSurfaceRef)object : NULL;
}

static uint32_t guest_base(IOSurfaceRef surface, uintptr_t *host_out)
{
    void *host = IOSurfaceGetBaseAddress(surface);
    *host_out = (uintptr_t)host;
    if (!host) return 0;
    if (h_in_guest(host)) return h2g(host);
    pthread_mutex_lock(&lock);
    CFDataRef cell = (CFDataRef)(uintptr_t)objc_getAssociatedObject((id)(uintptr_t)surface, alias_key);
    const struct surface_alias *found = cell ? (const struct surface_alias *)CFDataGetBytePtr(cell) : NULL;
    uint32_t guest = found && found->host == (uintptr_t)host ? found->guest : 0;
    if (!guest) {
        static pthread_once_t once = PTHREAD_ONCE_INIT;
        pthread_once(&once, make_release_allocator);
        struct surface_alias *a = calloc(1, sizeof(*a));
        if (a) {
            a->host = (uintptr_t)host;
            a->guest = iokit_alias((uintptr_t)host, IOSurfaceGetAllocSize(surface), 0, 0, GPROT_RW, &a->start, &a->span);
        }
        if (a && a->guest) {
            guest = a->guest;
            CFDataRef data = CFDataCreateWithBytesNoCopy(kCFAllocatorSystemDefault, (const UInt8 *)a, sizeof(*a),
                                                         release_allocator);
            objc_setAssociatedObject((id)(uintptr_t)surface, alias_key, (id)(uintptr_t)data,
                                     OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            CFRelease(data);
        } else {
            free(a);
            s32_warn("iosurface: cannot map surface memory at %p into guest memory", host);
        }
    }
    pthread_mutex_unlock(&lock);
    return guest;
}

BRIDGE(b_IOSurfaceGetBaseAddress)
{
    IOSurfaceRef surface = surface_arg(c);
    uintptr_t host = 0;
    R32(c, surface ? guest_base(surface, &host) : 0);
}

BRIDGE(b_IOSurfaceGetBaseAddressOfPlane)
{
    IOSurfaceRef surface = surface_arg(c);
    uintptr_t plane = surface ? (uintptr_t)IOSurfaceGetBaseAddressOfPlane(surface, A(c, 1)) : 0;
    uintptr_t host = 0;
    uint32_t base = plane ? guest_base(surface, &host) : 0;
    size_t size = surface ? IOSurfaceGetAllocSize(surface) : 0;
    R32(c, base && plane >= host && plane - host < size ? base + (uint32_t)(plane - host) : 0);
}

static const struct bridge_def defs[] = {
    BFN("_IOSurfaceGetBaseAddress", b_IOSurfaceGetBaseAddress),
    BFN("_IOSurfaceGetBaseAddressOfPlane", b_IOSurfaceGetBaseAddressOfPlane),
};

void bridge_iosurface_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
