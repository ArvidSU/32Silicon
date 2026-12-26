// sdk: 10.6
// Images written to and read from files, data, providers and consumers, masks, thumbnails and incremental loading.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { W = 16, H = 12 };
static CGColorSpaceRef rgb;

static void type(const char *label, CFStringRef s)
{
    char buffer[200] = "NULL";
    if (s) CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8);
    printf("%s %s", label, buffer);
}

static void image(const char *label, CGImageRef i, int alpha)
{
    printf("%s:", label);
    if (!i) {
        printf(" NULL\n");
        return;
    }
    printf(" %dx%d bits %d per pixel %d alpha %d mask %d interpolate %d space %d", (int)CGImageGetWidth(i), (int)CGImageGetHeight(i), (int)CGImageGetBitsPerComponent(i), (int)CGImageGetBitsPerPixel(i),
           alpha ? (int)CGImageGetAlphaInfo(i) : -1, CGImageIsMask(i), CGImageGetShouldInterpolate(i), CGImageGetColorSpace(i) ? (int)CGColorSpaceGetModel(CGImageGetColorSpace(i)) : -1);
    unsigned char p[W * H * 4];
    memset(p, 0, sizeof(p));
    CGContextRef c = CGBitmapContextCreate(p, W, H, 8, W * 4, rgb, kCGImageAlphaPremultipliedLast);
    CGContextSetInterpolationQuality(c, kCGInterpolationNone);
    CGContextSetRGBFillColor(c, 0, 0, 1, 1);
    CGContextDrawImage(c, CGRectMake(0, 0, W, H), i);
    CGContextRelease(c);
    const int at[] = {0, W - 1, W * (H - 1), W * H - 1, W * 6 + 8};
    for (int k = 0; k < 5; ++k) printf(" %d,%d,%d,%d", p[4 * at[k]] > 127, p[4 * at[k] + 1] > 127, p[4 * at[k] + 2] > 127, p[4 * at[k] + 3] > 127);
    printf("\n");
}

static void has(const char *label, CFArrayRef all, const char *const *names)
{
    printf("%s", label);
    for (; *names; ++names) {
        CFStringRef s = CFStringCreateWithCString(NULL, *names, kCFStringEncodingUTF8);
        printf(" %s %d", *names, all && CFArrayContainsValue(all, CFRangeMake(0, CFArrayGetCount(all)), s));
        CFRelease(s);
    }
    printf("\n");
}

static void show(const void *key, const void *value, void *context)
{
    char k[100], v[100] = "?";
    CFStringGetCString(key, k, sizeof(k), kCFStringEncodingUTF8);
    CFStringRef s = CFCopyDescription(value);
    if (CFGetTypeID(value) == CFNumberGetTypeID()) {
        double d;
        CFNumberGetValue(value, kCFNumberDoubleType, &d);
        snprintf(v, sizeof(v), "%.3g", d);
    } else if (CFGetTypeID(value) == CFStringGetTypeID()) CFStringGetCString(value, v, sizeof(v), kCFStringEncodingUTF8);
    else if (CFGetTypeID(value) == CFBooleanGetTypeID()) strcpy(v, CFBooleanGetValue(value) ? "true" : "false");
    else if (CFGetTypeID(value) == CFDictionaryGetTypeID()) strcpy(v, "dictionary");
    CFRelease(s);
    printf(" %s=%s", k, v);
}

static void properties(const char *label, CFDictionaryRef d)
{
    printf("%s", label);
    if (!d) printf(" NULL");
    static const CFStringRef *keys[] = {&kCGImagePropertyPixelWidth, &kCGImagePropertyPixelHeight, &kCGImagePropertyDepth, &kCGImagePropertyColorModel, &kCGImagePropertyDPIWidth, &kCGImagePropertyOrientation,
                                        &kCGImagePropertyIsFloat, &kCGImagePropertyIsIndexed, &kCGImagePropertyFileSize, &kCGImagePropertyPNGDictionary, &kCGImagePropertyGIFDictionary, &kCGImagePropertyJFIFDictionary};
    for (int k = 0; d && k < 12; ++k) {
        const void *v = CFDictionaryGetValue(d, *keys[k]);
        if (v) show(*keys[k], v, NULL);
    }
    printf("\n");
}

static size_t put(void *info, const void *bytes, size_t n)
{
    CFDataAppendBytes(info, bytes, n);
    return n;
}
static int finished;
static void done(void *info) { ++finished; }

