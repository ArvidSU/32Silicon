// sdk: 10.6
/* HIShapeSetQDClip: docs/specs/carbon-controls.md, "Amendment: HIShapeSetQDClip". Expected output
   written from the documentation only:
   - HIShape.h (10.6 SDK), HIShapeSetQDClip: "Given an HIShapeRef and a Quickdraw port, set the
     current clip in the port to the shape"; HIShapeGetAsQDRgn: "Changes a given Quickdraw region
     handle to have the same shape as a given HIShapeRef".
   - Inside Macintosh: Imaging With QuickDraw, ch. 2: a rectangle (top, left, bottom, right)
     contains the pixels h in [left, right), v in [top, bottom); drawing is clipped to the clip region (PaintRect).
   - Decisions of carbon-controls.md: the shape's coordinates are the port's local coordinates;
     the port need not be current and the current port does not change; NULL arguments are
     paramErr; the shape is neither retained nor released. */
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "qd_check.h"

static void clip_line(const char *label, CGrafPtr port)
{
    RgnHandle r = NewRgn();
    Rect b = {0, 0, 0, 0};
    GetPortClipRegion(port, r);
    GetRegionBounds(r, &b);
    printf("%s bounds %d %d %d %d rectangular %d\n", label, b.top, b.left, b.bottom, b.right,
           IsRegionRectangular(r));
    DisposeRgn(r);
}

static void paint(GWorldPtr gw)
{
    Rect all = {0, 0, 8, 8};
    qd_fill(gw, 0xFFFFFF);
    qd_fore(0, 0, 0);
    PaintRect(&all);
}

int main(void)
{
    GWorldPtr gw = qd_world(8, 8, 32), other = qd_world(8, 8, 32);
    if (!gw || !other) {
        printf("no gworld\n");
        return 0;
    }
    SetGWorld(gw, NULL);
    Rect wide = {-32768, -32768, 32767, 32767};
    ClipRect(&wide);

    CGRect r = CGRectMake(2, 3, 4, 5);
    HIShapeRef shape = HIShapeCreateWithRect(&r);
    printf("shape %d retain %ld\n", shape != NULL, shape ? (long)CFGetRetainCount(shape) : 0L);
    printf("set rect clip %d\n", (int)HIShapeSetQDClip(shape, gw));
    clip_line("rect clip", gw);
    paint(gw);
    qd_rows("rect", gw, 0, 2, 8, 6);
    printf("retain after %ld\n", shape ? (long)CFGetRetainCount(shape) : 0L);

    HIMutableShapeRef two = HIShapeCreateMutable();
    CGRect a = CGRectMake(0, 0, 2, 2), b = CGRectMake(4, 4, 2, 2);
    if (two) {
        HIShapeUnionWithRect(two, &a);
        HIShapeUnionWithRect(two, &b);
    }
    printf("set union clip %d\n", (int)HIShapeSetQDClip(two, gw));
    clip_line("union clip", gw);
    paint(gw);
    qd_rows("union", gw, 0, 0, 7, 7);

    ClipRect(&wide);
    printf("set other %d\n", (int)HIShapeSetQDClip(shape, other));
    CGrafPtr current = NULL;
    GetPort(&current);
    printf("current port unchanged %d\n", current == gw);
    clip_line("other clip", other);
    clip_line("current clip", gw);

    HIMutableShapeRef empty = HIShapeCreateMutable();
    printf("set empty %d\n", (int)HIShapeSetQDClip(empty, gw));
    printf("clip empty %d\n", IsPortClipRegionEmpty(gw));
    paint(gw);
    qd_rows("empty", gw, 0, 3, 8, 1);

    ClipRect(&wide);
    printf("null shape %d\n", (int)HIShapeSetQDClip(NULL, gw));
    printf("null port %d\n", (int)HIShapeSetQDClip(shape, NULL));
    clip_line("after errors", gw);

    if (shape) CFRelease(shape);
    if (two) CFRelease(two);
    if (empty) CFRelease(empty);
    printf("done\n");
    return 0;
}
