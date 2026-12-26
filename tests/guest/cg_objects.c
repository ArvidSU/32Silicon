// sdk: 10.6
// Paths outside a context, shadings, gradients, layers and geometry kept in dictionaries.
#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

extern CGPathRef CGPathCreateWithRect(CGRect, const CGAffineTransform *);

enum { SIDE = 40 };
static unsigned char pixels[SIDE * SIDE * 4];
static CGContextRef c;

static double near0(double v) { return fabs(v) < 0.0005 ? 0 : v; }
static void rect(const char *label, CGRect r)
{
    if (CGRectIsNull(r)) printf(" %s null", label);
    else printf(" %s %.2f %.2f %.2f %.2f", label, near0(r.origin.x), near0(r.origin.y), near0(r.size.width), near0(r.size.height));
}
static void at(int x, int y)
{
    const unsigned char *p = pixels + (SIDE - 1 - y) * SIDE * 4 + x * 4;
    printf(" (%d %d) %d,%d,%d,%d", x, y, (p[0] + 8) / 17, (p[1] + 8) / 17, (p[2] + 8) / 17, (p[3] + 8) / 17);
}
static void element(void *info, const CGPathElement *e)
{
    static const int points[] = {1, 1, 2, 3, 0};
    printf(" %c", "MLQCX"[e->type]);
    for (int k = 0; k < points[e->type]; ++k) printf(" %.1f,%.1f", near0(e->points[k].x), near0(e->points[k].y));
}
static void path(const char *label, CGPathRef p)
{
    CGRect r = {{-1, -1}, {-1, -1}};
    CGPoint now = CGPathGetCurrentPoint(p);
    printf("%s: empty %d rect %d", label, CGPathIsEmpty(p), CGPathIsRect(p, &r));
    if (r.size.width != -1) rect("", r);
    printf(" at %.1f %.1f", near0(now.x), near0(now.y));
    rect("box", CGPathGetBoundingBox(p));
    rect("path box", CGPathGetPathBoundingBox(p));
    printf(":");
    CGPathApply(p, NULL, element);
    printf("\n");
}
static void colour(void *info, const CGFloat *in, CGFloat *out)
{
    ++*(int *)info;
    out[0] = in[0], out[1] = 0, out[2] = 1 - in[0], out[3] = 1;
}
static int released;
static void release(void *info) { ++released; }

