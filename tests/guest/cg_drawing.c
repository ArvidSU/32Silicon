// sdk: 10.6
// The state of a Core Graphics context and what it does to the pixels.
#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { SIDE = 40 };
static unsigned char pixels[SIDE * SIDE * 4];

static CGContextRef canvas(void)
{
    memset(pixels, 0, sizeof(pixels));
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef made = CGBitmapContextCreate(pixels, SIDE, SIDE, 8, SIDE * 4, rgb, kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(rgb);
    return made;
}

static void at(const char *label, int x, int y)
{
    const unsigned char *p = pixels + (SIDE - 1 - y) * SIDE * 4 + x * 4;
    printf(" %s %d,%d,%d,%d", label, p[0], p[1], p[2], p[3]);
}

static int covered(void)
{
    int n = 0;
    for (int k = 0; k < SIDE * SIDE; ++k) n += pixels[4 * k + 3] > 127;
    return n;
}

static double near0(double v) { return fabs(v) < 0.0005 ? 0 : v; }
static void matrix(const char *label, CGAffineTransform m)
{
    printf("%s %.3f %.3f %.3f %.3f %.3f %.3f\n", label, near0(m.a), near0(m.b), near0(m.c), near0(m.d), near0(m.tx), near0(m.ty));
}

static void spaces(void)
{
    CGContextRef c = canvas();
    printf("height %d width %d\n", (int)CGBitmapContextGetHeight(c), (int)CGBitmapContextGetWidth(c));
    matrix("user to device", CGContextGetUserSpaceToDeviceSpaceTransform(c));
    CGContextTranslateCTM(c, 5, 6);
    CGContextRotateCTM(c, (CGFloat)M_PI / 2);
    CGContextScaleCTM(c, 2, 1);
    CGContextConcatCTM(c, CGAffineTransformMake(1, 0, 0.5, 1, 0, 0));
    matrix("ctm", CGContextGetCTM(c));
    matrix("user to device", CGContextGetUserSpaceToDeviceSpaceTransform(c));
    CGPoint p = CGContextConvertPointToDeviceSpace(c, CGPointMake(1, 2)), q = CGContextConvertPointToUserSpace(c, CGPointMake(1, 2));
    CGSize s = CGContextConvertSizeToDeviceSpace(c, CGSizeMake(3, 4)), t = CGContextConvertSizeToUserSpace(c, CGSizeMake(3, 4));
    CGRect r = CGContextConvertRectToDeviceSpace(c, CGRectMake(1, 2, 3, 4)), u = CGContextConvertRectToUserSpace(c, CGRectMake(1, 2, 3, 4));
    printf("point %.3f %.3f back %.3f %.3f\n", near0(p.x), near0(p.y), near0(q.x), near0(q.y));
    printf("size %.3f %.3f back %.3f %.3f\n", near0(s.width), near0(s.height), near0(t.width), near0(t.height));
    printf("rectangle %.3f %.3f %.3f %.3f back %.3f %.3f %.3f %.3f\n", near0(r.origin.x), near0(r.origin.y), near0(r.size.width), near0(r.size.height),
           near0(u.origin.x), near0(u.origin.y), near0(u.size.width), near0(u.size.height));
    CGContextRef same = CGContextRetain(c);
    printf("retained %d\n", same == c);
    CGContextRelease(same);
    CGContextRelease(c);
}

static void shapes(void)
{
    CGContextRef c = canvas();
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextAddEllipseInRect(c, CGRectMake(5, 5, 30, 30));
    CGContextFillPath(c);
    printf("ellipse");
    at("centre", 20, 20);
    at("corner", 6, 6);
    printf(" covers %d\n", covered() > 690 && covered() < 720);

    memset(pixels, 0, sizeof(pixels));
    CGMutablePathRef path = CGPathCreateMutable();
    CGPathAddRect(path, NULL, CGRectMake(0, 0, 30, 30));
    CGPathAddRect(path, NULL, CGRectMake(10, 10, 10, 10));
    CGContextAddPath(c, path);
    CGContextEOFillPath(c);
    printf("even odd %d", covered());
    CGContextAddPath(c, path);
    CGContextFillPath(c);
    printf(" winding %d\n", covered());

    memset(pixels, 0, sizeof(pixels));
    CGContextSaveGState(c);
    CGContextAddPath(c, path);
    CGContextEOClip(c);
    CGContextFillRect(c, CGRectMake(0, 0, SIDE, SIDE));
    CGContextRestoreGState(c);
    printf("even odd clip %d", covered());
    memset(pixels, 0, sizeof(pixels));
    CGContextSaveGState(c);
    CGContextAddPath(c, path);
    CGContextClip(c);
    CGContextAddRect(c, CGRectMake(20, 20, 100, 100));
    CGContextClip(c);
    CGContextFillRect(c, CGRectMake(0, 0, SIDE, SIDE));
    CGRect box = CGContextGetClipBoundingBox(c);
    CGContextRestoreGState(c);
    printf(" two clips %d box %g %g %g %g\n", covered(), box.origin.x, box.origin.y, box.size.width, box.size.height);
    CGPathRelease(path);
    CGContextRelease(c);
}

static void colours(void)
{
    CGContextRef c = canvas();
    CGContextSetGrayFillColor(c, 0.5, 1);
    CGContextFillRect(c, CGRectMake(0, 0, 10, 10));
    CGContextSetGrayStrokeColor(c, 0, 1);
    CGContextSetLineWidth(c, 2);
    CGContextStrokeRect(c, CGRectMake(12, 2, 6, 6));
    CGColorRef gray = CGColorCreateGenericGray(1, 0.5), white = CGColorGetConstantColor(kCGColorWhite), black = CGColorGetConstantColor(kCGColorBlack),
               clear = CGColorGetConstantColor(kCGColorClear);
    printf("constant colours %d %d %d components %d alpha %g %g %g\n", white != NULL, black != NULL, clear != NULL, (int)CGColorGetNumberOfComponents(white),
           CGColorGetAlpha(white), CGColorGetAlpha(black), CGColorGetAlpha(clear));
    printf("value %g %g unknown %d type %d\n", CGColorGetComponents(white)[0], CGColorGetComponents(black)[0], CGColorGetConstantColor(CFSTR("no such")) != NULL,
           CFGetTypeID(gray) == CGColorGetTypeID());
    printf("generic gray components %d %g %g\n", (int)CGColorGetNumberOfComponents(gray), CGColorGetComponents(gray)[0], CGColorGetComponents(gray)[1]);
    CGColorRef solid = CGColorCreateCopyWithAlpha(gray, 1);
    CGContextSetFillColorWithColor(c, solid);
    CGColorRelease(solid);
    CGContextFillRect(c, CGRectMake(20, 0, 10, 10));
    CGContextSetStrokeColorWithColor(c, white);
    CGContextStrokeRect(c, CGRectMake(32, 2, 6, 6));
    printf("gray");
    at("half", 5, 5);
    at("stroke", 12, 5);
    at("solid", 25, 5);
    at("white stroke", 32, 5);
    printf("\n");
    CGColorRelease(gray);
    CGContextSetAlpha(c, 0.25);
    CGContextSetRGBFillColor(c, 1, 1, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 20, 10, 10));
    CGContextSetAlpha(c, 1);
    printf("alpha");
    at("quarter", 5, 25);
    CGContextSetBlendMode(c, kCGBlendModeCopy);
    CGContextSetRGBFillColor(c, 0, 0, 1, 0.5);
    CGContextFillRect(c, CGRectMake(0, 0, 10, 10));
    at("copy", 5, 5);
    CGContextSetBlendMode(c, kCGBlendModeMultiply);
    CGContextSetRGBFillColor(c, 0.5, 1, 0, 1);
    CGContextSetBlendMode(c, kCGBlendModeNormal);
    CGContextSetRGBFillColor(c, 1, 0.5, 0.25, 1);
    CGContextFillRect(c, CGRectMake(20, 20, 10, 10));
    CGContextSetBlendMode(c, kCGBlendModeMultiply);
    CGContextSetRGBFillColor(c, 0.5, 1, 0, 1);
    CGContextFillRect(c, CGRectMake(20, 20, 5, 10));
    CGContextSetBlendMode(c, kCGBlendModeClear);
    CGContextFillRect(c, CGRectMake(28, 20, 2, 10));
    CGContextSetBlendMode(c, kCGBlendModePlusLighter);
    CGContextFillRect(c, CGRectMake(26, 20, 1, 10));
    at("multiply", 22, 25);
    at("untouched", 25, 25);
    at("clear", 29, 25);
    at("lighter", 26, 25);
    printf("\n");
    CGContextRelease(c);
}

