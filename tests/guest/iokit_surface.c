// sdk: 10.6
#include <CoreFoundation/CoreFoundation.h>
#include <CoreVideo/CoreVideo.h>
#include <IOSurface/IOSurface.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static CFNumberRef number(int value) { return CFNumberCreate(NULL, kCFNumberIntType, &value); }

static void put(CFMutableDictionaryRef d, CFStringRef key, int value)
{
    CFNumberRef n = number(value);
    CFDictionarySetValue(d, key, n);
    CFRelease(n);
}

static IOSurfaceRef make_surface(void)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    put(d, kIOSurfaceWidth, 64);
    put(d, kIOSurfaceHeight, 32);
    put(d, kIOSurfaceBytesPerElement, 4);
    put(d, kIOSurfacePixelFormat, 'BGRA');
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}

static CFDictionaryRef plane(int width, int height, int bpe, int offset)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    put(d, kIOSurfacePlaneWidth, width);
    put(d, kIOSurfacePlaneHeight, height);
    put(d, kIOSurfacePlaneBytesPerElement, bpe);
    put(d, kIOSurfacePlaneBytesPerRow, 64);
    put(d, kIOSurfacePlaneOffset, offset);
    put(d, kIOSurfacePlaneSize, 64 * height);
    return d;
}

int main(void)
{
    IOSurfaceRef s = make_surface();
    printf("surface %d alloc %lu bpr %lu\n", s != NULL, (unsigned long)IOSurfaceGetAllocSize(s),
           (unsigned long)IOSurfaceGetBytesPerRow(s));
    uint8_t *base = IOSurfaceGetBaseAddress(s);
    printf("base %d page aligned %d stable %d plane0 same %d\n", base != NULL, ((uintptr_t)base & 0xfff) == 0,
           IOSurfaceGetBaseAddress(s) == base, IOSurfaceGetBaseAddressOfPlane(s, 0) == base);
    IOSurfaceLock(s, 0, NULL);
    for (int k = 0; k < 16; ++k) base[k] = (uint8_t)(0x10 + k);
    base[IOSurfaceGetBytesPerRow(s) * IOSurfaceGetHeight(s) - 1] = 0x5a;
    IOSurfaceUnlock(s, 0, NULL);

    CVPixelBufferRef buffer = NULL;
    printf("pixel buffer %d\n", CVPixelBufferCreateWithIOSurface(NULL, s, NULL, &buffer));
    CVPixelBufferLockBaseAddress(buffer, 0);
    uint8_t *mirror = CVPixelBufferGetBaseAddress(buffer);
    printf("host sees guest writes %d %d\n", mirror && mirror[0] == 0x10 && mirror[15] == 0x1f,
           mirror && mirror[CVPixelBufferGetBytesPerRow(buffer) * CVPixelBufferGetHeight(buffer) - 1] == 0x5a);
    if (mirror) mirror[1] = 0xee;
    CVPixelBufferUnlockBaseAddress(buffer, 0);
    IOSurfaceLock(s, kIOSurfaceLockReadOnly, NULL);
    printf("guest sees host writes %d\n", base[1] == 0xee);
    IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, NULL);
    CVPixelBufferRelease(buffer);

    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    put(d, kIOSurfaceWidth, 64);
    put(d, kIOSurfaceHeight, 32);
    put(d, kIOSurfacePixelFormat, '420v');
    CFDictionaryRef planes[2] = {plane(64, 32, 1, 0), plane(32, 16, 2, 64 * 32)};
    CFArrayRef list = CFArrayCreate(NULL, (const void **)planes, 2, &kCFTypeArrayCallBacks);
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, list);
    IOSurfaceRef planar = IOSurfaceCreate(d);
    printf("planar %d planes %lu\n", planar != NULL, planar ? (unsigned long)IOSurfaceGetPlaneCount(planar) : 0UL);
    if (planar) {
        uint8_t *b = IOSurfaceGetBaseAddress(planar);
        uint8_t *p0 = IOSurfaceGetBaseAddressOfPlane(planar, 0), *p1 = IOSurfaceGetBaseAddressOfPlane(planar, 1);
        printf("plane offsets %ld %ld past end %p\n", (long)(p0 - b), (long)(p1 - b), IOSurfaceGetBaseAddressOfPlane(planar, 2));
        IOSurfaceLock(planar, 0, NULL);
        p1[0] = 0x77;
        printf("plane write visible %d\n", b[p1 - b] == 0x77);
        IOSurfaceUnlock(planar, 0, NULL);
        CFRelease(planar);
    }
    CFRelease(list);
    CFRelease(planes[0]);
    CFRelease(planes[1]);
    CFRelease(d);

    IOSurfaceRef again = make_surface();
    uint8_t *other = IOSurfaceGetBaseAddress(again);
    printf("second surface distinct %d\n", other != NULL && other != base);
    CFRelease(s);
    IOSurfaceRef third = make_surface();
    printf("third surface %d\n", IOSurfaceGetBaseAddress(third) != NULL);
    CFRelease(third);
    CFRelease(again);
    printf("done\n");
    return 0;
}
