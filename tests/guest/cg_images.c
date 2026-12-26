// sdk: 10.6
// Images, image files, colour spaces and gradients.
#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static CGImageRef picture(void)
{
    static unsigned char rgba[6 * 4 * 4];
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 6; ++x) {
            unsigned char *p = rgba + (y * 6 + x) * 4;
            p[0] = (unsigned char)(x * 51);
            p[1] = (unsigned char)(y * 85);
            p[2] = 255;
            p[3] = 255;
        }
    }
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, rgba, sizeof(rgba), NULL);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGImageRef image = CGImageCreate(6, 4, 8, 32, 24, rgb, kCGImageAlphaNoneSkipLast, provider, NULL, true, kCGRenderingIntentPerceptual);
    CGColorSpaceRelease(rgb);
    CGDataProviderRelease(provider);
    return image;
}

static void describe(const char *label, CGImageRef image)
{
    if (!image) {
        printf("%s none\n", label);
        return;
    }
    CGColorSpaceRef space = CGImageGetColorSpace(image);
    printf("%s %dx%d bits %d of %d row %d info %x alpha %d model %d mask %d interpolate %d\n", label, (int)CGImageGetWidth(image),
           (int)CGImageGetHeight(image), (int)CGImageGetBitsPerComponent(image), (int)CGImageGetBitsPerPixel(image), (int)CGImageGetBytesPerRow(image),
           (unsigned)CGImageGetBitmapInfo(image), (int)CGImageGetAlphaInfo(image), space ? (int)CGColorSpaceGetModel(space) : -9, CGImageIsMask(image),
           CGImageGetShouldInterpolate(image));
}

static void bytes(const char *label, CGImageRef image, int skip)
{
    CFDataRef data = CGDataProviderCopyData(CGImageGetDataProvider(image));
    printf("%s", label);
    if (data) {
        const unsigned char *p = CFDataGetBytePtr(data);
        printf(" %d bytes", (int)CFDataGetLength(data));
        for (int k = 0; k < 4; ++k) printf(" %d", p[skip + k]);
        CFRelease(data);
    }
    printf("\n");
}

static void images(void)
{
    CGImageRef image = picture();
    describe("image", image);
    bytes("data", image, 28);
    CGImageRef same = CGImageRetain(image);
    printf("retained %d type %d intent %d\n", same == image, CFGetTypeID(image) == CGImageGetTypeID(), (int)CGImageGetRenderingIntent(image));
    CGImageRelease(same);
    CGImageRef part = CGImageCreateWithImageInRect(image, CGRectMake(1, 1, 3, 2));
    describe("part", part);
    CGImageRelease(part);
    part = CGImageCreateWithImageInRect(image, CGRectMake(4, 2, 10, 10));
    printf("part over the edge %dx%d\n", (int)CGImageGetWidth(part), (int)CGImageGetHeight(part));
    CGImageRelease(part);
    part = CGImageCreateWithImageInRect(image, CGRectMake(20, 20, 3, 2));
    describe("part outside", part);
    if (part) CGImageRelease(part);
    CGColorSpaceRef named = CGColorSpaceCreateWithName(kCGColorSpaceSRGB), gray = CGColorSpaceCreateDeviceGray(), cmyk = CGColorSpaceCreateDeviceCMYK();
    printf("models %d %d %d components %d %d %d\n", (int)CGColorSpaceGetModel(named), (int)CGColorSpaceGetModel(gray), (int)CGColorSpaceGetModel(cmyk),
           (int)CGColorSpaceGetNumberOfComponents(named), (int)CGColorSpaceGetNumberOfComponents(gray), (int)CGColorSpaceGetNumberOfComponents(cmyk));
    CGImageRef other = CGImageCreateCopyWithColorSpace(image, named);
    describe("other space", other);
    printf("space is the one %d\n", other && CFEqual(CGImageGetColorSpace(other), named));
    if (other) CGImageRelease(other);
    other = CGImageCreateCopyWithColorSpace(image, gray);
    describe("wrong space", other);
    if (other) CGImageRelease(other);
    CFDataRef icc = CGColorSpaceCopyICCProfile(named);
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(icc);
    static const CGFloat range[6] = {0, 1, 0, 1, 0, 1};
    CGColorSpaceRef based = CGColorSpaceCreateICCBased(3, range, provider, NULL);
    printf("based on a profile %d", based != NULL);
    if (based) printf(" model %d components %d", (int)CGColorSpaceGetModel(based), (int)CGColorSpaceGetNumberOfComponents(based));
    printf("\n");
    if (based) CGColorSpaceRelease(based);
    CGDataProviderRelease(provider);
    CFRelease(icc);
    CGColorSpaceRelease(named);
    CGColorSpaceRelease(gray);
    CGColorSpaceRelease(cmyk);
    CGImageRelease(image);
}

