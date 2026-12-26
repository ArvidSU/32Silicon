// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <malloc/malloc.h>
#import <QuartzCore/QuartzCore.h>

extern BOOL NSIsFreedObject(id object);
extern unsigned NSCountFrames(void);
extern void *NSFrameAddress(unsigned frame);
extern void *NSReturnAddress(unsigned frame);

static void range(const char *name, NSRange r) { printf(" %s %u %u", name, (unsigned)r.location, (unsigned)r.length); }

static void show_decimal(const char *name, NSCalculationError error, NSDecimal value)
{
    printf("%s %d %s\n", name, (int)error, [NSDecimalString(&value, nil) UTF8String]);
}

static void matrix(const char *name, CATransform3D m)
{
    const CGFloat *v = &m.m11;
    printf("%s", name);
    for (int k = 0; k < 16; ++k) printf(" %.4g", fabs(v[k]) < 1e-6 ? 0 : v[k]);
    printf("\n");
}

static NSBitmapImageRep *begin(void)
{
    NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:12 pixelsHigh:8 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
                                                                 colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:48 bitsPerPixel:32] autorelease];
    memset([rep bitmapData], 0, 48 * 8);
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithBitmapImageRep:rep]];
    [[NSGraphicsContext currentContext] setShouldAntialias:NO];
    return rep;
}