int main(void)
{
    char folder[] = "/tmp/cg_image_files.XXXXXX", path[200];
    mkdtemp(folder);
    rgb = CGColorSpaceCreateDeviceRGB();
    unsigned char *p = calloc(W * H, 4);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            unsigned char *q = p + 4 * (y * W + x);
            q[0] = x < W / 2 ? 255 : 0;
            q[1] = y < H / 2 ? 255 : 0;
            q[2] = 0;
            q[3] = 255;
        }
    CGContextRef c = CGBitmapContextCreate(p, W, H, 8, W * 4, rgb, kCGImageAlphaPremultipliedLast);
    CGImageRef source = CGBitmapContextCreateImage(c);
    CGContextRelease(c);
    image("source", source, 1);
    CGImageRef copy = CGImageCreateCopy(source);
    image("copy", copy, 1);
    printf("types %d %d\n", CFGetTypeID(copy) == CGImageGetTypeID(), CGImageRetain(copy) == copy);
    CGImageRelease(copy);
    CGImageRelease(copy);

    static const char *const usual[] = {"public.jpeg", "public.png", "public.tiff", "com.compuserve.gif", "com.microsoft.bmp", "public.jpeg-2000", "com.adobe.pdf", "com.truevision.tga-image", "com.adobe.photoshop-image", "com.apple.icns", "com.apple.pict", "com.microsoft.ico", "com.sgi.sgi-image", "com.ilm.openexr-image", "public.text", NULL};
    CFArrayRef types = CGImageSourceCopyTypeIdentifiers();
    has("readable", types, usual);
    CFRelease(types);
    types = CGImageDestinationCopyTypeIdentifiers();
    has("writable", types, usual);
    CFRelease(types);

    static const char *const formats[] = {"public.png", "public.jpeg", "public.tiff", "com.compuserve.gif", "com.microsoft.bmp"};
    for (int f = 0; f < 5; ++f) {
        CFStringRef uti = CFStringCreateWithCString(NULL, formats[f], kCFStringEncodingUTF8);
        snprintf(path, sizeof(path), "%s/%d", folder, f);
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (UInt8 *)path, strlen(path), false);
        CGImageDestinationRef d = CGImageDestinationCreateWithURL(url, uti, 1, NULL);
        const void *keys[] = {kCGImageDestinationLossyCompressionQuality, kCGImagePropertyDPIWidth, kCGImagePropertyDPIHeight}, *values[3];
        double one = 1, dpi = 144;
        values[0] = CFNumberCreate(NULL, kCFNumberDoubleType, &one);
        values[1] = values[2] = CFNumberCreate(NULL, kCFNumberDoubleType, &dpi);
        CFDictionaryRef options = CFDictionaryCreate(NULL, keys, values, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CGImageDestinationSetProperties(d, options);
        CGImageDestinationAddImage(d, source, options);
        printf("%s: type %d finalize %d\n", formats[f], CFGetTypeID(d) == CGImageDestinationGetTypeID(), CGImageDestinationFinalize(d));
        CFRelease(d);
        CGImageSourceRef s = CGImageSourceCreateWithURL(url, NULL);
        type(" read type", CGImageSourceGetType(s));
        printf(" %d count %d status %d at 0 %d at 1 %d\n", CFGetTypeID(s) == CGImageSourceGetTypeID(), (int)CGImageSourceGetCount(s), CGImageSourceGetStatus(s), CGImageSourceGetStatusAtIndex(s, 0), CGImageSourceGetStatusAtIndex(s, 1));
        CFDictionaryRef found = CGImageSourceCopyPropertiesAtIndex(s, 0, NULL);
        properties(" properties", found);
        if (found) CFRelease(found);
        found = CGImageSourceCopyProperties(s, NULL);
        printf(" container size known %d\n", found && CFDictionaryContainsKey(found, kCGImagePropertyFileSize));
        if (found) CFRelease(found);
        CGImageRef i = CGImageSourceCreateImageAtIndex(s, 0, NULL);
        image(" image", i, f != 4);
        CGImageRelease(i);
        printf(" image 1 %d\n", CGImageSourceCreateImageAtIndex(s, 1, NULL) != NULL);
        int side = 8;
        CFNumberRef size = CFNumberCreate(NULL, kCFNumberIntType, &side);
        const void *names[] = {kCGImageSourceCreateThumbnailFromImageAlways, kCGImageSourceThumbnailMaxPixelSize}, *asked[] = {kCFBooleanTrue, size};
        CFDictionaryRef wanted = CFDictionaryCreate(NULL, names, asked, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        i = CGImageSourceCreateThumbnailAtIndex(s, 0, wanted);
        printf(" thumbnail %dx%d", i ? (int)CGImageGetWidth(i) : -1, i ? (int)CGImageGetHeight(i) : -1);
        printf("\n");
        CGImageRelease(i);
        CFRelease(s);

        CGDataProviderRef file = CGDataProviderCreateWithFilename(path);
        printf(" provider type %d retained %d", CFGetTypeID(file) == CGDataProviderGetTypeID(), CGDataProviderRetain(file) == file);
        CGDataProviderRelease(file);
        s = CGImageSourceCreateWithDataProvider(file, NULL);
        printf(" source from it %d", s ? (int)CGImageSourceGetCount(s) : -1);
        if (s) CFRelease(s);
        i = CGImageCreateWithPNGDataProvider(file, NULL, true, kCGRenderingIntentDefault);
        printf(" as png %d", i != NULL);
        CGImageRelease(i);
        CGDataProviderRelease(file);
        file = CGDataProviderCreateWithFilename(path);
        i = CGImageCreateWithJPEGDataProvider(file, NULL, true, kCGRenderingIntentDefault);
        printf(" as jpeg %d\n", i != NULL);
        CGImageRelease(i);
        CGDataProviderRelease(file);
        unlink(path);
        CFRelease(url);
        CFRelease(options);
        CFRelease(wanted);
    }
    printf("a missing file %d", CGDataProviderCreateWithFilename("/tmp/no such file at all") != NULL);
    CFURLRef missing = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp/no such file at all"), kCFURLPOSIXPathStyle, false);
    CGImageSourceRef none = CGImageSourceCreateWithURL(missing, NULL);
    printf(" source %d count %d\n", none != NULL, none ? (int)CGImageSourceGetCount(none) : -1);

    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    static const CGDataConsumerCallbacks callbacks = {put, done};
    CGDataConsumerRef consumer = CGDataConsumerCreate(out, &callbacks);
    printf("consumer type %d retained %d\n", CFGetTypeID(consumer) == CGDataConsumerGetTypeID(), CGDataConsumerRetain(consumer) == consumer);
    CGDataConsumerRelease(consumer);
    CGImageDestinationRef d = CGImageDestinationCreateWithDataConsumer(consumer, CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(d, source, NULL);
    printf("into a consumer %d some bytes %d", CGImageDestinationFinalize(d), CFDataGetLength(out) > 50);
    CFRelease(d);
    CGDataConsumerRelease(consumer);
    printf(" finished %d\n", finished);
    CGImageSourceRef whole = CGImageSourceCreateWithData(out, NULL);
    CFMutableDataRef again = CFDataCreateMutable(NULL, 0);
    d = CGImageDestinationCreateWithData(again, CFSTR("public.tiff"), 1, NULL);
    CGImageDestinationAddImageFromSource(d, whole, 0, NULL);
    printf("from a source %d", CGImageDestinationFinalize(d));
    CFRelease(d);
    CGImageSourceRef tiff = CGImageSourceCreateWithData(again, NULL);
    type(" now", CGImageSourceGetType(tiff));
    printf("\n");
    snprintf(path, sizeof(path), "%s/consumer", folder);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (UInt8 *)path, strlen(path), false);
    consumer = CGDataConsumerCreateWithURL(url);
    d = CGImageDestinationCreateWithDataConsumer(consumer, CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(d, source, NULL);
    printf("into a file %d", CGImageDestinationFinalize(d));
    CFRelease(d);
    CGDataConsumerRelease(consumer);
    printf(" there %d\n", access(path, R_OK) == 0);
    unlink(path);

    CGImageSourceRef slowly = CGImageSourceCreateIncremental(NULL);
    printf("incremental status %d count %d", CGImageSourceGetStatus(slowly), (int)CGImageSourceGetCount(slowly));
    CFDataRef part = CFDataCreate(NULL, CFDataGetBytePtr(out), 40);
    CGImageSourceUpdateData(slowly, part, false);
    printf(" part %d count %d", CGImageSourceGetStatus(slowly), (int)CGImageSourceGetCount(slowly));
    CGImageSourceUpdateData(slowly, out, true);
    printf(" all %d count %d\n", CGImageSourceGetStatus(slowly), (int)CGImageSourceGetCount(slowly));

    unsigned char gray[W * H];
    for (int k = 0; k < W * H; ++k) gray[k] = k % W < W / 4 ? 0 : 255;
    CGDataProviderRef bytes = CGDataProviderCreateWithData(NULL, gray, sizeof(gray), NULL);
    CGColorSpaceRef one = CGColorSpaceCreateDeviceGray();
    CGImageRef matte = CGImageCreate(W, H, 8, 8, W, one, kCGImageAlphaNone, bytes, NULL, false, kCGRenderingIntentDefault);
    CGImageRef stencil = CGImageMaskCreate(W, H, 8, 8, W, bytes, NULL, false);
    image("a gray image", matte, 1);
    image("a mask", stencil, 1);
    image("masked by an image", CGImageCreateWithMask(source, matte), 1);
    image("masked by a mask", CGImageCreateWithMask(source, stencil), 1);
    CGFloat range[] = {200, 255, 200, 255, 0, 10};
    CGImageRef plain = CGImageCreate(W, H, 8, 32, W * 4, rgb, kCGImageAlphaNoneSkipLast, CGDataProviderCreateWithData(NULL, p, W * H * 4, NULL), NULL, false, kCGRenderingIntentDefault);
    image("masking colours", CGImageCreateWithMaskingColors(plain, range), 1);
    image("masking colours with alpha", CGImageCreateWithMaskingColors(source, range), 1);
    image("another space", CGImageCreateCopyWithColorSpace(plain, CGColorSpaceCreateWithName(kCGColorSpaceSRGB)), 1);
    image("a space of the wrong size", CGImageCreateCopyWithColorSpace(plain, one), 1);
    image("a piece", CGImageCreateWithImageInRect(source, CGRectMake(4, 3, 8, 6)), 1);
    image("a piece outside", CGImageCreateWithImageInRect(source, CGRectMake(40, 3, 8, 6)), 1);
    image("a piece over the edge", CGImageCreateWithImageInRect(source, CGRectMake(10.4, 8.4, 20, 20)), 1);
    rmdir(folder);
    return 0;
}
