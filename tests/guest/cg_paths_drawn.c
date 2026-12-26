// sdk: 10.6
// Paths built in a context: what is asked about them, line styles, clips, text drawn with glyphs and the older state setters.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

extern void CGContextResetClip(CGContextRef);

enum { SIDE = 40 };
static unsigned char pixels[SIDE * SIDE * 4];
static CGContextRef c;

static double near0(double v) { return fabs(v) < 0.0005 ? 0 : v; }
static void rect(const char *label, CGRect r) { printf("%s %.2f %.2f %.2f %.2f\n", label, near0(r.origin.x), near0(r.origin.y), near0(r.size.width), near0(r.size.height)); }
static void clean(void) { memset(pixels, 0, sizeof(pixels)); }
static int covered(int channel, int over)
{
    int n = 0;
    for (int k = 0; k < SIDE * SIDE; ++k) n += pixels[4 * k + channel] > over;
    return n;
}
static void at(int x, int y)
{
    const unsigned char *p = pixels + (SIDE - 1 - y) * SIDE * 4 + x * 4;
    printf(" (%d %d) %d,%d,%d,%d", x, y, p[0], p[1], p[2], p[3]);
}
static void element(void *info, const CGPathElement *e)
{
    static const int points[] = {1, 1, 2, 3, 0};
    ++*(int *)info;
    printf(" %c", "MLQCX"[e->type]);
    for (int k = 0; k < points[e->type]; ++k) printf(" %.1f,%.1f", near0(e->points[k].x), near0(e->points[k].y));
}
static void path(const char *label)
{
    printf("%s empty %d", label, CGContextIsPathEmpty(c));
    if (!CGContextIsPathEmpty(c)) {
        CGPoint p = CGContextGetPathCurrentPoint(c);
        CGRect b = CGContextGetPathBoundingBox(c);
        printf(" at %.2f %.2f box %.2f %.2f %.2f %.2f", near0(p.x), near0(p.y), near0(b.origin.x), near0(b.origin.y), near0(b.size.width), near0(b.size.height));
    }
    CGPathRef copy = CGContextCopyPath(c);
    int n = 0;
    printf(":");
    if (copy) CGPathApply(copy, &n, element);
    printf(" elements %d\n", n);
    CGPathRelease(copy);
}

