#include <CoreVideo/CoreVideo.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int released;
static void *released_base;

static void release(void *refcon, const void *base)
{
    released = refcon == (void *)0x1234;
    released_base = (void *)base;
}

static volatile int ticks;

static CVReturn tick(CVDisplayLinkRef link, const CVTimeStamp *now, const CVTimeStamp *output, CVOptionFlags flags_in,
                     CVOptionFlags *flags_out, void *context)
{
    if (now && output && context == (void *)&ticks && now->version == 0) ++ticks;
    return kCVReturnSuccess;
}

int main(void)
{
    CVPixelBufferRef buffer = NULL;
    CVReturn r = CVPixelBufferCreate(NULL, 8, 4, kCVPixelFormatType_32BGRA, NULL, &buffer);
    printf("create %d size %zu x %zu rows ok %d format %d\n", r, CVPixelBufferGetWidth(buffer), CVPixelBufferGetHeight(buffer),
           CVPixelBufferGetBytesPerRow(buffer) >= 32, CVPixelBufferGetPixelFormatType(buffer) == kCVPixelFormatType_32BGRA);
    CVPixelBufferLockBaseAddress(buffer, 0);
    unsigned char *base = CVPixelBufferGetBaseAddress(buffer);
    size_t rows = CVPixelBufferGetBytesPerRow(buffer);
    memcpy(base + 2 * rows + 1 * 4, "\x01\x02\x03\x04", 4);
    CVPixelBufferUnlockBaseAddress(buffer, 0);
    CVPixelBufferLockBaseAddress(buffer, kCVPixelBufferLock_ReadOnly);
    base = CVPixelBufferGetBaseAddress(buffer);
    printf("written pixel survives unlock %d\n", base && !memcmp(base + 2 * rows + 4, "\x01\x02\x03\x04", 4));
    CVPixelBufferUnlockBaseAddress(buffer, kCVPixelBufferLock_ReadOnly);
    CGSize encoded = CVImageBufferGetEncodedSize(buffer);
    printf("encoded size %.0f x %.0f\n", encoded.width, encoded.height);
    CVPixelBufferRelease(buffer);

    static unsigned char pixels[4 * 2 * 4];
    CVPixelBufferRef wrapped = NULL;
    r = CVPixelBufferCreateWithBytes(NULL, 4, 2, kCVPixelFormatType_32BGRA, pixels, 16, release, (void *)0x1234, NULL, &wrapped);
    CVPixelBufferLockBaseAddress(wrapped, 0);
    printf("with bytes %d same memory %d\n", r, CVPixelBufferGetBaseAddress(wrapped) == pixels);
    CVPixelBufferUnlockBaseAddress(wrapped, 0);
    CVPixelBufferRelease(wrapped);
    printf("release callback %d base %d\n", released, released_base == pixels);

    CVPixelBufferRef planar = NULL;
    r = CVPixelBufferCreate(NULL, 8, 4, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, &planar);
    CVPixelBufferLockBaseAddress(planar, 0);
    unsigned char *luma = CVPixelBufferGetBaseAddressOfPlane(planar, 0), *chroma = CVPixelBufferGetBaseAddressOfPlane(planar, 1);
    printf("planar %d planes %zu luma %zu x %zu chroma %zu x %zu distinct %d\n", r, CVPixelBufferGetPlaneCount(planar),
           CVPixelBufferGetWidthOfPlane(planar, 0), CVPixelBufferGetHeightOfPlane(planar, 0),
           CVPixelBufferGetWidthOfPlane(planar, 1), CVPixelBufferGetHeightOfPlane(planar, 1),
           luma && chroma && luma != chroma);
    if (chroma) chroma[1] = 0x77;
    CVPixelBufferUnlockBaseAddress(planar, 0);
    CVPixelBufferLockBaseAddress(planar, kCVPixelBufferLock_ReadOnly);
    chroma = CVPixelBufferGetBaseAddressOfPlane(planar, 1);
    printf("chroma write survives %d\n", chroma && chroma[1] == 0x77);
    CVPixelBufferUnlockBaseAddress(planar, kCVPixelBufferLock_ReadOnly);
    CVPixelBufferRelease(planar);

    int width = 16, height = 8, format = kCVPixelFormatType_32ARGB;
    const void *keys[] = {kCVPixelBufferWidthKey, kCVPixelBufferHeightKey, kCVPixelBufferPixelFormatTypeKey};
    const void *values[] = {CFNumberCreate(NULL, kCFNumberIntType, &width), CFNumberCreate(NULL, kCFNumberIntType, &height),
                            CFNumberCreate(NULL, kCFNumberIntType, &format)};
    CFDictionaryRef attributes = CFDictionaryCreate(NULL, keys, values, 3, &kCFTypeDictionaryKeyCallBacks,
                                                    &kCFTypeDictionaryValueCallBacks);
    CVPixelBufferPoolRef pool = NULL;
    r = CVPixelBufferPoolCreate(NULL, NULL, attributes, &pool);
    CVPixelBufferRef pooled = NULL;
    CVReturn made = CVPixelBufferPoolCreatePixelBuffer(NULL, pool, &pooled);
    printf("pool %d buffer %d size %zu x %zu\n", r, made, CVPixelBufferGetWidth(pooled), CVPixelBufferGetHeight(pooled));
    CVPixelBufferRelease(pooled);
    CVPixelBufferPoolRelease(pool);
    CFRelease(attributes);

    CVDisplayLinkRef link = NULL;
    r = CVDisplayLinkCreateWithActiveCGDisplays(&link);
    CVReturn set = CVDisplayLinkSetOutputCallback(link, tick, (void *)&ticks);
    CVReturn started = CVDisplayLinkStart(link);
    for (int k = 0; k < 100 && ticks < 3; ++k) usleep(10000);
    CVDisplayLinkStop(link);
    CVTime period = CVDisplayLinkGetNominalOutputVideoRefreshPeriod(link);
    printf("display link %d callback %d start %d ticked %d period %d\n", r, set, started, ticks >= 3, period.timeScale > 0);
    CVDisplayLinkRelease(link);
    return 0;
}
