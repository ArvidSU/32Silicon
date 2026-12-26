#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { float x, y, w, h; } Rect;
typedef struct { float x, y; } Point;
typedef struct { float a, b, c, d, tx, ty; } Transform;
typedef const void *Ref;

extern uint32_t CGMainDisplayID(void);
extern int32_t CGGetActiveDisplayList(uint32_t max, uint32_t *displays, uint32_t *count);
extern int32_t CGGetDisplaysWithPoint(Point point, uint32_t max, uint32_t *displays, uint32_t *count);
extern Rect CGDisplayBounds(uint32_t display);
extern size_t CGDisplayPixelsWide(uint32_t display);
extern size_t CGDisplayPixelsHigh(uint32_t display);
extern size_t CGDisplayBitsPerPixel(uint32_t display);
extern Ref CGDisplayCurrentMode(uint32_t display);
extern Ref CGDisplayAvailableModes(uint32_t display);
extern Ref CGDisplayCopyAllDisplayModes(uint32_t display, Ref options);
extern size_t CGDisplayModeGetWidth(Ref mode);
extern size_t CGDisplayModeGetHeight(Ref mode);
extern double CGDisplayModeGetRefreshRate(Ref mode);
extern long CFArrayGetCount(Ref array);
extern Ref CFArrayGetValueAtIndex(Ref array, long index);
extern void CFRelease(Ref object);
extern Ref CGDisplayBestModeForParameters(uint32_t display, size_t bpp, size_t w, size_t h, int *exact);
extern Ref CGDisplayBestModeForParametersAndRefreshRate(uint32_t display, size_t bpp, size_t w, size_t h,
                                                        double refresh, int *exact);
extern int32_t CGDisplaySwitchToMode(uint32_t display, Ref mode);
extern int32_t CGDisplayCapture(uint32_t display);
extern int32_t CGDisplayRelease(uint32_t display);
extern int CGDisplayIsCaptured(uint32_t display);
extern int32_t CGShieldingWindowLevel(void);
extern uint32_t CGDisplayIDToOpenGLDisplayMask(uint32_t display);
extern int32_t CGGetDisplayTransferByTable(uint32_t display, uint32_t capacity, float *r, float *g, float *b,
                                           uint32_t *count);
extern int32_t CGSetDisplayTransferByTable(uint32_t display, uint32_t size, const float *r, const float *g,
                                           const float *b);
extern void CGDisplayRestoreColorSyncSettings(void);
extern int32_t CGSetLocalEventsSuppressionInterval(double seconds);

extern Ref CGColorSpaceCreateDeviceRGB(void);
extern void CGColorSpaceRelease(Ref space);
extern Ref CGBitmapContextCreate(void *data, size_t w, size_t h, size_t bpc, size_t rowbytes, Ref space,
                                 uint32_t info);
extern void *CGBitmapContextGetData(Ref context);
extern size_t CGBitmapContextGetWidth(Ref context);
extern size_t CGBitmapContextGetBytesPerRow(Ref context);
extern void CGContextRelease(Ref context);
extern void CGContextSetRGBFillColor(Ref context, float r, float g, float b, float a);
extern void CGContextFillRect(Ref context, Rect rect);
extern void CGContextClearRect(Ref context, Rect rect);
extern void CGContextScaleCTM(Ref context, float sx, float sy);
extern Transform CGContextGetCTM(Ref context);
extern void CGContextSetInterpolationQuality(Ref context, int quality);
extern void CGContextDrawImage(Ref context, Rect rect, Ref image);
extern void CGContextFlush(Ref context);
extern Ref CGDataProviderCreateWithData(void *info, const void *data, size_t size,
                                        void (*release)(void *info, const void *data, size_t size));
extern void CGDataProviderRelease(Ref provider);
extern Ref CGImageCreate(size_t w, size_t h, size_t bpc, size_t bpp, size_t rowbytes, Ref space, uint32_t info,
                         Ref provider, const float *decode, int interpolate, int intent);
extern Ref CGImageCreateWithPNGDataProvider(Ref provider, const float *decode, int interpolate, int intent);
extern size_t CGImageGetWidth(Ref image);
extern size_t CGImageGetHeight(Ref image);
extern size_t CGImageGetBitsPerPixel(Ref image);
extern uint32_t CGImageGetAlphaInfo(Ref image);
extern void CGImageRelease(Ref image);
extern int CGRectContainsPoint(Rect rect, Point point);
extern Rect CGRectIntersection(Rect a, Rect b);
extern float CGRectGetMaxX(Rect rect);
extern Transform CGAffineTransformMakeScale(float sx, float sy);
extern Point CGPointApplyAffineTransform(Point point, Transform t);
extern const Rect CGRectZero;

enum { kPremultipliedLast = 1, kNoneSkipLast = 5, kDefault = 0 };

static const unsigned char png[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00,
    0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x06, 0x00, 0x00, 0x00, 0x72, 0xb6, 0x0d, 0x24, 0x00, 0x00, 0x00, 0x13, 0x49,
    0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xf0, 0x1f, 0x0c, 0x81, 0x34, 0x08, 0x34, 0x00, 0x00, 0x49,
    0x49, 0x09, 0x78, 0x28, 0xa0, 0xdb, 0x77, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
};