static int number(CFDictionaryRef d, CFStringRef key)
{
    int v = -1;
    CFNumberRef n = d ? CFDictionaryGetValue(d, key) : NULL;
    if (n) CFNumberGetValue(n, kCFNumberIntType, &v);
    return v;
}

static void files(void)
{
    CGImageRef image = picture();
    CFMutableDataRef png = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef to = CGImageDestinationCreateWithData(png, CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(to, image, NULL);
    printf("written %d\n", CGImageDestinationFinalize(to));
    CFRelease(to);
    CGImageRelease(image);

    CGImageSourceRef source = CGImageSourceCreateWithData(png, NULL);
    printf("source status %d count %d\n", CGImageSourceGetStatus(source), (int)CGImageSourceGetCount(source));
    CFDictionaryRef whole = CGImageSourceCopyProperties(source, NULL), one = CGImageSourceCopyPropertiesAtIndex(source, 0, NULL);
    printf("properties %d file size %d width %d height %d depth %d\n", whole != NULL, number(whole, kCGImagePropertyFileSize) == (int)CFDataGetLength(png),
           number(one, kCGImagePropertyPixelWidth), number(one, kCGImagePropertyPixelHeight), number(one, kCGImagePropertyDepth));
    if (whole) CFRelease(whole);
    if (one) CFRelease(one);
    CGImageRef read = CGImageSourceCreateImageAtIndex(source, 0, NULL);
    describe("read", read);
    if (read) CGImageRelease(read);
    CFRelease(source);

    CGImageSourceRef growing = CGImageSourceCreateIncremental(NULL);
    printf("nothing yet: status %d count %d\n", CGImageSourceGetStatus(growing), (int)CGImageSourceGetCount(growing));
    CFDataRef start = CFDataCreate(NULL, CFDataGetBytePtr(png), 4);
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(start);
    CGImageSourceUpdateDataProvider(growing, provider, false);
    printf("a start: status %d\n", CGImageSourceGetStatus(growing));
    CGDataProviderRelease(provider);
    CFRelease(start);
    provider = CGDataProviderCreateWithCFData(png);
    CGImageSourceUpdateDataProvider(growing, provider, true);
    read = CGImageSourceCreateImageAtIndex(growing, 0, NULL);
    printf("all of it: image %d width %d status %d image %d count %d\n", read != NULL, read ? (int)CGImageGetWidth(read) : 0,
           CGImageSourceGetStatus(growing), CGImageSourceGetStatusAtIndex(growing, 0), (int)CGImageSourceGetCount(growing));
    if (read) CGImageRelease(read);
    CGDataProviderRelease(provider);
    CFRelease(growing);

    CFDataRef junk = CFDataCreate(NULL, (const UInt8 *)"this is not an image file at all", 32);
    source = CGImageSourceCreateWithData(junk, NULL);
    printf("junk: source %d", source != NULL);
    if (source) {
        printf(" status %d count %d image %d", CGImageSourceGetStatus(source), (int)CGImageSourceGetCount(source), CGImageSourceCreateImageAtIndex(source, 0, NULL) != NULL);
        CFRelease(source);
    }
    printf("\n");
    CFRelease(junk);

    char name[64];
    snprintf(name, sizeof(name), "/tmp/cg_images.%d.png", (int)getpid());
    FILE *f = fopen(name, "wb");
    fwrite(CFDataGetBytePtr(png), 1, (size_t)CFDataGetLength(png), f);
    fclose(f);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)name, (CFIndex)strlen(name), false);
    provider = CGDataProviderCreateWithURL(url);
    CFDataRef back = provider ? CGDataProviderCopyData(provider) : NULL;
    printf("file provider %d same %d\n", provider != NULL, back && CFEqual(back, png));
    CGImageRef direct = CGImageCreateWithPNGDataProvider(provider, NULL, true, kCGRenderingIntentDefault);
    describe("png", direct);
    if (direct) CGImageRelease(direct);
    if (back) CFRelease(back);
    CGDataProviderRelease(provider);
    CFRelease(url);
    unlink(name);
    url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)"/tmp/no such file", 17, false);
    provider = CGDataProviderCreateWithURL(url);
    printf("missing file provider %d\n", provider != NULL);
    if (provider) CGDataProviderRelease(provider);
    CFRelease(url);
    CFRelease(png);
}