int main(void)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    c = CGBitmapContextCreate(pixels, SIDE, SIDE, 8, SIDE * 4, rgb, kCGImageAlphaPremultipliedLast);
    printf("context: type %d bits %d per pixel %d alpha %d info %x space %d\n", CFGetTypeID(c) == CGContextGetTypeID(), (int)CGBitmapContextGetBitsPerComponent(c), (int)CGBitmapContextGetBitsPerPixel(c),
           CGBitmapContextGetAlphaInfo(c), CGBitmapContextGetBitmapInfo(c), CGColorSpaceGetModel(CGBitmapContextGetColorSpace(c)));

    path("nothing");
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 5, 5);
    path("moved");
    CGContextAddLineToPoint(c, 25, 5);
    CGContextAddQuadCurveToPoint(c, 35, 5, 35, 15);
    CGContextAddCurveToPoint(c, 35, 25, 30, 30, 20, 30);
    path("line and curves");
    printf("contains %d %d %d\n", CGContextPathContainsPoint(c, CGPointMake(20, 15), kCGPathFill), CGContextPathContainsPoint(c, CGPointMake(6, 28), kCGPathFill), CGContextPathContainsPoint(c, CGPointMake(15, 5), kCGPathStroke));
    CGContextClosePath(c);
    path("closed");
    CGContextBeginPath(c);
    path("begun again");
    CGContextAddArc(c, 20, 20, 10, 0, (CGFloat)M_PI / 2, 0);
    path("arc");
    CGContextBeginPath(c);
    CGContextAddArc(c, 20, 20, 10, 0, (CGFloat)M_PI / 2, 1);
    path("clockwise arc");
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 5, 5);
    CGContextAddArcToPoint(c, 30, 5, 30, 30, 10);
    path("arc to a point");
    CGContextBeginPath(c);
    CGContextTranslateCTM(c, 10, 0);
    CGContextMoveToPoint(c, 1, 1);
    CGContextTranslateCTM(c, -10, 0);
    CGContextAddLineToPoint(c, 1, 2);
    path("points move with the matrix");
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 5, 20);
    CGContextAddLineToPoint(c, 25, 20);
    CGContextSetLineWidth(c, 4);
    CGContextReplacePathWithStrokedPath(c);
    rect("stroked path", CGContextGetPathBoundingBox(c));
    printf("contains %d %d\n", CGContextPathContainsPoint(c, CGPointMake(15, 21), kCGPathFill), CGContextPathContainsPoint(c, CGPointMake(15, 23), kCGPathFill));

    CGContextBeginPath(c);
    CGContextSetRGBStrokeColor(c, 1, 0, 0, 1);
    CGContextSetLineCap(c, kCGLineCapSquare);
    CGContextMoveToPoint(c, 10, 20);
    CGContextAddLineToPoint(c, 20, 20);
    clean();
    CGContextStrokePath(c);
    printf("square cap covers %d", covered(3, 127));
    path(", then");
    CGContextSetLineCap(c, kCGLineCapButt);
    CGFloat dash[] = {2, 4};
    CGContextSetLineDash(c, 0, dash, 2);
    CGPoint segments[] = {{0, 10}, {36, 10}, {0, 30}, {18, 30}};
    clean();
    CGContextStrokeLineSegments(c, segments, 4);
    printf("dashes cover %d", covered(3, 127));
    at(0, 10);
    at(3, 10);
    at(6, 10);
    at(20, 30);
    CGContextSetLineDash(c, 2, dash, 2);
    clean();
    CGContextStrokeLineSegments(c, segments, 2);
    printf("\nphase covers %d", covered(3, 127));
    at(0, 10);
    at(4, 10);
    CGContextSetLineDash(c, 0, NULL, 0);
    static const char *joins[] = {"miter", "round", "bevel"};
    for (int j = 0; j < 3; ++j) {
        CGContextSetLineJoin(c, (CGLineJoin)j);
        CGContextSetLineWidth(c, 8);
        CGContextMoveToPoint(c, 10, 5);
        CGContextAddLineToPoint(c, 10, 30);
        CGContextAddLineToPoint(c, 35, 30);
        clean();
        CGContextStrokePath(c);
        printf("\n%s", joins[j]);
        at(6, 33);
        at(7, 32);
        at(8, 31);
    }
    CGContextSetLineJoin(c, kCGLineJoinMiter);
    CGContextSetMiterLimit(c, 1);
    CGContextMoveToPoint(c, 10, 5);
    CGContextAddLineToPoint(c, 10, 30);
    CGContextAddLineToPoint(c, 35, 30);
    clean();
    CGContextStrokePath(c);
    printf("\nmiter limit 1");
    at(6, 33);
    CGContextSetMiterLimit(c, 10);
    printf("\n");

    CGContextSetRGBFillColor(c, 0, 1, 0, 1);
    clean();
    CGRect rects[] = {{{2, 2}, {5, 5}}, {{10, 10}, {4, 6}}};
    CGContextFillRects(c, rects, 2);
    printf("FillRects %d\n", covered(1, 127));
    clean();
    CGContextFillEllipseInRect(c, CGRectMake(5, 5, 20, 20));
    printf("FillEllipseInRect near %d", covered(1, 127) / 10);
    at(15, 15);
    at(5, 5);
    clean();
    CGContextSetLineWidth(c, 2);
    CGContextStrokeEllipseInRect(c, CGRectMake(5, 5, 20, 20));
    printf("\nStrokeEllipseInRect");
    at(15, 15);
    at(15, 25);
    at(15, 24);
    clean();
    CGContextStrokeRectWithWidth(c, CGRectMake(5, 5, 20, 20), 4);
    printf("\nStrokeRectWithWidth %d", covered(0, 127));
    at(3, 3);
    at(6, 15);
    at(7, 15);
    clean();
    CGContextAddRect(c, CGRectMake(5, 5, 10, 10));
    CGContextDrawPath(c, kCGPathFillStroke);
    printf("\nDrawPath");
    at(10, 10);
    at(4, 10);
    at(5, 5);
    CGContextSaveGState(c);
    CGContextClipToRects(c, rects, 2);
    clean();
    CGContextFillRect(c, CGRectMake(0, 0, SIDE, SIDE));
    printf("\nClipToRects %d", covered(1, 127));
    rect(" box", CGContextGetClipBoundingBox(c));
    CGContextResetClip(c);
    clean();
    CGContextFillRect(c, CGRectMake(0, 0, SIDE, SIDE));
    printf("ResetClip %d\n", covered(1, 127));
    CGContextRestoreGState(c);

    clean();
    CGContextSetCMYKFillColor(c, 0, 0, 0, 1, 1);
    CGContextFillRect(c, CGRectMake(0, 0, 5, 5));
    CGContextSetCMYKFillColor(c, 0, 0, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(10, 0, 5, 5));
    CGContextSetCMYKStrokeColor(c, 0, 0, 0, 0, 0.5);
    CGContextSetLineWidth(c, 4);
    CGPoint line[] = {{20, 2}, {30, 2}};
    CGContextStrokeLineSegments(c, line, 2);
    printf("cmyk black is dark %d", pixels[(SIDE - 1 - 2) * SIDE * 4 + 2 * 4] < 80);
    at(12, 2);
    at(25, 2);
    printf("\n");

    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextSetShadow(c, CGSizeMake(10, 0), 0);
    clean();
    CGContextFillRect(c, CGRectMake(5, 5, 5, 5));
    printf("shadow");
    at(7, 7);
    at(17, 7);
    CGFloat blue[] = {0, 0, 1, 1};
    CGColorRef colour = CGColorCreate(rgb, blue);
    CGContextSetShadowWithColor(c, CGSizeMake(0, 10), 0, colour);
    clean();
    CGContextFillRect(c, CGRectMake(5, 5, 5, 5));
    printf(" coloured");
    at(7, 17);
    CGContextSetShadowWithColor(c, CGSizeMake(0, 10), 0, NULL);
    clean();
    CGContextFillRect(c, CGRectMake(5, 5, 5, 5));
    printf(" none %d\n", covered(3, 0));
    CGColorRelease(colour);

    CGContextSetFlatness(c, 1);
    CGContextSetRenderingIntent(c, kCGRenderingIntentPerceptual);
    CGContextSetAllowsFontSmoothing(c, false);
    CGContextSetShouldSmoothFonts(c, false);
    CGAffineTransform m = CGContextGetTextMatrix(c);
    printf("text matrix %.1f %.1f %.1f %.1f %.1f %.1f", m.a, m.b, m.c, m.d, m.tx, m.ty);
    CGContextSetTextMatrix(c, CGAffineTransformMake(1, 0, 0, 2, 3, 4));
    m = CGContextGetTextMatrix(c);
    printf(" set %.1f %.1f %.1f %.1f %.1f %.1f\n", m.a, m.b, m.c, m.d, m.tx, m.ty);
    CGContextSetTextMatrix(c, CGAffineTransformIdentity);
    CGFontRef font = CGFontCreateWithFontName(CFSTR("Helvetica"));
    CGContextSetFont(c, font);
    CGContextSetFontSize(c, 20);
    CGGlyph glyphs[] = {CGFontGetGlyphWithGlyphName(font, CFSTR("I")), CGFontGetGlyphWithGlyphName(font, CFSTR("H"))};
    CGPoint positions[] = {{0, 0}, {15, 0}};
    CGContextSetTextPosition(c, 5, 5);
    clean();
    CGContextShowGlyphs(c, glyphs, 2);
    CGPoint pen = CGContextGetTextPosition(c);
    printf("ShowGlyphs draws %d pen %.1f %.1f\n", covered(0, 127) > 20, pen.x, pen.y);
    CGContextSetTextPosition(c, 5, 5);
    clean();
    CGContextShowGlyphsAtPositions(c, glyphs, positions, 2);
    pen = CGContextGetTextPosition(c);
    printf("ShowGlyphsAtPositions draws %d pen %.1f %.1f", covered(0, 127) > 20, pen.x, pen.y);
    CGContextSelectFont(c, "Helvetica", 20, kCGEncodingMacRoman);
    CGContextSetTextPosition(c, 5, 5);
    clean();
    CGContextShowText(c, "IH", 2);
    pen = CGContextGetTextPosition(c);
    printf("\nShowText draws %d pen %.1f %.1f\n", covered(0, 127) > 20, pen.x, pen.y);
    CGFontRelease(font);
    CGColorSpaceRelease(rgb);
    CGContextRelease(c);
    return 0;
}
