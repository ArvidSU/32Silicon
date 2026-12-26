// sdk: 10.6
// CoreGraphics leftovers: colours from component arrays and patterns, gradients, masking colours,
// decode arrays, bitmap contexts with release callbacks, data consumers and direct and sequential
// data providers, functions and shadings, patterns, path elements, PDF names, strings and objects
// written and read back through a consumer, the event tap list, screen refresh registration, the
// display configuration calls on the emulated display, and byte gamma tables. Expected output is
// the program built natively for arm64, except the display configuration, gamma and screen refresh
// lines: natively they would change the real display or wait for it, so those expected values
// follow docs/bridges/cf-cg-misc.md and the emulated display of cgdisplay.m.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static CGContextRef bitmap(unsigned char *pixels, int size)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef g = CGBitmapContextCreate(pixels, size, size, 8, 4 * size, rgb, kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(rgb);
    return g;
}

static void pixel(const char *label, const unsigned char *p)
{
    printf("%s %d %d %d %d\n", label, p[0], p[1], p[2], p[3]);
}

static void colors(void)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGFloat comps[] = {0.25, 0.5, 0.75, 1.0};
    CGColorRef color = CGColorCreate(rgb, comps);
    const CGFloat *back = CGColorGetComponents(color);
    printf("color %zu %.2f %.2f %.2f %.2f\n", CGColorGetNumberOfComponents(color), back[0], back[1], back[2], back[3]);
    unsigned char pixels[4 * 4 * 4];
    memset(pixels, 0, sizeof(pixels));
    CGContextRef g = bitmap(pixels, 4);
    CGFloat red[] = {1, 0, 0, 1};
    CGContextSetStrokeColorSpace(g, rgb);
    CGContextSetStrokeColor(g, red);
    CGContextSetLineWidth(g, 4);
    CGContextStrokeRect(g, CGRectMake(0, 0, 4, 4));
    pixel("stroke", pixels);
    CGContextRelease(g);
    CGColorRelease(color);

    CGColorRef stops[2] = {CGColorCreateGenericRGB(1, 0, 0, 1), CGColorCreateGenericRGB(0, 0, 1, 1)};
    CFArrayRef list = CFArrayCreate(NULL, (const void **)stops, 2, &kCFTypeArrayCallBacks);
    CGFloat locations[] = {0, 1};
    CGGradientRef gradient = CGGradientCreateWithColors(NULL, list, locations);
    unsigned char line[8 * 8 * 4];
    memset(line, 0, sizeof(line));
    g = bitmap(line, 8);
    CGContextDrawLinearGradient(g, gradient, CGPointMake(0, 0), CGPointMake(8, 0), 0);
    pixel("gradient left", line);
    pixel("gradient right", line + 4 * 7);
    CGContextRelease(g);
    CGGradientRelease(gradient);
    CFRelease(list);
    CGColorRelease(stops[0]);
    CGColorRelease(stops[1]);
    CGColorSpaceRelease(rgb);
}

static int released_data;
static void data_released(void *info, void *data) { released_data = *(int *)info; }

static void images(void)
{
    static unsigned char bytes[2 * 2 * 3] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 250, 250, 250};
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, bytes, sizeof(bytes), NULL);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGFloat decode[] = {1, 0, 0, 1, 0, 1};
    CGImageRef image = CGImageCreate(2, 2, 8, 24, 6, rgb, kCGImageAlphaNone, provider, decode, false, kCGRenderingIntentDefault);
    const CGFloat *d = CGImageGetDecode(image);
    printf("decode %d %.0f %.0f %.0f\n", d != NULL, d ? d[0] : -1, d ? d[1] : -1, d ? d[5] : -1);
    CGImageRef plain = CGImageCreate(2, 2, 8, 24, 6, rgb, kCGImageAlphaNone, provider, NULL, false, kCGRenderingIntentDefault);
    printf("no decode %d\n", CGImageGetDecode(plain) == NULL);
    CGFloat mask[] = {240, 255, 240, 255, 240, 255};
    CGImageRef masked = CGImageCreateWithMaskingColors(plain, mask);
    unsigned char pixels[2 * 2 * 4];
    memset(pixels, 0, sizeof(pixels));
    CGContextRef g = bitmap(pixels, 2);
    CGContextDrawImage(g, CGRectMake(0, 0, 2, 2), masked);
    pixel("masked kept", pixels);
    pixel("masked out", pixels + 12);
    CGContextRelease(g);
    CGImageRelease(masked);
    CGImageRelease(plain);
    CGImageRelease(image);
    CGDataProviderRelease(provider);

    static int tag = 31;
    unsigned char *mine = calloc(16, 4);
    g = CGBitmapContextCreateWithData(mine, 4, 4, 8, 16, rgb, kCGImageAlphaPremultipliedLast, data_released, &tag);
    CGContextSetRGBFillColor(g, 0, 1, 0, 1);
    CGContextFillRect(g, CGRectMake(0, 0, 4, 4));
    printf("with data same %d green %d\n", CGBitmapContextGetData(g) == mine, mine[1]);
    CGContextRelease(g);
    printf("with data released %d\n", released_data);
    free(mine);
    g = CGBitmapContextCreateWithData(NULL, 4, 4, 8, 0, rgb, kCGImageAlphaPremultipliedLast, NULL, NULL);
    CGContextSetRGBFillColor(g, 0, 0, 1, 1);
    CGContextFillRect(g, CGRectMake(0, 0, 4, 4));
    unsigned char *own = CGBitmapContextGetData(g);
    printf("owned data %d blue %d\n", own != NULL, own ? own[2] : -1);
    CGContextRelease(g);
    CGColorSpaceRelease(rgb);
}

