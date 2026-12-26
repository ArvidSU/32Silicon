// sdk: 10.6
// Colours and colour spaces: every way to make one and what can be read back.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

extern CFPropertyListRef CGColorSpaceCopyPropertyList(CGColorSpaceRef);
extern CGColorSpaceRef CGColorSpaceCreateWithPropertyList(CFPropertyListRef);

static void text(const char *label, CFStringRef s)
{
    char buffer[200] = "NULL";
    if (s) CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8);
    printf("%s %s", label, buffer);
}

static void space(const char *label, CGColorSpaceRef s)
{
    printf("%s: made %d", label, s != NULL);
    if (!s) {
        printf("\n");
        return;
    }
    CFStringRef name = CGColorSpaceCopyName(s);
    printf(" type %d model %d components %d table %d base %d", CFGetTypeID(s) == CGColorSpaceGetTypeID(), CGColorSpaceGetModel(s), (int)CGColorSpaceGetNumberOfComponents(s),
           (int)CGColorSpaceGetColorTableCount(s), CGColorSpaceGetBaseColorSpace(s) ? (int)CGColorSpaceGetModel(CGColorSpaceGetBaseColorSpace(s)) : -1);
    CFDataRef icc = CGColorSpaceCopyICCProfile(s);
    printf(" profile %d", icc != NULL);
    text(" name", name);
    CFPropertyListRef list = CGColorSpaceCopyPropertyList(s);
    CFTypeID type = list ? CFGetTypeID(list) : 0;
    printf(" list %s", !list ? "NULL" : type == CFStringGetTypeID() ? "string" : type == CFDataGetTypeID() ? "data" : type == CFArrayGetTypeID() ? "array" : type == CFDictionaryGetTypeID() ? "dictionary" : "other");
    if (list) {
        CGColorSpaceRef again = CGColorSpaceCreateWithPropertyList(list);
        printf(" again %d", again ? (int)CGColorSpaceGetModel(again) : -9);
        CGColorSpaceRelease(again);
        CFRelease(list);
    }
    printf("\n");
    if (name) CFRelease(name);
    if (icc) CFRelease(icc);
}

static void colour(const char *label, CGColorRef c)
{
    printf("%s:", label);
    if (!c) {
        printf(" NULL\n");
        return;
    }
    const CGFloat *v = CGColorGetComponents(c);
    for (size_t k = 0; k < CGColorGetNumberOfComponents(c); ++k) printf(" %.3f", v[k]);
    printf(" alpha %.2f model %d pattern %d\n", CGColorGetAlpha(c), CGColorSpaceGetModel(CGColorGetColorSpace(c)), CGColorGetPattern(c) != NULL);
}

static int drawn, released;
static void draw(void *info, CGContextRef c) { ++drawn; }
static void release(void *info) { ++released; }

