// sdk: 10.6
// Rectangles, affine transforms and paths of Core Graphics.
#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>

static double near0(double v) { return fabs(v) < 0.0005 ? 0 : v; }

static void rect(const char *label, CGRect r)
{
    if (CGRectIsNull(r)) printf("%s null\n", label);
    else if (CGRectIsInfinite(r)) printf("%s infinite\n", label);
    else printf("%s %.3f %.3f %.3f %.3f\n", label, near0(r.origin.x), near0(r.origin.y), near0(r.size.width), near0(r.size.height));
}

static void matrix(const char *label, CGAffineTransform m)
{
    printf("%s %.4f %.4f %.4f %.4f %.4f %.4f\n", label, near0(m.a), near0(m.b), near0(m.c), near0(m.d), near0(m.tx), near0(m.ty));
}

static void rects(void)
{
    CGRect a = CGRectMake(10, 20, 30, 40), b = CGRectMake(25, 50, 100, 5), upside = CGRectMake(40, 60, -30, -40);
    printf("edges %g %g %g %g %g %g\n", CGRectGetMinX(a), CGRectGetMidX(a), CGRectGetMaxX(a), CGRectGetMinY(a), CGRectGetMidY(a), CGRectGetMaxY(a));
    printf("size %g %g\n", CGRectGetWidth(a), CGRectGetHeight(a));
    printf("upside down %g %g %g %g %g %g size %g %g\n", CGRectGetMinX(upside), CGRectGetMidX(upside), CGRectGetMaxX(upside),
           CGRectGetMinY(upside), CGRectGetMidY(upside), CGRectGetMaxY(upside), CGRectGetWidth(upside), CGRectGetHeight(upside));
    rect("standard", CGRectStandardize(upside));
    printf("equal %d %d\n", CGRectEqualToRect(a, upside), CGRectEqualToRect(a, b));
    rect("inset", CGRectInset(a, 5, -5));
    rect("inset too far", CGRectInset(a, 16, 0));
    rect("inset to a line", CGRectInset(a, 15, 0));
    rect("inset of upside down", CGRectInset(upside, 1, 2));
    rect("inset of null", CGRectInset(CGRectNull, 1, 2));
    rect("offset", CGRectOffset(a, -10.5, 3));
    rect("offset of upside down", CGRectOffset(upside, 1, 1));
    rect("offset of null", CGRectOffset(CGRectNull, 1, 1));
    rect("integral", CGRectIntegral(CGRectMake(1.5, -1.5, 2.2, 2.2)));
    rect("integral of upside down", CGRectIntegral(CGRectMake(1.5, 1.5, -2.2, -2.2)));
    rect("integral of null", CGRectIntegral(CGRectNull));
    rect("union", CGRectUnion(a, b));
    rect("union with null", CGRectUnion(a, CGRectNull));
    rect("union with empty", CGRectUnion(a, CGRectMake(0, 0, 0, 0)));
    rect("union of upside down", CGRectUnion(upside, b));
    rect("intersection", CGRectIntersection(a, b));
    rect("no intersection", CGRectIntersection(a, CGRectMake(100, 100, 1, 1)));
    rect("touching", CGRectIntersection(a, CGRectMake(40, 20, 5, 5)));
    printf("intersects %d %d touching %d empty %d null %d infinite %d\n", CGRectIntersectsRect(a, b), CGRectIntersectsRect(a, CGRectMake(100, 100, 1, 1)),
           CGRectIntersectsRect(a, CGRectMake(40, 20, 5, 5)), CGRectIntersectsRect(a, CGRectMake(20, 30, 0, 0)),
           CGRectIntersectsRect(a, CGRectNull), CGRectIntersectsRect(a, CGRectInfinite));
    printf("empty %d %d %d %d %d\n", CGRectIsEmpty(a), CGRectIsEmpty(CGRectMake(1, 1, 0, 5)), CGRectIsEmpty(CGRectNull), CGRectIsEmpty(upside),
           CGRectIsEmpty(CGRectInfinite));
    printf("contains %d %d %d rect %d %d\n", CGRectContainsPoint(a, CGPointMake(10, 20)), CGRectContainsPoint(a, CGPointMake(40, 30)),
           CGRectContainsPoint(upside, CGPointMake(39, 59)), CGRectContainsRect(a, CGRectMake(10, 20, 30, 40)), CGRectContainsRect(a, b));
    CGRect slice, rest;
    CGRectDivide(a, &slice, &rest, 12, CGRectMaxXEdge);
    rect("slice", slice);
    rect("rest", rest);
    CGRectDivide(a, &slice, &rest, 100, CGRectMinYEdge);
    rect("slice of everything", slice);
    rect("nothing left", rest);
    printf("zero %d %d %d\n", CGPointEqualToPoint(CGPointZero, CGPointMake(0, 0)), CGSizeEqualToSize(CGSizeZero, CGSizeMake(0, 0)),
           CGRectEqualToRect(CGRectZero, CGRectMake(0, 0, 0, 0)));
    printf("sizes equal %d %d\n", CGSizeEqualToSize(CGSizeMake(1, 2), CGSizeMake(1, 2)), CGSizeEqualToSize(CGSizeMake(1, 2), CGSizeMake(2, 1)));
    printf("infinite %d null %d\n", CGRectIsInfinite(CGRectInfinite), CGRectIsNull(CGRectNull));
    rect("infinite with infinite", CGRectIntersection(CGRectInfinite, CGRectInfinite));
    rect("infinite with a rectangle", CGRectIntersection(CGRectInfinite, a));
    rect("moved infinite", CGRectOffset(CGRectInfinite, 1, 1));
    rect("union with infinite", CGRectUnion(CGRectInfinite, a));

    CFDictionaryRef d = CGSizeCreateDictionaryRepresentation(CGSizeMake(3.5, 4));
    CGSize size = {9, 9};
    printf("size from a dictionary %d", CGSizeMakeWithDictionaryRepresentation(d, &size));
    printf(" %g %g\n", size.width, size.height);
    CGRect made = CGRectMake(9, 9, 9, 9);
    printf("rectangle from a size %d\n", CGRectMakeWithDictionaryRepresentation(d, &made));
    CFRelease(d);
    d = CGRectCreateDictionaryRepresentation(a);
    printf("rectangle from a dictionary %d", CGRectMakeWithDictionaryRepresentation(d, &made));
    rect("", made);
    size = CGSizeMake(9, 9);
    printf("size from a rectangle %d", CGSizeMakeWithDictionaryRepresentation(d, &size));
    printf(" %g %g\n", size.width, size.height);
    CFRelease(d);
}

