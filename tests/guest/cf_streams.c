#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct stats {
    int allocations;
    int frees;
    int reallocations;
    int released;
};

static void *counting_allocate(CFIndex size, CFOptionFlags hint, void *info)
{
    ((struct stats *)info)->allocations++;
    return malloc((size_t)size);
}

static void *counting_reallocate(void *ptr, CFIndex size, CFOptionFlags hint, void *info)
{
    ((struct stats *)info)->reallocations++;
    return realloc(ptr, (size_t)size);
}

static void counting_deallocate(void *ptr, void *info)
{
    ((struct stats *)info)->frees++;
    free(ptr);
}

static void counting_release(const void *info)
{
    ((struct stats *)info)->released++;
}

static void allocators(void)
{
    struct stats stats = {0, 0, 0, 0};
    CFAllocatorContext context = {0, &stats, NULL, counting_release, NULL, counting_allocate, counting_reallocate, counting_deallocate, NULL};
    CFAllocatorRef a = CFAllocatorCreate(NULL, &context);
    UInt8 bytes[200];
    memset(bytes, 7, sizeof(bytes));
    CFDataRef d = CFDataCreate(a, bytes, sizeof(bytes));
    printf("data through allocator: %d allocator matches %d\n", stats.allocations > 0, CFGetAllocator(d) == a);
    printf("data contents: %d %ld\n", CFDataGetBytePtr(d)[199], (long)CFDataGetLength(d));
    CFRelease(d);
    printf("freed: %d\n", stats.frees > 0);
    int before = stats.allocations;
    void *p = CFAllocatorAllocate(a, 64, 0);
    memset(p, 1, 64);
    p = CFAllocatorReallocate(a, p, 128, 0);
    CFAllocatorDeallocate(a, p);
    printf("direct calls: %d %d\n", stats.allocations - before, stats.reallocations);
    CFAllocatorContext back;
    memset(&back, 0, sizeof(back));
    CFAllocatorGetContext(a, &back);
    printf("context info: %d allocate %d\n", back.info == &stats, back.allocate == counting_allocate);
    CFRelease(a);
    printf("allocator released info: %d\n", stats.released);
    void *q = CFAllocatorAllocate(kCFAllocatorDefault, 32, 0);
    printf("default allocator: %d\n", q != NULL);
    CFAllocatorDeallocate(kCFAllocatorDefault, q);
    printf("null allocator gives nothing: %d\n", CFAllocatorAllocate(kCFAllocatorNull, 32, 0) == NULL);
    CFDataRef plain = CFDataCreate(NULL, bytes, 16);
    printf("default allocator identity: %d %d\n", CFGetAllocator(plain) == kCFAllocatorSystemDefault,
           CFAllocatorGetDefault() == kCFAllocatorSystemDefault);
    CFRelease(plain);
}

static void file_streams(void)
{
    char path[] = "/tmp/cf-stream-test.XXXXXX";
    int fd = mkstemp(path);
    close(fd);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CFWriteStreamRef w = CFWriteStreamCreateWithFile(NULL, url);
    printf("write open: %d status %d\n", CFWriteStreamOpen(w), (int)CFWriteStreamGetStatus(w));
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, CFSTR("Is3D"), kCFBooleanTrue);
    CFDictionarySetValue(d, CFSTR("Name"), CFSTR("stream"));
    CFStringRef error = NULL;
    CFIndex written = CFPropertyListWriteToStream(d, w, kCFPropertyListXMLFormat_v1_0, &error);
    printf("plist written: %d error %d\n", written > 100, error != NULL);
    printf("raw write: %ld\n", (long)CFWriteStreamWrite(w, (const UInt8 *)"\n", 1));
    CFWriteStreamClose(w);
    CFRelease(w);

    CFReadStreamRef r = CFReadStreamCreateWithFile(NULL, url);
    printf("read open: %d\n", CFReadStreamOpen(r));
    CFPropertyListFormat format = 0;
    CFPropertyListRef back = CFPropertyListCreateFromStream(NULL, r, 0, kCFPropertyListImmutable, &format, &error);
    printf("read back equal: %d format %d\n", back && CFEqual(back, d), (int)format);
    CFReadStreamClose(r);
    CFRelease(r);
    if (back) CFRelease(back);

    r = CFReadStreamCreateWithFile(NULL, url);
    CFReadStreamOpen(r);
    UInt8 buffer[16];
    CFIndex got = CFReadStreamRead(r, buffer, 5);
    printf("first bytes: %ld %.5s more %d\n", (long)got, buffer, CFReadStreamHasBytesAvailable(r));
    while (CFReadStreamRead(r, buffer, sizeof(buffer)) > 0) {
    }
    printf("at end: %d\n", (int)CFReadStreamGetStatus(r));
    CFStreamError e = CFReadStreamGetError(r);
    printf("no error: %ld %d\n", (long)e.domain, (int)e.error);
    CFReadStreamClose(r);
    CFRelease(r);
    unlink(path);

    r = CFReadStreamCreateWithFile(NULL, url);
    printf("missing file opens: %d status %d\n", CFReadStreamOpen(r), (int)CFReadStreamGetStatus(r));
    CFRelease(r);
    CFRelease(url);
    CFRelease(d);
}

static void memory_streams(void)
{
    static const UInt8 source[] = "memory stream contents";
    CFReadStreamRef r = CFReadStreamCreateWithBytesNoCopy(NULL, source, sizeof(source) - 1, kCFAllocatorNull);
    CFReadStreamOpen(r);
    UInt8 buffer[64] = {0};
    CFIndex got = CFReadStreamRead(r, buffer, sizeof(buffer));
    printf("memory read: %ld [%s]\n", (long)got, buffer);
    CFReadStreamClose(r);
    CFRelease(r);

    CFWriteStreamRef w = CFWriteStreamCreateWithAllocatedBuffers(NULL, NULL);
    CFWriteStreamOpen(w);
    CFWriteStreamWrite(w, (const UInt8 *)"hello ", 6);
    CFWriteStreamWrite(w, (const UInt8 *)"buffers", 7);
    CFDataRef data = CFWriteStreamCopyProperty(w, kCFStreamPropertyDataWritten);
    printf("allocated buffers: %ld [%.*s]\n", (long)CFDataGetLength(data), (int)CFDataGetLength(data), CFDataGetBytePtr(data));
    CFRelease(data);
    CFWriteStreamClose(w);
    CFRelease(w);

    UInt8 fixed[8];
    memset(fixed, '.', sizeof(fixed));
    w = CFWriteStreamCreateWithBuffer(NULL, fixed, sizeof(fixed));
    CFWriteStreamOpen(w);
    CFIndex n = CFWriteStreamWrite(w, (const UInt8 *)"01234", 5);
    CFIndex m = CFWriteStreamWrite(w, (const UInt8 *)"56789", 5);
    printf("fixed buffer: %ld %ld [%.8s] can accept %d\n", (long)n, (long)m, fixed, CFWriteStreamCanAcceptBytes(w));
    CFWriteStreamClose(w);
    CFRelease(w);
}

int main(void)
{
    allocators();
    file_streams();
    memory_streams();
    return 0;
}
