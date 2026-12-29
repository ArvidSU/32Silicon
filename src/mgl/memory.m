#import "mgl.h"
#include "../footprint.h"
#include <dlfcn.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

/* For S32_MEMORY_REPORT: every Metal resource that is made, by the function that made it, until it is freed. */

struct made {
    char what[160];
    uint64_t live, bytes, all;
};

static struct made made[4096];
static unsigned made_count;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static id<MTLDevice> watched;

@interface S32MemoryMark : NSObject {
  @public
    unsigned at;
    uint64_t bytes;
}
@end

@implementation S32MemoryMark
- (void)dealloc
{
    pthread_mutex_lock(&lock);
    --made[at].live;
    made[at].bytes -= bytes;
    pthread_mutex_unlock(&lock);
    [super dealloc];
}
@end

static id note(id<MTLResource> r, const char *what)
{
    if (!r) return r;
    static char key;
    S32MemoryMark *mark = [S32MemoryMark new];
    mark->bytes = r.allocatedSize;
    pthread_mutex_lock(&lock);
    unsigned k = 0;
    while (k < made_count && strcmp(made[k].what, what)) ++k;
    if (k == made_count && k < 4095) snprintf(made[made_count++].what, sizeof(made[0].what), "%s", what);
    mark->at = k;
    ++made[k].live;
    made[k].bytes += mark->bytes;
    made[k].all += mark->bytes;
    pthread_mutex_unlock(&lock);
    objc_setAssociatedObject(r, &key, mark, OBJC_ASSOCIATION_RETAIN);
    [mark release];
    return r;
}

static const char *maker(void *address)
{
    Dl_info info;
    return dladdr(address, &info) && info.dli_sname ? info.dli_sname : "?";
}

static const char *const storages[] = {"shared", "managed", "private", "memoryless"};

static id (*texture_was)(id, SEL, MTLTextureDescriptor *);
static id texture_made(id self, SEL s, MTLTextureDescriptor *d)
{
    char what[160];
    snprintf(what, sizeof(what), "texture %s %lux%lux%lu format %lu levels %lu samples %lu usage %lx %s", storages[d.storageMode & 3], (unsigned long)d.width,
             (unsigned long)d.height, (unsigned long)(d.depth * d.arrayLength), (unsigned long)d.pixelFormat, (unsigned long)d.mipmapLevelCount,
             (unsigned long)d.sampleCount, (unsigned long)d.usage, maker(__builtin_return_address(0)));
    return note(texture_was(self, s, d), what);
}

static id (*surface_was)(id, SEL, MTLTextureDescriptor *, IOSurfaceRef, NSUInteger);
static id surface_made(id self, SEL s, MTLTextureDescriptor *d, IOSurfaceRef surface, NSUInteger plane)
{
    char what[160];
    snprintf(what, sizeof(what), "texture on an IOSurface %lux%lu format %lu %s", (unsigned long)d.width, (unsigned long)d.height,
             (unsigned long)d.pixelFormat, maker(__builtin_return_address(0)));
    return note(surface_was(self, s, d, surface, plane), what);
}

static id buffer(id made_one, MTLResourceOptions options, const char *by)
{
    char what[160];
    snprintf(what, sizeof(what), "buffer %s %s", storages[options >> MTLResourceStorageModeShift & 3], by);
    return note(made_one, what);
}

static id (*length_was)(id, SEL, NSUInteger, MTLResourceOptions);
static id length_made(id self, SEL s, NSUInteger length, MTLResourceOptions options)
{
    return buffer(length_was(self, s, length, options), options, maker(__builtin_return_address(0)));
}

static id (*bytes_was)(id, SEL, const void *, NSUInteger, MTLResourceOptions);
static id bytes_made(id self, SEL s, const void *bytes, NSUInteger length, MTLResourceOptions options)
{
    return buffer(bytes_was(self, s, bytes, length, options), options, maker(__builtin_return_address(0)));
}

static id (*wrapped_was)(id, SEL, void *, NSUInteger, MTLResourceOptions, void (^)(void *, NSUInteger));
static id wrapped_made(id self, SEL s, void *bytes, NSUInteger length, MTLResourceOptions options, void (^done)(void *, NSUInteger))
{
    return buffer(wrapped_was(self, s, bytes, length, options, done), options, maker(__builtin_return_address(0)));
}

static int by_bytes(const void *a, const void *b)
{
    const struct made *x = a, *y = b;
    return x->bytes < y->bytes ? 1 : x->bytes > y->bytes ? -1 : 0;
}

static void report(FILE *f)
{
    static struct made now[4096];
    pthread_mutex_lock(&lock);
    unsigned n = made_count;
    memcpy(now, made, n * sizeof(*now));
    pthread_mutex_unlock(&lock);
    qsort(now, n, sizeof(*now), by_bytes);
    uint64_t textures = 0, buffers = 0;
    for (unsigned k = 0; k < n; ++k) *(now[k].what[0] == 't' ? &textures : &buffers) += now[k].bytes;
    const double mb = 1 << 20;
    fprintf(f, "[memory] Metal: %.1f MB by the device, %.1f MB textures, %.1f MB buffers\n", watched.currentAllocatedSize / mb, textures / mb, buffers / mb);
    for (unsigned k = 0; k < n && k < 60 && now[k].bytes; ++k)
        fprintf(f, "[memory]   %8.2f MB %6llu  %s (%.1f MB in all)\n", now[k].bytes / mb, now[k].live, now[k].what, now[k].all / mb);
}

static void *swap(id<MTLDevice> device, SEL selector, void *with)
{
    Method m = class_getInstanceMethod(object_getClass(device), selector);
    return m ? (void *)method_setImplementation(m, (IMP)with) : NULL;
}

void mgl_watch_memory(id<MTLDevice> device)
{
    if (!s32_memory_reporting || watched) return;
    watched = [device retain];
    *(void **)&texture_was = swap(device, @selector(newTextureWithDescriptor:), (void *)texture_made);
    *(void **)&surface_was = swap(device, @selector(newTextureWithDescriptor:iosurface:plane:), (void *)surface_made);
    *(void **)&length_was = swap(device, @selector(newBufferWithLength:options:), (void *)length_made);
    *(void **)&bytes_was = swap(device, @selector(newBufferWithBytes:length:options:), (void *)bytes_made);
    *(void **)&wrapped_was = swap(device, @selector(newBufferWithBytesNoCopy:length:options:deallocator:), (void *)wrapped_made);
    s32_memory_graphics = report;
}