static void transforms(void)
{
    CGAffineTransform turn = CGAffineTransformMakeRotation((CGFloat)M_PI / 6), scale = CGAffineTransformMakeScale(2, 3), move = CGAffineTransformMakeTranslation(5, 7);
    matrix("rotation", turn);
    matrix("concat", CGAffineTransformConcat(turn, move));
    matrix("concat the other way", CGAffineTransformConcat(move, turn));
    matrix("rotate", CGAffineTransformRotate(scale, (CGFloat)M_PI / 2));
    matrix("scale", CGAffineTransformScale(CGAffineTransformConcat(turn, move), 2, 4));
    matrix("translate", CGAffineTransformTranslate(scale, 10, 20));
    CGAffineTransform all = CGAffineTransformConcat(CGAffineTransformConcat(scale, turn), move);
    matrix("invert", CGAffineTransformInvert(all));
    matrix("there and back", CGAffineTransformConcat(all, CGAffineTransformInvert(all)));
    matrix("invert of flat", CGAffineTransformInvert(CGAffineTransformMakeScale(0, 1)));
    printf("identity %d %d %d\n", CGAffineTransformIsIdentity(CGAffineTransformIdentity), CGAffineTransformIsIdentity(CGAffineTransformMakeScale(1, 1)),
           CGAffineTransformIsIdentity(move));
    printf("equal %d %d\n", CGAffineTransformEqualToTransform(move, CGAffineTransformMakeTranslation(5, 7)), CGAffineTransformEqualToTransform(move, scale));
    rect("rectangle", CGRectApplyAffineTransform(CGRectMake(1, 2, 3, 4), all));
    rect("mirrored", CGRectApplyAffineTransform(CGRectMake(1, 2, 3, 4), CGAffineTransformMakeScale(-1, -2)));
    rect("null rectangle", CGRectApplyAffineTransform(CGRectNull, all));
    CGPoint p = CGPointApplyAffineTransform(CGPointMake(1, 1), all);
    CGSize s = CGSizeApplyAffineTransform(CGSizeMake(1, 1), all);
    printf("point %.4f %.4f size %.4f %.4f\n", p.x, p.y, s.width, s.height);
}