int main(void)
{
    CGFloat white[] = {0.9505, 1, 1.089}, black[] = {0, 0, 0}, gamma[] = {1.8, 1.8, 1.8}, matrix[] = {0.41, 0.21, 0.02, 0.36, 0.72, 0.12, 0.18, 0.07, 0.95}, range[] = {-100, 100, -100, 100};
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray(), rgb = CGColorSpaceCreateDeviceRGB(), cmyk = CGColorSpaceCreateDeviceCMYK();
    space("DeviceGray", gray);
    space("DeviceRGB", rgb);
    space("DeviceCMYK", cmyk);
    CGColorSpaceRef s = CGColorSpaceCreateCalibratedGray(white, black, 1.8);
    space("CalibratedGray", s);
    CGColorSpaceRelease(s);
    s = CGColorSpaceCreateCalibratedRGB(white, black, gamma, matrix);
    space("CalibratedRGB", s);
    CGColorSpaceRelease(s);
    CGColorSpaceRef lab = CGColorSpaceCreateLab(white, black, range);
    space("Lab", lab);
    static const unsigned char table[] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 10, 20, 30};
    CGColorSpaceRef indexed = CGColorSpaceCreateIndexed(rgb, 3, table);
    space("Indexed", indexed);
    unsigned char got[12] = {0};
    CGColorSpaceGetColorTable(indexed, got);
    printf("table count %d values %d\n", (int)CGColorSpaceGetColorTableCount(indexed), memcmp(got, table, 12) == 0);
    CGColorSpaceRef pattern = CGColorSpaceCreatePattern(NULL), stencil = CGColorSpaceCreatePattern(rgb);
    space("Pattern", pattern);
    space("Pattern on RGB", stencil);
    static const CFStringRef *names[] = {&kCGColorSpaceGenericGray, &kCGColorSpaceGenericRGB, &kCGColorSpaceGenericCMYK, &kCGColorSpaceGenericRGBLinear, &kCGColorSpaceAdobeRGB1998, &kCGColorSpaceSRGB, &kCGColorSpaceGenericGrayGamma2_2};
    for (int k = 0; k < 7; ++k) {
        text("named", *names[k]);
        s = CGColorSpaceCreateWithName(*names[k]);
        space("", s);
        CGColorSpaceRelease(s);
    }
    s = CGColorSpaceCreateWithName(CFSTR("no such space"));
    printf("an unknown name %d\n", s != NULL);
    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CFDataRef icc = CGColorSpaceCopyICCProfile(srgb);
    s = CGColorSpaceCreateWithICCProfile(icc);
    space("WithICCProfile", s);
    CGColorSpaceRef twin = CGColorSpaceRetain(s);
    printf("retained %d\n", twin == s);
    CGColorSpaceRelease(twin);
    CGColorSpaceRelease(s);
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(icc);
    CGFloat unit[] = {0, 1, 0, 1, 0, 1};
    s = CGColorSpaceCreateICCBased(3, unit, provider, rgb);
    space("ICCBased", s);
    CGColorSpaceRelease(s);
    CGDataProviderRelease(provider);
    s = CGColorSpaceCreateWithICCProfile(CFDataCreate(NULL, table, 12));
    printf("a bad profile %d\n", s != NULL);

    CGFloat red[] = {1, 0, 0, 0.5};
    CGColorRef one = CGColorCreate(rgb, red), two = CGColorCreateCopy(one), three = CGColorCreateCopyWithAlpha(one, 0.25);
    colour("colour", one);
    colour("copy", two);
    colour("another alpha", three);
    printf("equal %d %d %d NULL %d %d\n", CGColorEqualToColor(one, two), CGColorEqualToColor(one, three), CGColorEqualToColor(one, one), CGColorEqualToColor(one, NULL), CGColorEqualToColor(NULL, NULL));
    printf("retained %d type %d\n", CGColorRetain(one) == one, CFGetTypeID(one) == CGColorGetTypeID());
    CGColorRef ink = CGColorCreateGenericCMYK(0.1, 0.2, 0.3, 0.4, 0.5), genericGray = CGColorCreateGenericGray(0.25, 1), genericRGB = CGColorCreateGenericRGB(0.1, 0.2, 0.3, 1);
    colour("generic CMYK", ink);
    colour("generic gray", genericGray);
    colour("generic RGB", genericRGB);
    colour("constant white", CGColorGetConstantColor(kCGColorWhite));
    colour("constant black", CGColorGetConstantColor(kCGColorBlack));
    colour("constant clear", CGColorGetConstantColor(kCGColorClear));
    static const CGPatternCallbacks callbacks = {0, draw, release};
    CGPatternRef p = CGPatternCreate(NULL, CGRectMake(0, 0, 4, 4), CGAffineTransformIdentity, 4, 4, kCGPatternTilingNoDistortion, true, &callbacks);
    CGFloat alpha[] = {0.75};
    CGColorRef tiled = CGColorCreateWithPattern(pattern, p, alpha);
    printf("pattern type %d retained %d\n", CFGetTypeID(p) == CGPatternGetTypeID(), CGPatternRetain(p) == p);
    CGPatternRelease(p);
    colour("pattern colour", tiled);
    printf("its pattern %d\n", CGColorGetPattern(tiled) == p);
    unsigned char pixels[16 * 16 * 4];
    CGContextRef c = CGBitmapContextCreate(pixels, 16, 16, 8, 64, rgb, kCGImageAlphaPremultipliedLast);
    CGContextSetFillColorWithColor(c, tiled);
    CGContextFillRect(c, CGRectMake(0, 0, 16, 16));
    CGContextFlush(c);
    CGContextRelease(c);
    CGColorRelease(tiled);
    CGPatternRelease(p);
    printf("drawn %d released %d\n", drawn > 0, released);
    CGFloat lightness[] = {50, 20, -30, 1};
    CGColorRef labColour = CGColorCreate(lab, lightness);
    colour("lab", labColour);
    CGColorRelease(labColour);
    CGColorSpaceRelease(lab);
    CGColorSpaceRelease(indexed);
    return 0;
}