static void switches(void)
{
    CGContextRef c = canvas();
    CGContextSetRGBFillColor(c, 0, 0, 0, 1);
    printf("interpolation %d", CGContextGetInterpolationQuality(c));
    CGContextSetInterpolationQuality(c, kCGInterpolationNone);
    printf(" none %d", CGContextGetInterpolationQuality(c));
    CGContextSaveGState(c);
    CGContextSetInterpolationQuality(c, kCGInterpolationHigh);
    printf(" high %d", CGContextGetInterpolationQuality(c));
    CGContextRestoreGState(c);
    printf(" restored %d\n", CGContextGetInterpolationQuality(c));
    CGContextFillRect(c, CGRectMake(1.5, 1.5, 2, 2));
    at("smooth", 1, 2);
    CGContextSetShouldAntialias(c, false);
    CGContextFillRect(c, CGRectMake(11.5, 1.5, 2, 2));
    at("jagged", 11, 2);
    at("jagged", 13, 2);
    CGContextSetShouldAntialias(c, true);
    CGContextSetAllowsAntialiasing(c, false);
    CGContextFillRect(c, CGRectMake(21.5, 1.5, 2, 2));
    at("not allowed", 21, 2);
    at("not allowed", 23, 2);
    CGContextSetAllowsAntialiasing(c, true);
    CGContextFillRect(c, CGRectMake(31.5, 1.5, 2, 2));
    at("allowed", 31, 2);
    printf("\n");
    CGContextSetAllowsFontSubpixelPositioning(c, true);
    CGContextSetShouldSubpixelPositionFonts(c, true);
    CGContextSetAllowsFontSubpixelQuantization(c, true);
    CGContextSetShouldSubpixelQuantizeFonts(c, true);
    CGContextSynchronize(c);
    CGContextRelease(c);
}