static void element(void *info, const CGPathElement *e)
{
    static const char names[] = "MLQCZ";
    static const int counts[] = {1, 1, 2, 3, 0};
    printf(" %c", names[e->type]);
    for (int k = 0; k < counts[e->type]; ++k) printf("%s%.2f,%.2f", k ? " " : "", near0(e->points[k].x), near0(e->points[k].y));
    ++*(int *)info;
}

static void path(const char *label, CGPathRef p)
{
    int n = 0;
    printf("%s:", label);
    CGPathApply(p, &n, element);
    CGPoint at = CGPathGetCurrentPoint(p);
    printf(" (%d) at %.2f,%.2f", n, near0(at.x), near0(at.y));
    rect(" box", CGPathGetBoundingBox(p));
}

static void paths(void)
{
    CGMutablePathRef p = CGPathCreateMutable();
    CGPathAddArc(p, NULL, 10, 10, 5, 0, (CGFloat)M_PI / 2, false);
    path("arc", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 0, 0);
    CGPathAddArc(p, NULL, 10, 10, 5, 0, (CGFloat)M_PI / 2, true);
    path("arc clockwise", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPathAddArc(p, NULL, 0, 0, 5, 0, (CGFloat)(2 * M_PI), false);
    path("circle", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPathAddArc(p, NULL, 0, 0, 5, 0, (CGFloat)(5 * M_PI), false);
    path("more than a circle", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPathAddArc(p, NULL, 3, 4, 0, 0, 1, false);
    path("no radius", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 0, 0);
    CGPathAddArcToPoint(p, NULL, 10, 0, 10, 10, 4);
    path("corner", p);
    CGPathAddArcToPoint(p, NULL, 10, 20, 10, 30, 4);
    path("straight corner", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGAffineTransform wide = CGAffineTransformMakeScale(2, 1);
    CGPathAddEllipseInRect(p, &wide, CGRectMake(0, 0, 10, 20));
    path("ellipse", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPathAddRect(p, NULL, CGRectMake(1, 2, 3, 4));
    CGMutablePathRef copy = CGPathCreateMutableCopy(p);
    printf("copy equal %d", CGPathEqualToPath(p, copy));
    CGPathAddPath(copy, &wide, p);
    printf(" after adding %d\n", CGPathEqualToPath(p, copy));
    path("added", copy);
    printf("contains %d %d even odd %d empty %d\n", CGPathContainsPoint(copy, NULL, CGPointMake(2, 3), false), CGPathContainsPoint(copy, NULL, CGPointMake(20, 3), false),
           CGPathContainsPoint(copy, NULL, CGPointMake(3, 3), true), CGPathIsEmpty(copy));
    CGPathRelease(copy);
    CGPathCloseSubpath(p);
    CGPathAddLineToPoint(p, NULL, 9, 9);
    path("line after closing", p);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPathAddPath(p, NULL, NULL);
    printf("empty %d rectangle %d\n", CGPathIsEmpty(p), CGPathIsRect(p, NULL));
    rect("box of nothing", CGPathGetBoundingBox(p));
    CGPathRelease(p);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    rects();
    transforms();
    paths();
    return 0;
}
