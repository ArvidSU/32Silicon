// sdk: 10.6
// Shapes made of rectangles, combined in every way and turned into regions and back; slopes and angles.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

static OSStatus each(int message, HIShapeRef shape, const CGRect *r, void *info)
{
    if (message == kHIShapeEnumerateRect) printf(" %g,%g %gx%g", r->origin.x, r->origin.y, r->size.width, r->size.height);
    else printf(" (%d)", message);
    return noErr;
}
static void show(const char *label, HIShapeRef s)
{
    CGRect b = {{-1, -1}, {-1, -1}};
    printf("%s:", label);
    if (!s) {
        printf(" NULL\n");
        return;
    }
    HIShapeGetBounds(s, &b);
    printf(" empty %d rect %d bounds %g,%g %gx%g", HIShapeIsEmpty(s), HIShapeIsRectangular(s), b.origin.x, b.origin.y, b.size.width, b.size.height);
    OSStatus err = HIShapeEnumerate(s, kHIShapeParseFromTopLeft, each, NULL);
    printf(" err %d\n", (int)err);
}

int main(void)
{
    CGRect a = CGRectMake(0, 0, 20, 20), b = CGRectMake(10, 10, 20, 20), far = CGRectMake(100, 100, 5, 5);
    HIShapeRef one = HIShapeCreateWithRect(&a), two = HIShapeCreateWithRect(&b), none = HIShapeCreateEmpty();
    printf("types %d %d\n", CFGetTypeID(one) == HIShapeGetTypeID(), CFGetTypeID(none) == HIShapeGetTypeID());
    show("one", one);
    show("empty", none);
    show("copy", HIShapeCreateCopy(one));
    show("union", HIShapeCreateUnion(one, two));
    show("intersection", HIShapeCreateIntersection(one, two));
    show("difference", HIShapeCreateDifference(one, two));
    show("exclusive or", HIShapeCreateXor(one, two));
    show("with empty", HIShapeCreateUnion(one, none));
    HIMutableShapeRef m = HIShapeCreateMutable();
    show("mutable", m);
    printf("add %d\n", (int)HIShapeUnionWithRect(m, &a));
    printf("add %d\n", (int)HIShapeUnionWithRect(m, &far));
    show("two rectangles", m);
    printf("offset %d\n", (int)HIShapeOffset(m, 3, -2));
    show("moved", m);
    printf("offset %d\n", (int)HIShapeOffset(m, 0.5, 0.25));
    show("moved by parts", m);
    printf("inset %d\n", (int)HIShapeInset(m, 1, 1));
    show("inset", m);
    HIMutableShapeRef c = HIShapeCreateMutableCopy(one);
    printf("cut %d %d\n", (int)HIShapeDifference(c, two, c), (int)HIShapeIntersect(c, one, c));
    show("cut", c);
    CGPoint points[] = {{0, 0}, {19.5, 5}, {20, 5}, {15, 15}, {-1, 0}, {5, 19.9}};
    printf("contains");
    for (int k = 0; k < 6; ++k) printf(" %d", HIShapeContainsPoint(c, points + k));
    CGRect tries[] = {{{-5, -5}, {5, 5}}, {{-5, -5}, {6, 6}}, {{12, 12}, {3, 3}}, {{12, 5}, {30, 1}}, {{5, 5}, {0, 0}}};
    printf(" intersects");
    for (int k = 0; k < 5; ++k) printf(" %d", HIShapeIntersectsRect(c, tries + k));
    printf("\nset empty %d", (int)HIShapeSetEmpty(c));
    show("", c);
    CGRect fraction = CGRectMake(1.5, 2.25, 3.5, 4.5);
    show("fractions", HIShapeCreateWithRect(&fraction));
    CGRect negative = CGRectMake(10, 10, -5, -5);
    show("negative", HIShapeCreateWithRect(&negative));

    RgnHandle rgn = NewRgn();
    HIShapeRef l = HIShapeCreateDifference(one, two);
    printf("as a region %d", (int)HIShapeGetAsQDRgn(l, rgn));
    Rect r;
    GetRegionBounds(rgn, &r);
    printf(" bounds %d %d %d %d rectangular %d has %d %d\n", r.top, r.left, r.bottom, r.right, IsRegionRectangular(rgn), PtInRgn((Point){5, 15}, rgn), PtInRgn((Point){15, 15}, rgn));
    show("from a region", HIShapeCreateWithQDRgn(rgn));
    OpenRgn();
    SetRect(&r, 0, 0, 9, 9);
    FrameOval(&r);
    CloseRgn(rgn);
    show("from an oval", HIShapeCreateWithQDRgn(rgn));
    SetEmptyRgn(rgn);
    show("from an empty region", HIShapeCreateWithQDRgn(rgn));

    printf("slopes");
    for (int k = -400; k <= 400; k += 45) printf(" %d:%d", k, (int)SlopeFromAngle((short)k));
    for (int k = 1; k < 90; k += 11) printf(" %d:%d", k, (int)SlopeFromAngle((short)k));
    printf("\nangles");
    for (int k = -4; k <= 4; ++k) printf(" %d:%d", k, AngleFromSlope(k * 0x8000));
    static const Fixed slopes[] = {1, 100, 1000, 0x4000, 0x100000, 0x1000000, 0x7fffffff, (Fixed)0x80000000, -1000, -0x100000};
    for (int k = 0; k < 10; ++k) printf(" %d", AngleFromSlope(slopes[k]));
    Point p = {5, 9}, q = {2, 14};
    printf("\npoints %d %d %d\n", deltapoint(&p, &q), (int)DeltaPoint(p, q), (int)DeltaPoint(q, p));
    return 0;
}