static int released;

static void release_pixels(void *info, const void *data, size_t size)
{
    released = (int)(uintptr_t)info;
    printf("release callback size %u data ok %d\n", (unsigned)size, data != NULL);
    free((void *)data);
}

static void print_pixel(const char *label, const unsigned char *p)
{
    printf("%s %02x%02x%02x%02x\n", label, p[0], p[1], p[2], p[3]);
}

int main(void)
{
    uint32_t main_display = CGMainDisplayID();
    size_t native_w = CGDisplayPixelsWide(main_display), native_h = CGDisplayPixelsHigh(main_display);
    printf("main display %d size %d\n", main_display != 0, native_w > 0 && native_h > 0);
    Rect bounds = CGDisplayBounds(main_display);
    printf("bounds match %d\n", bounds.x == 0 && bounds.y == 0 && bounds.w == native_w && bounds.h == native_h);
    uint32_t count = 0, displays[4] = {0};
    CGGetActiveDisplayList(0, NULL, &count);
    printf("display count %u", count);
    CGGetActiveDisplayList(4, displays, &count);
    printf(" listed %u main %d\n", count, displays[0] == main_display);
    Point origin = {10, 10};
    CGGetDisplaysWithPoint(origin, 4, displays, &count);
    printf("displays at point %u\n", count);
    printf("mask %d modes %d current %d\n", CGDisplayIDToOpenGLDisplayMask(main_display) != 0,
           CGDisplayAvailableModes(main_display) != NULL, CGDisplayCurrentMode(main_display) != NULL);
    printf("capture %d captured %d\n", CGDisplayCapture(main_display), CGDisplayIsCaptured(main_display));
    int exact = -1;
    Ref mode = CGDisplayBestModeForParameters(main_display, 32, 800, 600, &exact);
    printf("best 800x600 %d exact %d\n", mode != NULL, exact);
    printf("switch %d", CGDisplaySwitchToMode(main_display, mode));
    bounds = CGDisplayBounds(main_display);
    printf(" now %ux%u@%u bounds %.0fx%.0f\n", (unsigned)CGDisplayPixelsWide(main_display),
           (unsigned)CGDisplayPixelsHigh(main_display), (unsigned)CGDisplayBitsPerPixel(main_display), bounds.w,
           bounds.h);
    printf("same mode object %d\n", CGDisplayBestModeForParameters(main_display, 32, 800, 600, NULL) == mode);
    mode = CGDisplayBestModeForParametersAndRefreshRate(main_display, 16, 640, 480, 60.0, &exact);
    printf("switch 16 bit %d", CGDisplaySwitchToMode(main_display, mode));
    printf(" now %ux%u@%u\n", (unsigned)CGDisplayPixelsWide(main_display), (unsigned)CGDisplayPixelsHigh(main_display),
           (unsigned)CGDisplayBitsPerPixel(main_display));
    printf("release %d restored %d captured %d\n", CGDisplayRelease(main_display),
           CGDisplayPixelsWide(main_display) == native_w && CGDisplayPixelsHigh(main_display) == native_h,
           CGDisplayIsCaptured(main_display));
    Ref all_modes = CGDisplayCopyAllDisplayModes(main_display, NULL);
    long mode_count = CFArrayGetCount(all_modes), fit = 0, desktop = 0, repeated = 0;
    for (long k = 0; k < mode_count; ++k) {
        Ref m = CFArrayGetValueAtIndex(all_modes, k);
        size_t w = CGDisplayModeGetWidth(m), h = CGDisplayModeGetHeight(m);
        fit += w <= native_w && h <= native_h;
        desktop += w == native_w && h == native_h;
        for (long j = 0; j < k; ++j) {
            Ref o = CFArrayGetValueAtIndex(all_modes, j);
            repeated += CGDisplayModeGetWidth(o) == w && CGDisplayModeGetHeight(o) == h &&
                        CGDisplayModeGetRefreshRate(o) == CGDisplayModeGetRefreshRate(m);
        }
    }
    CFRelease(all_modes);
    printf("all modes %d some fit %d desktop size listed %d repeated %ld\n", mode_count > 0, fit > 0, desktop > 0,
           repeated);
    printf("shielding level high %d suppression %d\n", CGShieldingWindowLevel() > 1000,
           CGSetLocalEventsSuppressionInterval(0.0));

    static float r[256], g[256], b[256];
    count = 0;
    CGGetDisplayTransferByTable(main_display, 256, r, g, b, &count);
    printf("gamma %u ends %.2f %.2f mid %.3f\n", count, r[0], r[255], g[128]);
    for (int k = 0; k < 256; ++k) r[k] = g[k] = b[k] = k / 510.0f;
    CGSetDisplayTransferByTable(main_display, 256, r, g, b);
    memset(r, 0, sizeof(r));
    CGGetDisplayTransferByTable(main_display, 256, r, g, b, &count);
    printf("gamma set %.3f", r[255]);
    CGDisplayRestoreColorSyncSettings();
    CGGetDisplayTransferByTable(main_display, 256, r, g, b, &count);
    printf(" restored %.2f\n", r[255]);

    Ref space = CGColorSpaceCreateDeviceRGB();
    static unsigned char canvas[16 * 64];
    memset(canvas, 0x11, sizeof(canvas));
    Ref bitmap = CGBitmapContextCreate(canvas, 16, 16, 8, 64, space, kPremultipliedLast);
    printf("bitmap %d data is ours %d width %u\n", bitmap != NULL, CGBitmapContextGetData(bitmap) == canvas,
           (unsigned)CGBitmapContextGetWidth(bitmap));
    Rect all = {0, 0, 16, 16}, left = {0, 0, 8, 16};
    CGContextClearRect(bitmap, all);
    CGContextSetRGBFillColor(bitmap, 1, 0, 0, 1);
    CGContextFillRect(bitmap, left);
    CGContextFlush(bitmap);
    print_pixel("left", canvas + 15 * 64 + 4 * 2);
    print_pixel("right", canvas + 15 * 64 + 4 * 12);

    unsigned char *pixels = malloc(4 * 4 * 4);
    for (int k = 0; k < 16; ++k) {
        pixels[k * 4 + 0] = (unsigned char)(k * 16);
        pixels[k * 4 + 1] = 0x40;
        pixels[k * 4 + 2] = 0x80;
        pixels[k * 4 + 3] = 0xff;
    }
    Ref provider = CGDataProviderCreateWithData((void *)7, pixels, 64, release_pixels);
    Ref image = CGImageCreate(4, 4, 8, 32, 16, space, kNoneSkipLast, provider, NULL, 0, kDefault);
    CGDataProviderRelease(provider);
    printf("image %ux%u bpp %u alpha %u\n", (unsigned)CGImageGetWidth(image), (unsigned)CGImageGetHeight(image),
           (unsigned)CGImageGetBitsPerPixel(image), CGImageGetAlphaInfo(image));
    CGContextSetInterpolationQuality(bitmap, 1);
    CGContextDrawImage(bitmap, all, image);
    CGImageRelease(image);
    printf("provider released with info %d\n", released);
    print_pixel("image top-left", canvas + 4 * 1 + 64 * 1);
    print_pixel("image bottom-right", canvas + 64 * 14 + 4 * 14);

    Ref png_provider = CGDataProviderCreateWithData(NULL, png, sizeof(png), NULL);
    Ref decoded = CGImageCreateWithPNGDataProvider(png_provider, NULL, 0, kDefault);
    CGDataProviderRelease(png_provider);
    printf("png %ux%u\n", (unsigned)CGImageGetWidth(decoded), (unsigned)CGImageGetHeight(decoded));
    CGContextClearRect(bitmap, all);
    CGContextDrawImage(bitmap, all, decoded);
    CGImageRelease(decoded);
    print_pixel("png top-left", canvas + 64 * 2 + 4 * 2);
    print_pixel("png top-right", canvas + 64 * 2 + 4 * 13);
    print_pixel("png bottom-left", canvas + 64 * 13 + 4 * 2);
    print_pixel("png bottom-right", canvas + 64 * 13 + 4 * 13);
    CGContextScaleCTM(bitmap, 2, 3);
    Transform ctm = CGContextGetCTM(bitmap);
    printf("ctm %.1f %.1f %.1f %.1f %.1f %.1f\n", ctm.a, ctm.b, ctm.c, ctm.d, ctm.tx, ctm.ty);
    CGContextRelease(bitmap);

    Ref owned = CGBitmapContextCreate(NULL, 5, 3, 8, 0, space, kPremultipliedLast);
    unsigned char *owned_data = CGBitmapContextGetData(owned);
    size_t owned_row = CGBitmapContextGetBytesPerRow(owned);
    Rect small = {0, 0, 5, 3};
    CGContextSetRGBFillColor(owned, 0, 0, 1, 1);
    CGContextFillRect(owned, small);
    printf("owned buffer %d row>=20 %d", owned_data != NULL, owned_row >= 20);
    print_pixel(" pixel", owned_data + owned_row + 4);
    CGContextRelease(owned);
    CGColorSpaceRelease(space);

    Rect a = {0, 0, 10, 10}, c = {5, 5, 10, 10};
    Point inside = {2, 3}, outside = {12, 1};
    Rect both = CGRectIntersection(a, c);
    printf("rect %d %d intersection %.0f %.0f %.0f %.0f maxx %.1f zero %.0f\n", CGRectContainsPoint(a, inside),
           CGRectContainsPoint(a, outside), both.x, both.y, both.w, both.h, CGRectGetMaxX(c), CGRectZero.w);
    Point scaled = CGPointApplyAffineTransform(inside, CGAffineTransformMakeScale(3, 0.5f));
    printf("transformed %.1f %.1f\n", scaled.x, scaled.y);
    return 0;
}