static void finish(const char *name, NSBitmapImageRep *rep)
{
    [[NSGraphicsContext currentContext] flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
    printf("%s\n", name);
    const unsigned char *p = [rep bitmapData];
    for (int y = 0; y < 8; ++y) {
        printf("   ");
        for (int x = 0; x < 12; ++x) {
            const unsigned char *q = p + y * 48 + x * 4;
            printf(" %02x%02x", (q[0] + q[1] + q[2]) / 3, q[3]);
        }
        printf("\n");
    }
}

static NSImage *solid(CGFloat gray)
{
    NSImage *image = [[[NSImage alloc] initWithSize:NSMakeSize(2, 2)] autorelease];
    [image lockFocus];
    [[NSColor colorWithDeviceWhite:gray alpha:1] set];
    NSRectFill(NSMakeRect(0, 0, 2, 2));
    [image unlockFocus];
    return image;
}

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    range("union", NSUnionRange(NSMakeRange(2, 3), NSMakeRange(10, 4)));
    range("meet", NSIntersectionRange(NSMakeRange(2, 10), NSMakeRange(10, 4)));
    range("apart", NSIntersectionRange(NSMakeRange(2, 3), NSMakeRange(10, 4)));
    range("read", NSRangeFromString(@"{5, 7}"));
    range("one", NSRangeFromString(@"9"));
    range("none", NSRangeFromString(@"x"));
    printf("\n");

    NSDecimal a = [[NSDecimalNumber decimalNumberWithString:@"12.5"] decimalValue], b = [[NSDecimalNumber decimalNumberWithString:@"-3"] decimalValue], out, copy;
    NSCalculationError e = NSDecimalAdd(&out, &a, &b, NSRoundPlain);
    show_decimal("add", e, out);
    e = NSDecimalSubtract(&out, &a, &b, NSRoundPlain);
    show_decimal("subtract", e, out);
    e = NSDecimalMultiply(&out, &a, &b, NSRoundPlain);
    show_decimal("multiply", e, out);
    e = NSDecimalDivide(&out, &a, &b, NSRoundPlain);
    show_decimal("divide", e, out);
    NSDecimalRound(&copy, &out, 2, NSRoundUp);
    show_decimal("round up", 0, copy);
    NSDecimalRound(&copy, &out, 2, NSRoundBankers);
    show_decimal("round bankers", 0, copy);
    e = NSDecimalPower(&out, &a, 3, NSRoundPlain);
    show_decimal("power", e, out);
    e = NSDecimalMultiplyByPowerOf10(&out, &a, -4, NSRoundPlain);
    show_decimal("shift", e, out);
    NSDecimal zero = [[NSDecimalNumber zero] decimalValue];
    e = NSDecimalDivide(&out, &a, &zero, NSRoundPlain);
    show_decimal("by zero", e, out);
    NSDecimalCopy(&copy, &a);
    int order = NSDecimalCompare(&a, &b), same = NSDecimalCompare(&copy, &a);
    e = NSDecimalNormalize(&copy, &b, NSRoundPlain);
    printf("compare %d %d normalize %d exponents %d %d", order, same, (int)e, copy._exponent, b._exponent);
    NSDecimalCompact(&b);
    printf(" compact %d not a number %d\n", b._exponent, NSDecimalIsNotANumber(&out));

    NSZone *zone = NSCreateZone(4096, 4096, YES);
    NSSetZoneName(zone, @"my zone");
    void *inside = NSZoneMalloc(zone, 100);
    printf("zone %s holds %d", [NSZoneName(zone) UTF8String], NSZoneFromPointer(inside) == zone);
    int *own = NSZoneCalloc(zone, 4, 4), sum = own[0] + own[3];
    own = NSZoneRealloc(zone, own, 4000);
    printf(" %d %d default %d %d", sum, NSZoneFromPointer(own) == zone, NSDefaultMallocZone() == malloc_default_zone(), NSZoneFromPointer(NSZoneMalloc(NULL, 10)) == NSDefaultMallocZone());
    NSObject *object = [[NSObject allocWithZone:zone] init];
    void *near = NSZoneMalloc([object zone], 10);
    printf(" object %d", near != NULL);
    NSZoneFree([object zone], near);
    [object release];
    NSZoneFree(zone, own);
    NSZoneFree(zone, inside);
    NSRecycleZone(zone);
    unsigned char *collectable = NSAllocateCollectable(16, 0);
    memset(collectable, 5, 16);
    printf(" collectable %d", collectable[7]);
    collectable = NSReallocateCollectable(collectable, 64, 0);
    printf(" %d", collectable[7]);
    printf(" freed %d protocol %d %d\n", NSIsFreedObject(@"x"), NSProtocolFromString(@"NSCopying") != nil, NSProtocolFromString(@"No Such") != nil);
    printf("frames %d %d\n", NSFrameAddress(0) != NULL, NSReturnAddress(0) != NULL);

    printf("time %d\n", CACurrentMediaTime() > 1);
    CATransform3D t = CATransform3DMakeTranslation(1, 2, 3);
    matrix("translate", t);
    matrix("scaled", CATransform3DScale(t, 2, 3, 4));
    matrix("moved", CATransform3DTranslate(CATransform3DMakeScale(2, 3, 4), 1, 1, 1));
    matrix("turned", CATransform3DRotate(t, M_PI / 6, 0, 0, 1));
    matrix("rotation", CATransform3DMakeRotation(M_PI / 3, 1, 0, 0));
    matrix("concat", CATransform3DConcat(CATransform3DMakeScale(2, 2, 2), t));
    matrix("inverse", CATransform3DInvert(CATransform3DScale(t, 2, 4, 8)));
    matrix("affine", CATransform3DMakeAffineTransform(CGAffineTransformMake(1, 2, 3, 4, 5, 6)));
    CGAffineTransform flat = CATransform3DGetAffineTransform(CATransform3DRotate(t, M_PI / 2, 0, 0, 1));
    printf("flat %.2f %.2f %.2f %.2f %.2f %.2f identity %d %d affine %d %d equal %d %d\n", flat.a, flat.b, flat.c, flat.d, flat.tx, flat.ty, CATransform3DIsIdentity(CATransform3DIdentity),
           CATransform3DIsIdentity(t), CATransform3DIsAffine(CATransform3DMakeScale(2, 2, 1)), CATransform3DIsAffine(CATransform3DMakeRotation(1, 1, 0, 0)), CATransform3DEqualToTransform(t, t),
           CATransform3DEqualToTransform(t, CATransform3DIdentity));

    BOOL exact = NO;
    NSWindowDepth depth = NSBestDepth(NSCalibratedRGBColorSpace, 8, 24, NO, &exact);
    printf("depth %x exact %d planar %d space %s samples %d pixel %d", depth, exact, NSPlanarFromDepth(depth), [NSColorSpaceFromDepth(depth) UTF8String], (int)NSBitsPerSampleFromDepth(depth),
           (int)NSBitsPerPixelFromDepth(depth));
    depth = NSBestDepth(NSCalibratedWhiteColorSpace, 8, 8, NO, &exact);
    printf(" gray %s %d\n", [NSColorSpaceFromDepth(depth) UTF8String], (int)NSBitsPerPixelFromDepth(depth));
    printf("components %d %d %d %d depths %d\n", (int)NSNumberOfColorComponents(NSCalibratedRGBColorSpace), (int)NSNumberOfColorComponents(NSDeviceCMYKColorSpace),
           (int)NSNumberOfColorComponents(NSCalibratedWhiteColorSpace), (int)NSNumberOfColorComponents(NSNamedColorSpace), NSAvailableWindowDepths()[0] != 0);
    NSGlyph glyphs[3] = {5, 300, 7};
    char bytes[8] = {0};
    int length = NSConvertGlyphsToPackedGlyphs(glyphs, 3, NSNativeShortGlyphPacking, bytes);
    printf("packed %d %02x %02x %02x %02x %02x %02x\n", length, bytes[0] & 255, bytes[1] & 255, bytes[2] & 255, bytes[3] & 255, bytes[4] & 255, bytes[5] & 255);

    NSString *type = NSCreateFileContentsPboardType(@"rtf"), *name = NSCreateFilenamePboardType(@"txt");
    printf("types %s %s %s %s", [type UTF8String], [name UTF8String], [NSGetFileType(type) UTF8String], [NSGetFileType(name) UTF8String]);
    NSArray *list = NSGetFileTypes([NSArray arrayWithObjects:type, NSStringPboardType, name, nil]);
    printf(" of %d: %s\n", (int)[list count], [[[list sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","] UTF8String]);
    printf("style %d marker %d %d\n", (int)NSInterfaceStyleForKey(@"NSMenuInterfaceStyle", nil), NSIsControllerMarker(NSMultipleValuesMarker), NSIsControllerMarker(@"x"));
    GLint major = 0, minor = 0;
    NSOpenGLGetVersion(&major, &minor);
    printf("gl %d.%d\n", major, minor);
    @try {
        NSAccessibilityRaiseBadArgumentException(NSApp, NSAccessibilityTitleAttribute, @"value");
    } @catch (NSException *problem) {
        printf("raised %s\n", [[problem name] UTF8String]);
    }

    NSRect boxes[2] = {{{0, 0}, {3, 3}}, {{5, 2}, {4, 4}}};
    CGFloat grays[2] = {0.2, 0.8};
    NSColor *colors[2] = {[NSColor colorWithDeviceWhite:0.4 alpha:1], [NSColor colorWithDeviceWhite:0.6 alpha:0.5]};
    NSBitmapImageRep *rep = begin();
    NSRectFillListWithColors(boxes, colors, 2);
    finish("colors", rep);
    rep = begin();
    NSRectFillListWithColorsUsingOperation(boxes, colors, 2, NSCompositePlusLighter);
    NSRectFillListWithColorsUsingOperation(boxes, colors, 2, NSCompositePlusLighter);
    finish("lighter", rep);
    NSRectEdge sides[3] = {NSMinXEdge, NSMaxYEdge, NSMaxXEdge};
    CGFloat three[3] = {0, 0.5, 1};
    NSColor *trio[3] = {[NSColor blackColor], colors[0], [NSColor whiteColor]};
    rep = begin();
    NSRect left = NSDrawColorTiledRects(NSMakeRect(1, 1, 8, 6), NSMakeRect(0, 0, 12, 8), sides, trio, 3);
    finish("tiled", rep);
    printf("left %g %g %g %g", left.origin.x, left.origin.y, left.size.width, left.size.height);
    rep = begin();
    left = NSDrawTiledRects(NSMakeRect(1, 1, 8, 6), NSMakeRect(0, 0, 12, 8), sides, three, 3);
    NSRectFillListWithGrays(boxes, grays, 2);
    [NSGraphicsContext restoreGraphicsState];
    printf(" %g %g %g %g\n", left.origin.x, left.origin.y, left.size.width, left.size.height);
    unsigned char pixels[4 * 3];
    for (int k = 0; k < 12; ++k) pixels[k] = 20 * k;
    const unsigned char *planes[5] = {pixels, NULL, NULL, NULL, NULL};
    rep = begin();
    NSDrawBitmap(NSMakeRect(2, 2, 4, 3), 4, 3, 8, 1, 8, 4, NO, NO, NSDeviceWhiteColorSpace, planes);
    finish("bitmap", rep);
    rep = begin();
    NSDrawThreePartImage(NSMakeRect(1, 2, 9, 2), solid(0.2), solid(0.4), solid(0.8), NO, NSCompositeSourceOver, 1, NO);
    finish("three parts", rep);
    rep = begin();
    NSDrawNinePartImage(NSMakeRect(1, 0, 9, 8), solid(0), solid(0.2), solid(0.4), solid(0.6), solid(0.8), solid(1), solid(0.8), solid(0.6), solid(0.4), NSCompositeSourceOver, 1, NO);
    finish("nine parts", rep);
    [pool drain];
    return 0;
}