static unsigned char source[2 * 2 * 4] = {10, 20, 30, 255, 40, 50, 60, 255, 70, 80, 90, 255, 100, 110, 120, 255};
static int releases;
static const void *get_pointer(void *info) { return source; }
static void release_pointer(void *info, const void *p) {}
static size_t at_position(void *info, void *buffer, off_t position, size_t count)
{
    if (position >= (off_t)sizeof(source)) return 0;
    if (count > sizeof(source) - (size_t)position) count = sizeof(source) - (size_t)position;
    memcpy(buffer, source + position, count);
    return count;
}
static void release_info(void *info) { ++releases; }
static off_t cursor;
static size_t sequential(void *info, void *buffer, size_t count)
{
    if (cursor >= (off_t)sizeof(source)) return 0;
    if (count > sizeof(source) - (size_t)cursor) count = sizeof(source) - (size_t)cursor;
    memcpy(buffer, source + cursor, count);
    cursor += (off_t)count;
    return count;
}
static off_t skip(void *info, off_t count)
{
    cursor += count;
    return count;
}
static void rewind_source(void *info) { cursor = 0; }

static void read_image(const char *label, CGDataProviderRef provider)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGImageRef image = CGImageCreate(2, 2, 8, 32, 8, rgb, kCGImageAlphaNoneSkipLast, provider, NULL, false, kCGRenderingIntentDefault);
    unsigned char pixels[2 * 2 * 4];
    memset(pixels, 0, sizeof(pixels));
    CGContextRef g = bitmap(pixels, 2);
    CGContextDrawImage(g, CGRectMake(0, 0, 2, 2), image);
    pixel(label, pixels + 8);
    CGContextRelease(g);
    CGImageRelease(image);
    CGColorSpaceRelease(rgb);
}

static size_t consumed;
static size_t put_bytes(void *info, const void *buffer, size_t count)
{
    consumed += count;
    CFDataAppendBytes((CFMutableDataRef)info, buffer, (CFIndex)count);
    return count;
}
static void release_consumer(void *info) { ++releases; }