int main(void)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    c = CGBitmapContextCreate(pixels, SIDE, SIDE, 8, SIDE * 4, rgb, kCGImageAlphaPremultipliedLast);

    CGMutablePathRef p = CGPathCreateMutable();
    printf("type %d retained %d\n", CFGetTypeID(p) == CGPathGetTypeID(), CGPathRetain(p) == p);
    CGPathRelease(p);
    path("new", p);
    CGPathMoveToPoint(p, NULL, 5, 6);
    path("moved", p);
    CGPathMoveToPoint(p, NULL, 7, 8);
    path("moved twice", p);
    CGPathAddLineToPoint(p, NULL, 10, 8);
    path("a line", p);
    CGPathMoveToPoint(p, NULL, 100, 100);
    path("moved away", p);
    CGPathAddQuadCurveToPoint(p, NULL, 110, 120, 120, 100);
    path("a curve", p);
    CGPathCloseSubpath(p);
    path("closed", p);
    CGPathRef copy = CGPathCreateCopy(p);
    printf("copies equal %d itself %d other %d\n", CGPathEqualToPath(copy, p), copy == p, CGPathEqualToPath(copy, CGPathCreateMutable()));
    CGPathRelease(copy);
    CGPathRelease(p);
    CGAffineTransform twice = CGAffineTransformMakeScale(2, 3), turned = CGAffineTransformMakeRotation((CGFloat)M_PI / 6);
    CGPathRef r = CGPathCreateWithRect(CGRectMake(1, 2, 3, 4), NULL);
    path("with a rectangle", r);
    p = CGPathCreateMutableCopy(r);
    CGPathAddLineToPoint(p, NULL, 0, 0);
    path("line after a rectangle", p);
    CGPathRelease(r);
    CGPathRelease(p);
    r = CGPathCreateWithRect(CGRectMake(1, 2, 3, 4), &twice);
    path("scaled", r);
    CGPathRelease(r);
    r = CGPathCreateWithRect(CGRectMake(1, 2, 3, 4), &turned);
    path("turned", r);
    CGPathRelease(r);
    r = CGPathCreateWithRect(CGRectMake(5, 5, -3, -4), NULL);
    path("negative size", r);
    CGPathRelease(r);
    p = CGPathCreateMutable();
    CGRect rects[] = {{{0, 0}, {1, 1}}, {{5, 5}, {2, 2}}};
    CGPathAddRects(p, NULL, rects, 2);
    path("two rectangles", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPathAddEllipseInRect(p, NULL, CGRectMake(0, 0, 20, 10));
    path("ellipse", p);
    printf("contains %d %d\n", CGPathContainsPoint(p, NULL, CGPointMake(10, 5), false), CGPathContainsPoint(p, NULL, CGPointMake(1, 1), false));
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPoint line[] = {{0, 0}, {10, 0}, {10, 10}, {0, 10}};
    CGPathAddLines(p, NULL, line, 4);
    path("lines", p);
    CGPathCloseSubpath(p);
    path("lines closed", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPathAddArc(p, NULL, 0, 0, 10, 0, (CGFloat)M_PI, false);
    path("half a circle", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPathAddArc(p, &twice, 0, 0, 10, 0, (CGFloat)(2 * M_PI), true);
    path("a circle clockwise, scaled", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 0, 0);
    CGPathAddArcToPoint(p, NULL, 20, 0, 20, 20, 5);
    CGPathAddArcToPoint(p, NULL, 20, 20, 20, 40, 5);
    path("arcs to points", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGMutablePathRef q = CGPathCreateMutable();
    CGPathMoveToPoint(q, NULL, 1, 1);
    CGPathAddCurveToPoint(q, NULL, 2, 5, 3, -5, 4, 1);
    CGPathAddPath(p, &twice, q);
    path("another path", p);
    CGPathRelease(p);
    CGPathRelease(q);

    static const CGFunctionCallbacks callbacks = {0, colour, release};
    int called = 0;
    CGFloat domain[] = {0, 1}, range[] = {0, 1, 0, 1, 0, 1, 0, 1};
    CGFunctionRef f = CGFunctionCreate(&called, 1, domain, 4, range, &callbacks);
    printf("function type %d retained %d\n", CFGetTypeID(f) == CGFunctionGetTypeID(), CGFunctionRetain(f) == f);
    CGFunctionRelease(f);
    CGShadingRef s = CGShadingCreateRadial(rgb, CGPointMake(20, 20), 0, CGPointMake(20, 20), 10, f, false, false);
    printf("shading type %d retained %d", CFGetTypeID(s) == CGShadingGetTypeID(), CGShadingRetain(s) == s);
    CGShadingRelease(s);
    CGContextDrawShading(c, s);
    at(20, 20), at(28, 20), at(35, 20);
    printf(" called %d\n", called > 5);
    CGShadingRelease(s);
    memset(pixels, 0, sizeof(pixels));
    s = CGShadingCreateRadial(rgb, CGPointMake(20, 20), 5, CGPointMake(20, 20), 10, f, true, true);
    CGContextDrawShading(c, s);
    printf("extended"), at(20, 20), at(27, 20), at(39, 39);
    CGShadingRelease(s);
    memset(pixels, 0, sizeof(pixels));
    s = CGShadingCreateAxial(rgb, CGPointMake(10, 0), CGPointMake(30, 0), f, true, false);
    CGContextDrawShading(c, s);
    printf("\naxial"), at(2, 2), at(20, 5), at(35, 5);
    CGShadingRelease(s);
    CGFunctionRelease(f);
    printf(" released %d\n", released);

    CGFloat stops[] = {1, 0, 0, 1, 0, 1, 0, 1}, places[] = {0, 1};
    CGGradientRef g = CGGradientCreateWithColorComponents(rgb, stops, places, 2);
    printf("gradient type %d retained %d", CFGetTypeID(g) == CGGradientGetTypeID(), CGGradientRetain(g) == g);
    CGGradientRelease(g);
    memset(pixels, 0, sizeof(pixels));
    CGContextDrawRadialGradient(c, g, CGPointMake(20, 20), 0, CGPointMake(20, 20), 10, 0);
    at(20, 20), at(28, 20), at(35, 20);
    memset(pixels, 0, sizeof(pixels));
    CGContextDrawRadialGradient(c, g, CGPointMake(10, 20), 2, CGPointMake(30, 20), 8, kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
    printf("\nboth ends"), at(10, 20), at(36, 20), at(39, 20), at(2, 39);
    CGGradientRelease(g);

    CGLayerRef layer = CGLayerCreateWithContext(c, CGSizeMake(10, 8), NULL);
    CGSize size = CGLayerGetSize(layer);
    printf("\nlayer type %d retained %d size %.0f %.0f context %d", CFGetTypeID(layer) == CGLayerGetTypeID(), CGLayerRetain(layer) == layer, size.width, size.height, CGLayerGetContext(layer) != NULL);
    CGLayerRelease(layer);
    CGContextSetRGBFillColor(CGLayerGetContext(layer), 1, 1, 0, 1);
    CGContextFillRect(CGLayerGetContext(layer), CGRectMake(0, 0, 5, 8));
    memset(pixels, 0, sizeof(pixels));
    CGContextDrawLayerAtPoint(c, CGPointMake(2, 2), layer);
    at(3, 3), at(9, 3);
    CGContextDrawLayerInRect(c, CGRectMake(20, 20, 20, 16), layer);
    at(29, 30), at(31, 30);
    CGLayerRelease(layer);
    printf("\n");

    CFDictionaryRef d = CGPointCreateDictionaryRepresentation(CGPointMake(1.5, -2));
    CGPoint point = {9, 9};
    printf("point %d entries", (int)CFDictionaryGetCount(d));
    printf(" back %d %.1f %.1f", CGPointMakeWithDictionaryRepresentation(d, &point), point.x, point.y);
    CGSize extent = {9, 9};
    printf(" as a size %d %.1f %.1f", CGSizeMakeWithDictionaryRepresentation(d, &extent), extent.width, extent.height);
    CFRelease(d);
    d = CGSizeCreateDictionaryRepresentation(CGSizeMake(3, 4));
    printf(" size %d %.1f %.1f", CGSizeMakeWithDictionaryRepresentation(d, &extent), extent.width, extent.height);
    CFRelease(d);
    d = CGRectCreateDictionaryRepresentation(CGRectMake(1, 2, 3, 4));
    CGRect back = {{9, 9}, {9, 9}};
    printf(" rect %d entries %d", CGRectMakeWithDictionaryRepresentation(d, &back), (int)CFDictionaryGetCount(d));
    rect("", back);
    printf(" as a point %d %.1f %.1f NULL %d\n", CGPointMakeWithDictionaryRepresentation(d, &point), point.x, point.y, CGPointMakeWithDictionaryRepresentation(NULL, &point));
    CFRelease(d);
    return 0;
}