static CGImageRef patch(void)
{
    static const unsigned char rgba[16] = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
    CFDataRef data = CFDataCreate(NULL, rgba, 16);
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGImageRef image = CGImageCreate(2, 2, 8, 32, 8, rgb, kCGImageAlphaPremultipliedLast, provider, NULL, false, kCGRenderingIntentDefault);
    CGColorSpaceRelease(rgb);
    CGDataProviderRelease(provider);
    CFRelease(data);
    return image;
}

static void images(void)
{
    CGContextRef c = canvas();
    CGImageRef image = patch();
    CGContextSetInterpolationQuality(c, kCGInterpolationNone);
    CGContextDrawTiledImage(c, CGRectMake(10, 10, 4, 4), image);
    printf("tiled %d", covered());
    at("origin", 10, 10);
    at("right", 12, 10);
    at("above", 10, 12);
    at("next", 14, 10);
    at("before", 7, 7);
    printf("\n");
    memset(pixels, 0, sizeof(pixels));

    unsigned char gray[16] = {0, 64, 128, 255, 0, 64, 128, 255, 0, 64, 128, 255, 0, 64, 128, 255};
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, gray, 16, NULL);
    CGImageRef mask = CGImageMaskCreate(4, 4, 8, 8, 4, provider, NULL, false);
    CGColorSpaceRef space = CGColorSpaceCreateDeviceGray();
    CGImageRef soft = CGImageCreate(4, 4, 8, 8, 4, space, kCGImageAlphaNone, provider, NULL, false, kCGRenderingIntentDefault);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextSaveGState(c);
    CGContextClipToMask(c, CGRectMake(0, 0, 4, 4), mask);
    CGContextFillRect(c, CGRectMake(0, 0, SIDE, SIDE));
    CGContextRestoreGState(c);
    CGContextSaveGState(c);
    CGContextClipToMask(c, CGRectMake(10, 0, 4, 4), soft);
    CGContextFillRect(c, CGRectMake(0, 0, SIDE, SIDE));
    CGContextRestoreGState(c);
    printf("mask");
    for (int k = 0; k < 4; ++k) at("", k, 1);
    printf(" image");
    for (int k = 10; k < 14; ++k) at("", k, 1);
    printf("\n");
    CGImageRelease(mask);
    CGImageRelease(soft);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(provider);

    memset(pixels, 0, sizeof(pixels));
    CGLayerRef layer = CGLayerCreateWithContext(c, CGSizeMake(8, 4), NULL);
    CGContextRef inside = CGLayerGetContext(layer);
    CGSize size = CGLayerGetSize(layer);
    printf("layer size %g %g context %d other %d type %d\n", size.width, size.height, inside != NULL, inside != c, CFGetTypeID(layer) == CGLayerGetTypeID());
    CGContextSetRGBFillColor(inside, 0, 1, 0, 1);
    CGContextFillRect(inside, CGRectMake(0, 0, 4, 4));
    CGContextDrawLayerAtPoint(c, CGPointMake(20, 20), layer);
    CGContextDrawLayerInRect(c, CGRectMake(0, 0, 16, 8), layer);
    printf("layer covers %d", covered());
    at("at a point", 21, 21);
    at("in a rectangle", 7, 7);
    at("empty half", 9, 7);
    printf("\n");
    CGLayerRelease(layer);

    memset(pixels, 0, sizeof(pixels));
    CGContextSetAlpha(c, 0.5);
    CGContextBeginTransparencyLayer(c, NULL);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, 10, 10));
    CGContextSetRGBFillColor(c, 0, 1, 0, 1);
    CGContextFillRect(c, CGRectMake(5, 0, 10, 10));
    CGContextEndTransparencyLayer(c);
    CGContextBeginTransparencyLayerWithRect(c, CGRectMake(20, 0, 5, 5), NULL);
    CGContextFillRect(c, CGRectMake(20, 0, 10, 10));
    CGContextEndTransparencyLayer(c);
    printf("group");
    at("first", 2, 2);
    at("overlap", 7, 2);
    at("inside", 22, 2);
    at("outside the rectangle", 27, 2);
    printf("\n");
    CGImageRelease(image);
    CGContextRelease(c);
}