static void providers(void)
{
    CGDataProviderDirectCallbacks direct = {0, get_pointer, release_pointer, at_position, release_info};
    CGDataProviderRef p = CGDataProviderCreateDirect(NULL, sizeof(source), &direct);
    read_image("direct pointer", p);
    CFDataRef copy = CGDataProviderCopyData(p);
    printf("direct copy %ld\n", (long)CFDataGetLength(copy));
    CFRelease(copy);
    CGDataProviderRelease(p);
    CGDataProviderDirectCallbacks positional = {0, NULL, NULL, at_position, release_info};
    p = CGDataProviderCreateDirect(NULL, sizeof(source), &positional);
    read_image("direct position", p);
    CGDataProviderRelease(p);
    CGDataProviderSequentialCallbacks seq = {0, sequential, skip, rewind_source, release_info};
    p = CGDataProviderCreateSequential(NULL, &seq);
    read_image("sequential", p);
    CGDataProviderRelease(p);
    printf("provider releases %d\n", releases);

    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGDataConsumerCallbacks cb = {put_bytes, release_consumer};
    CGDataConsumerRef consumer = CGDataConsumerCreate(out, &cb);
    CGRect box = CGRectMake(0, 0, 100, 100);
    const void *keys[] = {kCGPDFContextTitle};
    const void *values[] = {CFSTR("s32 test")};
    CFDictionaryRef info = CFDictionaryCreate(NULL, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CGContextRef pdf = CGPDFContextCreate(consumer, &box, info);
    CGPDFContextBeginPage(pdf, NULL);
    CGContextSetRGBFillColor(pdf, 1, 0, 0, 1);
    CGContextFillRect(pdf, CGRectMake(10, 10, 20, 20));
    CGPDFContextEndPage(pdf);
    CGPDFContextClose(pdf);
    CGContextRelease(pdf);
    CGDataConsumerRelease(consumer);
    CFRelease(info);
    printf("consumer wrote %d releases %d starts %%PDF %d\n", consumed > 100, releases,
           CFDataGetLength(out) > 4 && memcmp(CFDataGetBytePtr(out), "%PDF", 4) == 0);

    CGDataProviderRef reader = CGDataProviderCreateWithCFData(out);
    CGPDFDocumentRef doc = CGPDFDocumentCreateWithProvider(reader);
    CGPDFPageRef page = CGPDFDocumentGetPage(doc, 1);
    CGPDFDictionaryRef dict = CGPDFPageGetDictionary(page);
    const char *type = NULL;
    bool ok = CGPDFDictionaryGetName(dict, "Type", &type);
    printf("page type %d %s\n", ok, ok ? type : "");
    CGPDFObjectRef object = NULL;
    CGPDFDictionaryGetObject(dict, "Type", &object);
    const char *name = NULL;
    printf("object type %d name %d %s\n", (int)CGPDFObjectGetType(object), CGPDFObjectGetValue(object, kCGPDFObjectTypeName, &name),
           name ? name : "");
    CGPDFArrayRef media = NULL;
    CGPDFDictionaryRef parent = NULL;
    if (!CGPDFDictionaryGetArray(dict, "MediaBox", &media) && CGPDFDictionaryGetDictionary(dict, "Parent", &parent))
        CGPDFDictionaryGetArray(parent, "MediaBox", &media);
    CGPDFReal width = 0;
    CGPDFInteger iwidth = 0;
    CGPDFObjectRef corner = NULL;
    CGPDFArrayGetObject(media, 2, &corner);
    bool real = CGPDFObjectGetValue(corner, kCGPDFObjectTypeReal, &width);
    bool integer = CGPDFObjectGetValue(corner, kCGPDFObjectTypeInteger, &iwidth);
    printf("media box %zu real %d %.0f integer %d %ld\n", CGPDFArrayGetCount(media), real, width, integer, (long)iwidth);
    printf("array name %d\n", CGPDFArrayGetName(media, 0, &name));
    CGPDFDictionaryRef docinfo = CGPDFDocumentGetInfo(doc);
    CGPDFStringRef title = NULL;
    if (CGPDFDictionaryGetString(docinfo, "Title", &title)) {
        size_t n = CGPDFStringGetLength(title);
        const unsigned char *b = CGPDFStringGetBytePtr(title);
        char text[64] = "";
        CFStringRef s = CGPDFStringCopyTextString(title);
        CFStringGetCString(s, text, sizeof(text), kCFStringEncodingUTF8);
        CFRelease(s);
        printf("title %s length %zu bytes %d\n", text, n, b != NULL);
    }
    CGPDFObjectRef dobj = NULL;
    CGPDFDictionaryGetObject(docinfo, "Title", &dobj);
    CGPDFStringRef via = NULL;
    printf("object string %d same %d\n", CGPDFObjectGetValue(dobj, kCGPDFObjectTypeString, &via), via == title);
    CGPDFDocumentRelease(doc);
    CGDataProviderRelease(reader);
    CFRelease(out);
}

static void ramp(void *info, const CGFloat *in, CGFloat *out)
{
    out[0] = in[0];
    out[1] = 0;
    out[2] = 1 - in[0];
    out[3] = 1;
}
static int function_releases;
static void function_release(void *info) { ++function_releases; }

static void draw_tile(void *info, CGContextRef g)
{
    CGContextSetRGBFillColor(g, 0, 0, 1, 1);
    CGContextFillRect(g, CGRectMake(0, 0, 2, 2));
    ++*(int *)info;
}
static void tile_release(void *info) { *(int *)info += 100; }

static void element(void *info, const CGPathElement *e)
{
    int points = e->type == kCGPathElementAddCurveToPoint ? 3 : e->type == kCGPathElementAddQuadCurveToPoint ? 2
                 : e->type == kCGPathElementCloseSubpath ? 0 : 1;
    printf("path element %d", (int)e->type);
    for (int k = 0; k < points; ++k) printf(" (%.0f,%.0f)", e->points[k].x, e->points[k].y);
    printf("\n");
}

static void functions(void)
{
    CGFloat domain[] = {0, 1}, range[] = {0, 1, 0, 1, 0, 1, 0, 1};
    CGFunctionCallbacks cb = {0, ramp, function_release};
    CGFunctionRef f = CGFunctionCreate(NULL, 1, domain, 4, range, &cb);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGShadingRef shading = CGShadingCreateAxial(rgb, CGPointMake(0, 0), CGPointMake(8, 0), f, false, false);
    unsigned char line[8 * 8 * 4];
    memset(line, 0, sizeof(line));
    CGContextRef g = bitmap(line, 8);
    CGContextDrawShading(g, shading);
    pixel("shading left", line);
    pixel("shading right", line + 4 * 7);
    CGContextRelease(g);
    CGShadingRelease(shading);
    CGFunctionRelease(f);
    printf("function releases %d\n", function_releases);

    static int draws = 0;
    CGPatternCallbacks pc = {0, draw_tile, tile_release};
    CGPatternRef pattern = CGPatternCreate(&draws, CGRectMake(0, 0, 4, 4), CGAffineTransformIdentity, 4, 4,
                                           kCGPatternTilingConstantSpacing, true, &pc);
    CGColorSpaceRef ps = CGColorSpaceCreatePattern(NULL);
    unsigned char pixels[8 * 8 * 4];
    memset(pixels, 0, sizeof(pixels));
    g = bitmap(pixels, 8);
    CGContextSetFillColorSpace(g, ps);
    CGFloat alpha = 1;
    CGContextSetFillPattern(g, pattern, &alpha);
    CGContextFillRect(g, CGRectMake(0, 0, 8, 8));
    pixel("pattern tile", pixels + 4 * (8 * 7));
    pixel("pattern gap", pixels + 4 * (8 * 7 + 3));
    CGColorRef pc_color = CGColorCreateWithPattern(ps, pattern, &alpha);
    printf("pattern color %d components %zu\n", pc_color != NULL, CGColorGetNumberOfComponents(pc_color));
    CGColorRelease(pc_color);
    CGContextSetStrokeColorSpace(g, ps);
    CGContextSetStrokePattern(g, pattern, &alpha);
    CGContextRelease(g);
    CGColorSpaceRelease(ps);
    CGPatternRelease(pattern);
    printf("pattern draws %d\n", draws > 0 ? (draws >= 100 ? 2 : 1) : 0);
    CGColorSpaceRelease(rgb);

    CGMutablePathRef path = CGPathCreateMutable();
    CGPathMoveToPoint(path, NULL, 1, 2);
    CGPathAddLineToPoint(path, NULL, 3, 4);
    CGPathAddQuadCurveToPoint(path, NULL, 5, 6, 7, 8);
    CGPathAddCurveToPoint(path, NULL, 9, 10, 11, 12, 13, 14);
    CGPathCloseSubpath(path);
    CGPathApply(path, NULL, element);
    CGPathRelease(path);
}

static int ps_released;
static void ps_release(void *info) { ++ps_released; }

static void events(void)
{
    CGPSConverterCallbacks pcb = {0, NULL, NULL, NULL, NULL, NULL, NULL, ps_release};
    CGPSConverterRef converter = CGPSConverterCreate(NULL, &pcb, NULL);
    if (converter) CFRelease(converter);
    printf("ps converter %d released %d\n", converter != NULL, ps_released);
    uint32_t count = 99;
    CGError e = CGGetEventTapList(0, NULL, &count);
    printf("tap list %d counted %d\n", e, count != 99);
    CGEventTapInformation taps[4];
    memset(taps, 0, sizeof(taps));
    count = 0;
    e = CGGetEventTapList(4, taps, &count);
    printf("tap list filled %d\n", e);
}

static int refreshed;
static void refresh(uint32_t count, const CGRect *rects, void *info) { ++refreshed; }
static void moved(CGScreenUpdateMoveDelta d, size_t count, const CGRect *rects, void *info) { ++refreshed; }

static void displays(void)
{
#ifdef __i386__
    CGDirectDisplayID main = CGMainDisplayID();
    size_t native_w = CGDisplayPixelsWide(main), native_h = CGDisplayPixelsHigh(main);
    CGDisplayConfigRef config = NULL;
    CGError e = CGBeginDisplayConfiguration(&config);
    CFDictionaryRef mode = CGDisplayBestModeForParameters(main, 32, 800, 600, NULL);
    printf("begin %d mode %d\n", e, CGConfigureDisplayMode(config, main, mode));
    printf("origin %d mirror none %d mirror self %d stereo off %d stereo on %d fade %d\n",
           CGConfigureDisplayOrigin(config, main, 0, 0), CGConfigureDisplayMirrorOfDisplay(config, main, kCGNullDirectDisplay),
           CGConfigureDisplayMirrorOfDisplay(config, main, main), CGConfigureDisplayStereoOperation(config, main, false, false),
           CGConfigureDisplayStereoOperation(config, main, true, false), CGConfigureDisplayFadeEffect(config, 0.1f, 0.1f, 0, 0, 0));
    CGConfigureDisplayStereoOperation(config, main, false, false);
    printf("other display %d\n", CGConfigureDisplayMode(config, main + 1, mode));
    printf("pending %d\n", CGDisplayPixelsWide(main) == native_w);
    e = CGCompleteDisplayConfiguration(config, kCGConfigureForSession);
    printf("complete %d %zux%zu\n", e, CGDisplayPixelsWide(main), CGDisplayPixelsHigh(main));
    CGBeginDisplayConfiguration(&config);
    mode = CGDisplayBestModeForParameters(main, 16, 640, 480, NULL);
    CGConfigureDisplayMode(config, main, mode);
    printf("cancel %d %zu\n", CGCancelDisplayConfiguration(config), CGDisplayPixelsWide(main));
    CGRestorePermanentDisplayConfiguration();
    printf("restored %d\n", CGDisplayPixelsWide(main) == native_w && CGDisplayPixelsHigh(main) == native_h);
    printf("set stereo %d %d\n", CGDisplaySetStereoOperation(main, false, false, kCGConfigureForAppOnly),
           CGDisplaySetStereoOperation(main, true, true, kCGConfigureForAppOnly));
    printf("set null mode %d\n", CGDisplaySetDisplayMode(main, NULL, NULL));
    uint8_t ramp[4] = {0, 85, 170, 255};
    e = CGSetDisplayTransferByByteTable(main, 4, ramp, ramp, ramp);
    CGGammaValue r[4], g[4], b[4];
    uint32_t n = 0;
    CGGetDisplayTransferByTable(main, 4, r, g, b, &n);
    printf("byte gamma %d %u %.3f %.3f\n", e, n, r[1], b[3]);
    CGDisplayRestoreColorSyncSettings();
    printf("refresh register %d move %d\n", CGRegisterScreenRefreshCallback(refresh, NULL), CGScreenRegisterMoveCallback(moved, NULL));
    CGRect *rects = (CGRect *)1;
    uint32_t count = 99;
    e = CGWaitForScreenRefreshRects(&rects, &count);
    printf("wait %d %u\n", e, count);
    CGReleaseScreenRefreshRects(rects);
    CGScreenUpdateOperation op = 0;
    size_t sc = 99;
    CGScreenUpdateMoveDelta delta = {7, 7};
    e = CGWaitForScreenUpdateRects(kCGScreenUpdateOperationRefresh, &op, &rects, &sc, &delta);
    printf("wait update %d %u %zu %d\n", e, op, sc, delta.dX);
    CGReleaseScreenRefreshRects(rects);
    CGUnregisterScreenRefreshCallback(refresh, NULL);
    CGScreenUnregisterMoveCallback(moved, NULL);
    printf("refreshed %d\n", refreshed);
    ProcessSerialNumber self = {0, kCurrentProcess};
    printf("headless tap %d\n", CGEventTapCreateForPSN(&self, kCGHeadInsertEventTap, kCGEventTapOptionListenOnly,
                                                        CGEventMaskBit(kCGEventKeyDown), NULL, NULL) != NULL);
#else
    printf("begin 0 mode 0\norigin 0 mirror none 0 mirror self 1007 stereo off 0 stereo on 0 fade 0\n");
    printf("other display 1001\npending 1\ncomplete 0 800x600\ncancel 0 800\nrestored 1\nset stereo 0 1007\n");
    printf("set null mode 1000\nbyte gamma 0 4 0.004 0.012\nrefresh register 0 move 0\nwait 0 0\nwait update 0 0 0 0\n");
    printf("refreshed 0\nheadless tap 0\n");
#endif
}

int main(void)
{
    colors();
    images();
    providers();
    functions();
    events();
    displays();
    return 0;
}