static void gradients(void)
{
    unsigned char row[16 * 4];
    memset(row, 0, sizeof(row));
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(row, 16, 1, 8, 64, rgb, kCGImageAlphaPremultipliedLast);
    static const CGFloat components[12] = {1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 1}, places[3] = {0, 0.25, 1};
    CGGradientRef gradient = CGGradientCreateWithColorComponents(rgb, components, places, 3);
    printf("gradient %d type %d\n", gradient != NULL, CFGetTypeID(gradient) == CGGradientGetTypeID());
    CGContextDrawLinearGradient(c, gradient, CGPointMake(2, 0), CGPointMake(14, 0), 0);
    printf("before %d after %d red first %d green soon %d blue last %d\n", row[3], row[15 * 4 + 3], row[2 * 4] > 180, row[5 * 4 + 1] > 200, row[13 * 4 + 2] > 200);
    CGContextDrawLinearGradient(c, gradient, CGPointMake(2, 0), CGPointMake(14, 0), kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
    printf("extended %d %d %d after %d %d %d\n", row[0], row[1], row[2], row[60], row[61], row[62]);
    CGGradientRelease(gradient);
    gradient = CGGradientCreateWithColorComponents(rgb, components, NULL, 2);
    printf("evenly %d\n", gradient != NULL);
    CGGradientRelease(gradient);
    CGColorSpaceRelease(rgb);
    CGContextRelease(c);
}

static void links(void)
{
    CFMutableDataRef pdf = CFDataCreateMutable(NULL, 0);
    CGDataConsumerRef consumer = CGDataConsumerCreateWithCFData(pdf);
    CGRect page = CGRectMake(0, 0, 200, 100);
    CGContextRef c = CGPDFContextCreate(consumer, &page, NULL);
    CGPDFContextBeginPage(c, NULL);
    CFURLRef url = CFURLCreateWithString(NULL, CFSTR("http://www.example.com/"), NULL);
    CGPDFContextSetURLForRect(c, url, CGRectMake(10, 20, 30, 40));
    CFRelease(url);
    CGPDFContextEndPage(c);
    CGPDFContextClose(c);
    CGContextRelease(c);
    CGDataConsumerRelease(consumer);
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(pdf);
    CGPDFDocumentRef document = CGPDFDocumentCreateWithProvider(provider);
    CGPDFPageRef first = CGPDFDocumentGetPage(document, 1);
    CGPDFArrayRef notes = NULL, box = NULL;
    CGPDFDictionaryRef note = NULL, action = NULL;
    printf("pages %d", (int)CGPDFDocumentGetNumberOfPages(document));
    printf(" notes %d", CGPDFDictionaryGetArray(CGPDFPageGetDictionary(first), "Annots", &notes));
    if (notes && CGPDFArrayGetDictionary(notes, 0, &note)) {
        CGPDFStringRef where = NULL;
        CGPDFReal r[4] = {0, 0, 0, 0};
        if (CGPDFDictionaryGetArray(note, "Rect", &box))
            for (size_t k = 0; k < 4; ++k) CGPDFArrayGetNumber(box, k, &r[k]);
        if (CGPDFDictionaryGetDictionary(note, "A", &action)) CGPDFDictionaryGetString(action, "URI", &where);
        printf(" at %g %g %g %g to %s", r[0], r[1], r[2], r[3], where ? (const char *)CGPDFStringGetBytePtr(where) : "nowhere");
    }
    printf("\n");
    CGPDFDocumentRelease(document);
    CGDataProviderRelease(provider);
    CFRelease(pdf);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    images();
    files();
    gradients();
    links();
    return 0;
}
