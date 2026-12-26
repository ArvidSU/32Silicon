// sdk: 10.6
#include <ApplicationServices/ApplicationServices.h>
#include <CoreVideo/CoreVideo.h>
#include <IOSurface/IOSurface.h>
#include <mach/mach.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

extern Boolean CVImageBufferIsFlipped(CVImageBufferRef);
extern CGColorSpaceRef CVImageBufferCreateColorSpaceFromAttachments(CFDictionaryRef);
extern CVReturn CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(CFAllocatorRef, CVPixelBufferPoolRef, CFDictionaryRef, CVPixelBufferRef *);
extern int32_t IOSurfaceGetUseCount(IOSurfaceRef);
extern void IOSurfaceIncrementUseCount(IOSurfaceRef), IOSurfaceDecrementUseCount(IOSurfaceRef), IOSurfaceRemoveAllValues(IOSurfaceRef);
extern Boolean IOSurfaceIsInUse(IOSurfaceRef);
extern CFDictionaryRef IOSurfaceCopyAllValues(IOSurfaceRef);

static const char *S(CFTypeRef value)
{
    static char text[4][256];
    static int turn;
    char *out = text[turn = (turn + 1) & 3];
    if (!value) return "none";
    if (CFGetTypeID(value) == CFStringGetTypeID()) CFStringGetCString(value, out, 256, kCFStringEncodingUTF8);
    else if (CFGetTypeID(value) == CFNumberGetTypeID()) { double d = 0; CFNumberGetValue(value, kCFNumberDoubleType, &d); snprintf(out, 256, "%g", d); }
    else if (CFGetTypeID(value) == CFBooleanGetTypeID()) return CFBooleanGetValue(value) ? "true" : "false";
    else if (CFGetTypeID(value) == CFDictionaryGetTypeID()) snprintf(out, 256, "dictionary of %d", (int)CFDictionaryGetCount(value));
    else if (CFGetTypeID(value) == CFArrayGetTypeID()) snprintf(out, 256, "array of %d", (int)CFArrayGetCount(value));
    else return "something";
    return out;
}
static CFNumberRef N(int value) { return CFNumberCreate(NULL, kCFNumberIntType, &value); }
static CFDictionaryRef D(int count, ...)
{
    const void *keys[8], *values[8];
    va_list a;
    va_start(a, count);
    for (int k = 0; k < count; ++k) keys[k] = va_arg(a, const void *), values[k] = va_arg(a, const void *);
    va_end(a);
    return CFDictionaryCreate(NULL, keys, values, count, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static int released;
static void planes_gone(void *context, const void *data, size_t size, size_t count, const void **planes) { released += (int)count + (context == &released); free((void *)data); }

static void buffers(void)
{
    CVPixelBufferRef b = NULL;
    CVReturn r = CVPixelBufferCreate(NULL, 64, 32, k32ARGBPixelFormat, NULL, &b);
    CVBufferRetain(b);
    CVPixelBufferRetain(b);
    printf("create %d count %d size %d", r, (int)CFGetRetainCount(b), (int)CVPixelBufferGetDataSize(b) >= 64 * 32 * 4);
    CVBufferRelease(b), CVPixelBufferRelease(b);
    CVBufferSetAttachment(b, CFSTR("own"), CFSTR("value"), kCVAttachmentMode_ShouldPropagate);
    CVBufferSetAttachment(b, CFSTR("private"), CFSTR("kept"), kCVAttachmentMode_ShouldNotPropagate);
    CVAttachmentMode mode = 9;
    CFTypeRef value = CVBufferGetAttachment(b, CFSTR("own"), &mode);
    printf(" attachment %s %u", S(value), mode);
    value = CVBufferGetAttachment(b, CFSTR("nothing"), &mode);
    printf(" missing %s\n", S(value));
    CFDictionaryRef more = D(2, CFSTR("a"), CFSTR("1"), CFSTR("b"), CFSTR("2"));
    CVBufferSetAttachments(b, more, kCVAttachmentMode_ShouldPropagate);
    printf("propagating %s not %s", S(CVBufferGetAttachments(b, kCVAttachmentMode_ShouldPropagate)), S(CVBufferGetAttachments(b, kCVAttachmentMode_ShouldNotPropagate)));
    CVPixelBufferRef other = NULL;
    CVPixelBufferCreate(NULL, 64, 32, k32ARGBPixelFormat, NULL, &other);
    CVBufferPropagateAttachments(b, other);
    printf(" passed on %s %s %s", S(CVBufferGetAttachment(other, CFSTR("own"), NULL)), S(CVBufferGetAttachment(other, CFSTR("b"), NULL)), S(CVBufferGetAttachment(other, CFSTR("private"), NULL)));
    CVBufferRemoveAttachment(b, CFSTR("a"));
    printf(" removed %s", S(CVBufferGetAttachment(b, CFSTR("a"), NULL)));
    CVBufferRemoveAllAttachments(b);
    printf(" all %s\n", S(CVBufferGetAttachments(b, kCVAttachmentMode_ShouldPropagate)));
    CGRect clean = CVImageBufferGetCleanRect(b);
    CGSize shown = CVImageBufferGetDisplaySize(b);
    printf("clean %g %g %g %g shown %g %g flipped %d space %d", clean.origin.x, clean.origin.y, clean.size.width, clean.size.height, shown.width, shown.height, CVImageBufferIsFlipped(b), CVImageBufferGetColorSpace(b) != NULL);
    CFDictionaryRef aperture = D(4, kCVImageBufferCleanApertureWidthKey, N(40), kCVImageBufferCleanApertureHeightKey, N(20), kCVImageBufferCleanApertureHorizontalOffsetKey, N(2), kCVImageBufferCleanApertureVerticalOffsetKey, N(0));
    CFDictionaryRef aspect = D(2, kCVImageBufferPixelAspectRatioHorizontalSpacingKey, N(2), kCVImageBufferPixelAspectRatioVerticalSpacingKey, N(1));
    CVBufferSetAttachment(b, kCVImageBufferCleanApertureKey, aperture, 1);
    CVBufferSetAttachment(b, kCVImageBufferPixelAspectRatioKey, aspect, 1);
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CVBufferSetAttachment(b, kCVImageBufferCGColorSpaceKey, space, 1);
    clean = CVImageBufferGetCleanRect(b), shown = CVImageBufferGetDisplaySize(b);
    printf(" with attachments %g %g %g %g shown %g %g space %d\n", clean.origin.x, clean.origin.y, clean.size.width, clean.size.height, shown.width, shown.height, CVImageBufferGetColorSpace(b) == space);
    CFDictionaryRef video = D(3, kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_709_2, kCVImageBufferColorPrimariesKey, kCVImageBufferColorPrimaries_ITU_R_709_2, kCVImageBufferTransferFunctionKey, kCVImageBufferTransferFunction_ITU_R_709_2);
    CGColorSpaceRef made = CVImageBufferCreateColorSpaceFromAttachments(video);
    printf("space from attachments %d components %d", made != NULL, made ? (int)CGColorSpaceGetNumberOfComponents(made) : 0);
    size_t left = 9, right = 9, top = 9, bottom = 9;
    CVPixelBufferRef edged = NULL;
    CVPixelBufferCreate(NULL, 16, 16, k32ARGBPixelFormat, D(2, kCVPixelBufferExtendedPixelsRightKey, N(4), kCVPixelBufferExtendedPixelsBottomKey, N(4)), &edged);
    CVPixelBufferGetExtendedPixels(edged, &left, &right, &top, &bottom);
    CVPixelBufferLockBaseAddress(edged, 0);
    unsigned *pixels = CVPixelBufferGetBaseAddress(edged);
    size_t row = CVPixelBufferGetBytesPerRow(edged) / 4;
    for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) pixels[(size_t)y * row + (size_t)x] = (unsigned)(y * 256 + x);
    r = CVPixelBufferFillExtendedPixels(edged);
    printf(" extended %d %d %d %d %d enough %d filled %x %x\n", r, (int)left, right >= 4, (int)top, bottom >= 4, row >= 20, pixels[5 * row + 17], pixels[17 * row + 3]);
    CVPixelBufferUnlockBaseAddress(edged, 0);
    unsigned char *memory = calloc(1, 64 * 32 * 2);
    void *planes[2] = {memory, memory + 64 * 32};
    size_t widths[2] = {64, 32}, heights[2] = {32, 16}, rows[2] = {64, 64};
    CVPixelBufferRef two = NULL;
    r = CVPixelBufferCreateWithPlanarBytes(NULL, 64, 32, '420v', memory, 64 * 32 * 2, 2, planes, widths, heights, rows, planes_gone, &released, NULL, &two);
    CVPixelBufferLockBaseAddress(two, 0);
    printf("planar %d planes %d rows %d %d own memory %d", r, (int)CVPixelBufferGetPlaneCount(two), (int)CVPixelBufferGetBytesPerRowOfPlane(two, 0), (int)CVPixelBufferGetBytesPerRowOfPlane(two, 1), CVPixelBufferGetBaseAddressOfPlane(two, 1) == planes[1]);
    CVPixelBufferUnlockBaseAddress(two, 0);
    CVPixelBufferRelease(two);
    printf(" released %d", released);
    printf(" surface %d", CVPixelBufferGetIOSurface(b) != NULL);
    CVPixelBufferRef surfaced = NULL;
    r = CVPixelBufferCreate(NULL, 64, 32, k32BGRAPixelFormat, D(1, kCVPixelBufferIOSurfacePropertiesKey, D(0)), &surfaced);
    IOSurfaceRef s = CVPixelBufferGetIOSurface(surfaced);
    printf(" with one %d %d %d\n", r, s != NULL, s ? (int)IOSurfaceGetWidth(s) : 0);
}

static void formats(void)
{
    CFDictionaryRef d = CVPixelFormatDescriptionCreateWithPixelFormatType(NULL, k32ARGBPixelFormat);
    printf("format bits %s qd %s gl %s", S(d ? CFDictionaryGetValue(d, kCVPixelFormatBitsPerBlock) : NULL), S(d ? CFDictionaryGetValue(d, kCVPixelFormatQDCompatibility) : NULL), S(d ? CFDictionaryGetValue(d, kCVPixelFormatOpenGLCompatibility) : NULL));
    CFArrayRef all = CVPixelFormatDescriptionArrayCreateWithAllPixelFormatTypes(NULL);
    printf(" known %d", all && CFArrayGetCount(all) > 10);
    CFDictionaryRef own = D(3, kCVPixelFormatName, CFSTR("mine"), kCVPixelFormatConstant, N('mine'), kCVPixelFormatBitsPerBlock, N(16));
    CVPixelFormatDescriptionRegisterDescriptionWithPixelFormatType(own, 'mine');
    d = CVPixelFormatDescriptionCreateWithPixelFormatType(NULL, 'mine');
    printf(" own %s", S(d ? CFDictionaryGetValue(d, kCVPixelFormatName) : NULL));
    CVPixelBufferRef b = NULL;
    CVReturn r = CVPixelBufferCreate(NULL, 8, 4, 'mine', NULL, &b);
    printf(" buffer %d row %d\n", r, b ? CVPixelBufferGetBytesPerRow(b) >= 16 : 0);
    CFDictionaryRef wanted[2] = {D(2, kCVPixelBufferWidthKey, N(64), kCVPixelBufferBytesPerRowAlignmentKey, N(16)), D(2, kCVPixelBufferPixelFormatTypeKey, N(k32ARGBPixelFormat), kCVPixelBufferBytesPerRowAlignmentKey, N(64))};
    CFArrayRef both = CFArrayCreate(NULL, (const void **)wanted, 2, &kCFTypeArrayCallBacks);
    CFDictionaryRef resolved = NULL;
    r = CVPixelBufferCreateResolvedAttributesDictionary(NULL, both, &resolved);
    printf("resolved %d width %s alignment %s", r, S(resolved ? CFDictionaryGetValue(resolved, kCVPixelBufferWidthKey) : NULL), S(resolved ? CFDictionaryGetValue(resolved, kCVPixelBufferBytesPerRowAlignmentKey) : NULL));
    CVPixelBufferPoolRef pool = NULL;
    r = CVPixelBufferPoolCreate(NULL, D(1, kCVPixelBufferPoolMinimumBufferCountKey, N(2)), D(3, kCVPixelBufferWidthKey, N(32), kCVPixelBufferHeightKey, N(16), kCVPixelBufferPixelFormatTypeKey, N(k32ARGBPixelFormat)), &pool);
    CVPixelBufferPoolRetain(pool);
    printf(" pool %d type %d count %s of %s", r, CFGetTypeID(pool) == CVPixelBufferPoolGetTypeID(), S(CFDictionaryGetValue(CVPixelBufferPoolGetAttributes(pool), kCVPixelBufferPoolMinimumBufferCountKey)), S(CFDictionaryGetValue(CVPixelBufferPoolGetPixelBufferAttributes(pool), kCVPixelBufferWidthKey)));
    CVPixelBufferPoolRelease(pool);
    CVPixelBufferRef first = NULL, second = NULL;
    CFDictionaryRef limit = D(1, CFSTR("BufferPoolAllocationThreshold"), N(1));
    r = CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(NULL, pool, limit, &first);
    printf(" one %d %d", r, first ? (int)CVPixelBufferGetWidth(first) : 0);
    r = CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(NULL, pool, limit, &second);
    printf(" over the limit %d %d\n", r, second != NULL);
}

static volatile int ticks;
static CVReturn tick(CVDisplayLinkRef link, const CVTimeStamp *now, const CVTimeStamp *out, CVOptionFlags in, CVOptionFlags *flags, void *context) { ++ticks; return kCVReturnSuccess; }

static void links(void)
{
    CGDirectDisplayID main_display = CGMainDisplayID(), list[1] = {main_display};
    CVDisplayLinkRef a = NULL, b = NULL, c = NULL;
    int r = CVDisplayLinkCreateWithCGDisplay(main_display, &a);
    if (r) {
        printf("link: no display runs\n");
        return;
    }
    printf("link %d", r);
    printf(" %d", CVDisplayLinkCreateWithCGDisplays(list, 1, &b));
    printf(" %d", CVDisplayLinkCreateWithOpenGLDisplayMask(CGDisplayIDToOpenGLDisplayMask(main_display), &c));
    CVDisplayLinkRetain(a);
    CVDisplayLinkRelease(a);
    printf(" type %d display %d %d", CFGetTypeID(a) == CVDisplayLinkGetTypeID(), CVDisplayLinkGetCurrentCGDisplay(a) == main_display, CVDisplayLinkGetCurrentCGDisplay(c) == main_display);
    printf(" set %d running %d", CVDisplayLinkSetCurrentCGDisplay(b, main_display), CVDisplayLinkIsRunning(a));
    CVDisplayLinkSetOutputCallback(a, tick, NULL);
    r = CVDisplayLinkStart(a);
    for (int k = 0; k < 1000 && ticks < 5; ++k) usleep(2000);
    printf(" start %d running %d ticks %d\n", r, CVDisplayLinkIsRunning(a), ticks >= 5);
    CVTimeStamp now = {0}, there = {0};
    r = CVDisplayLinkGetCurrentTime(a, &now);
    printf("time %d video %d host %d", r, (now.flags & kCVTimeStampVideoTimeValid) != 0, (now.flags & kCVTimeStampHostTimeValid) != 0);
    there.version = 0;
    there.flags = kCVTimeStampHostTimeValid;
    r = CVDisplayLinkTranslateTime(a, &now, &there);
    printf(" translate %d host %d", r, there.hostTime != 0);
    CVTime latency = CVDisplayLinkGetOutputVideoLatency(a);
    double period = CVDisplayLinkGetActualOutputVideoRefreshPeriod(a);
    printf(" latency %d period %d", (latency.flags & kCVTimeIsIndefinite) == 0, period > 0.001 && period < 0.1);
    printf(" stop %d running %d delta %d\n", CVDisplayLinkStop(a), CVDisplayLinkIsRunning(a), CVGetHostClockMinimumTimeDelta() > 0);
    CVDisplayLinkRelease(a), CVDisplayLinkRelease(b), CVDisplayLinkRelease(c);
}

static void surfaces(void)
{
    CFDictionaryRef wanted = D(5, kIOSurfaceWidth, N(64), kIOSurfaceHeight, N(32), kIOSurfaceBytesPerElement, N(4), kIOSurfacePixelFormat, N('BGRA'), kIOSurfaceIsGlobal, kCFBooleanTrue);
    IOSurfaceRef s = IOSurfaceCreate(wanted);
    if (!s) {
        printf("no surfaces\n");
        return;
    }
    printf("surface %d type %d format %.4s element %d %d %d", s != NULL, CFGetTypeID(s) == IOSurfaceGetTypeID(), (char *)&(unsigned){OSSwapInt32(IOSurfaceGetPixelFormat(s))}, (int)IOSurfaceGetElementWidth(s), (int)IOSurfaceGetElementHeight(s), (int)IOSurfaceGetBytesPerElement(s));
    IOSurfaceRef same = IOSurfaceLookup(IOSurfaceGetID(s));
    printf(" by number %d", same && IOSurfaceGetID(same) == IOSurfaceGetID(s));
    mach_port_t port = IOSurfaceCreateMachPort(s);
    IOSurfaceRef sent = IOSurfaceLookupFromMachPort(port);
    printf(" by port %d %d\n", port != 0, sent && IOSurfaceGetID(sent) == IOSurfaceGetID(s));
    mach_port_deallocate(mach_task_self(), port);
    uint32_t seed = IOSurfaceGetSeed(s), seen = 0;
    IOSurfaceLock(s, 0, &seen);
    *(int *)IOSurfaceGetBaseAddress(s) = 42;
    IOSurfaceUnlock(s, 0, &seen);
    printf("seed moves %d shared %d", IOSurfaceGetSeed(s) != seed, *(int *)IOSurfaceGetBaseAddress(same) == 42);
    int before = IOSurfaceGetUseCount(s);
    IOSurfaceIncrementUseCount(s);
    printf(" use %d %d in use %d", before, IOSurfaceGetUseCount(s), IOSurfaceIsInUse(s));
    IOSurfaceDecrementUseCount(s);
    printf(" %d %d\n", IOSurfaceGetUseCount(s), IOSurfaceIsInUse(s));
    IOSurfaceSetValue(s, CFSTR("one"), CFSTR("1"));
    IOSurfaceSetValue(s, CFSTR("two"), CFSTR("2"));
    IOSurfaceSetValue(s, CFSTR("three"), CFSTR("3"));
    CFTypeRef value = IOSurfaceCopyValue(same, CFSTR("two"));
    CFDictionaryRef all = IOSurfaceCopyAllValues(s);
    printf("values %s %s %s", S(value), S(all ? CFDictionaryGetValue(all, CFSTR("one")) : NULL), S(all ? CFDictionaryGetValue(all, CFSTR("three")) : NULL));
    IOSurfaceRemoveValue(s, CFSTR("two"));
    printf(" removed %s", S(IOSurfaceCopyValue(s, CFSTR("two"))));
    IOSurfaceRemoveAllValues(s);
    printf(" all %s\n", S(IOSurfaceCopyValue(s, CFSTR("one"))));
    printf("limits: width %d align %d %d aligned %d\n", IOSurfaceGetPropertyMaximum(kIOSurfaceWidth) >= 4096, (int)IOSurfaceGetPropertyAlignment(kIOSurfaceWidth), IOSurfaceGetPropertyAlignment(kIOSurfaceBytesPerRow) >= 1, IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, 100) >= 100);
    CFDictionaryRef first = D(5, kIOSurfacePlaneWidth, N(64), kIOSurfacePlaneHeight, N(32), kIOSurfacePlaneBytesPerRow, N(64), kIOSurfacePlaneOffset, N(0), kIOSurfacePlaneBytesPerElement, N(1));
    CFDictionaryRef second = D(5, kIOSurfacePlaneWidth, N(32), kIOSurfacePlaneHeight, N(16), kIOSurfacePlaneBytesPerRow, N(64), kIOSurfacePlaneOffset, N(4096), kIOSurfacePlaneBytesPerElement, N(2));
    const void *planes[2] = {first, second};
    CFDictionaryRef planar = D(5, kIOSurfaceWidth, N(64), kIOSurfaceHeight, N(32), kIOSurfaceAllocSize, N(8192), kIOSurfacePixelFormat, N('420v'), kIOSurfacePlaneInfo, CFArrayCreate(NULL, planes, 2, &kCFTypeArrayCallBacks));
    s = IOSurfaceCreate(planar);
    printf("planar %d planes %d", s != NULL, s ? (int)IOSurfaceGetPlaneCount(s) : 0);
    for (size_t k = 0; s && k < 2; ++k)
        printf(" | %d %d row %d element %d %d %d", (int)IOSurfaceGetWidthOfPlane(s, k), (int)IOSurfaceGetHeightOfPlane(s, k), (int)IOSurfaceGetBytesPerRowOfPlane(s, k), (int)IOSurfaceGetElementWidthOfPlane(s, k), (int)IOSurfaceGetElementHeightOfPlane(s, k), (int)IOSurfaceGetBytesPerElementOfPlane(s, k));
    printf("\n");
}