static void draw_pattern(void *info, CGContextRef c)
{
    ++*(int *)info;
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, 4, 8));
}

static void patterns(void)
{
    CGContextRef c = canvas();
    static int calls;
    CGPatternCallbacks callbacks = {0, draw_pattern, NULL};
    CGPatternRef pattern = CGPatternCreate(&calls, CGRectMake(0, 0, 8, 8), CGAffineTransformIdentity, 8, 8, kCGPatternTilingConstantSpacing, true, &callbacks);
    CGColorSpaceRef space = CGColorSpaceCreatePattern(NULL);
    CGFloat alpha = 1;
    CGContextSetFillColorSpace(c, space);
    CGContextSetFillPattern(c, pattern, &alpha);
    CGContextFillRect(c, CGRectMake(0, 0, SIDE, 8));
    CGContextSetPatternPhase(c, CGSizeMake(4, 0));
    CGContextFillRect(c, CGRectMake(0, 8, SIDE, 8));
    printf("pattern called %d", calls > 0);
    at("no phase", 2, 2);
    at("no phase", 6, 2);
    at("phase", 2, 10);
    at("phase", 6, 10);
    printf("\n");
    CGColorSpaceRelease(space);
    CGPatternRelease(pattern);
    CGContextRelease(c);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    spaces();
    shapes();
    colours();
    switches();
    images();
    patterns();
    return 0;
}