static void open_gl(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, 0};
    CGLPixelFormatObj format = NULL;
    GLint count = 0;
    CGLContextObj context = NULL;
    if (CGLChoosePixelFormat(attributes, &format, &count) || !format) attributes[0] = kCGLPFAColorSize, attributes[1] = 24, attributes[2] = 0, CGLChoosePixelFormat(attributes, &format, &count);
    CGLCreateContext(format, NULL, &context);
    if (!context) {
        printf("gl: no context\n");
        return;
    }
    CGLSetCurrentContext(context);
    CVOpenGLTextureCacheRef cache = NULL;
    int r = CVOpenGLTextureCacheCreate(NULL, NULL, context, format, NULL, &cache);
    CVOpenGLTextureCacheRetain(cache);
    CVOpenGLTextureCacheRelease(cache);
    printf("texture cache %d type %d", r, cache && CFGetTypeID(cache) == CVOpenGLTextureCacheGetTypeID());
    CVPixelBufferRef b = NULL;
    CVPixelBufferCreate(NULL, 64, 32, k32BGRAPixelFormat, D(2, kCVPixelBufferOpenGLCompatibilityKey, kCFBooleanTrue, kCVPixelBufferIOSurfacePropertiesKey, D(0)), &b);
    CVOpenGLTextureRef t = NULL;
    r = CVOpenGLTextureCacheCreateTextureFromImage(NULL, cache, b, NULL, &t);
    CVOpenGLTextureRetain(t);
    CVOpenGLTextureRelease(t);
    printf(" texture %d type %d flipped %d\n", r, t && CFGetTypeID(t) == CVOpenGLTextureGetTypeID(), t ? CVOpenGLTextureIsFlipped(t) : -1);
    CVOpenGLBufferPoolRef pool = NULL;
    r = CVOpenGLBufferPoolCreate(NULL, D(1, kCVOpenGLBufferPoolMinimumBufferCountKey, N(1)), D(2, kCVOpenGLBufferWidth, N(64), kCVOpenGLBufferHeight, N(32)), &pool);
    CVOpenGLBufferPoolRetain(pool);
    CVOpenGLBufferPoolRelease(pool);
    printf("gl pool %d type %d count %s of %s", r, pool && CFGetTypeID(pool) == CVOpenGLBufferPoolGetTypeID(), S(pool ? CFDictionaryGetValue(CVOpenGLBufferPoolGetAttributes(pool), kCVOpenGLBufferPoolMinimumBufferCountKey) : NULL), S(pool ? CFDictionaryGetValue(CVOpenGLBufferPoolGetOpenGLBufferAttributes(pool), kCVOpenGLBufferWidth) : NULL));
    CVOpenGLBufferRef g = NULL;
    r = CVOpenGLBufferPoolCreateOpenGLBuffer(NULL, pool, &g);
    CVOpenGLBufferRetain(g);
    CVOpenGLBufferRelease(g);
    printf(" buffer %d type %d height %s", r, g && CFGetTypeID(g) == CVOpenGLBufferGetTypeID(), S(g ? CFDictionaryGetValue(CVOpenGLBufferGetAttributes(g), kCVOpenGLBufferHeight) : NULL));
    r = g ? CVOpenGLBufferAttach(g, context, 0, 0, 0) : -1;
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    unsigned char pixel[4] = {0};
    glReadPixels(5, 5, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    printf(" attach %d pixel %d %d %d\n", r, pixel[0], pixel[1], pixel[2]);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    buffers();
    formats();
    surfaces();
    open_gl();
    links();
    return 0;
}
