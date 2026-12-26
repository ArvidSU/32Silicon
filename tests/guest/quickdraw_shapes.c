// sdk: 10.6
/* QuickDraw phase 1: rectangles, patterns, ovals, rounded rectangles, wedges and polygons.
   docs/specs/quickdraw.md, "Phase 1". Expected output written from the documentation:
   - Inside Macintosh: Imaging With QuickDraw (1994), ch. 1 and ch. 3 "Lines and Shapes":
     bounding rectangles completely enclose the shapes they bound; FrameRect/FrameOval draw
     "just inside" the shape, "as wide as the pen width and as tall as the pen height";
     PaintRect paints the interior; InvertRect inverts (direct pixels: complement);
     EraseRect draws the background pattern in patCopy; FillRect draws the given pattern in
     patCopy (black pattern bits in the foreground colour, white in the background colour,
     Table 4-1 / PenMode); "all patterns are always drawn relative to the origin of the graphics
     port" (QuickdrawAPI.h QDSetPatternOrigin: a rect (3,3,8,8) shows the pattern's bottom-right
     5x5 part).
   - Arcs and wedges (FrameArc, PaintArc): 0 degrees at 12 o'clock, positive angles clockwise,
     angles relative to the bounding rectangle.
   - Polygons (OpenPoly, ClosePoly, FramePoly, PaintPoly, OffsetPoly, Polygon record): polySize
     is the record's size, polyPoints are the starting point and each point a line was drawn to;
     FramePoly's pen hangs below and right of the boundary, PaintPoly stays strictly inside.
   Oval, round-rect and wedge edge pixels are not documented, so only the bounding box, points
   well inside or outside, symmetry and frame thickness at the extreme points are checked. */
#include <Carbon/Carbon.h>
#include "qd_check.h"

static void shape_facts(const char *label, GWorldPtr gw, int w, int h)
{
    int top = h, left = w, bottom = -1, right = -1, asym = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (qd_rgb(gw, x, y) != 0) continue;
            if (y < top) top = y;
            if (x < left) left = x;
            if (y > bottom) bottom = y;
            if (x > right) right = x;
        }
    for (int y = top; y <= bottom; ++y)
        for (int x = left; x <= right; ++x) {
            int mx = left + right - x, my = top + bottom - y;
            if ((qd_rgb(gw, x, y) == 0) != (qd_rgb(gw, mx, y) == 0)) ++asym;
            if ((qd_rgb(gw, x, y) == 0) != (qd_rgb(gw, x, my) == 0)) ++asym;
        }
    printf("%s bbox %d %d %d %d asymmetric %d\n", label, top, left, bottom + 1, right + 1, asym);
}

static void points(const char *label, GWorldPtr gw, const short (*p)[2], int n)
{
    printf("%s", label);
    for (int k = 0; k < n; ++k) printf(" %c", qd_char(qd_rgb(gw, p[k][0], p[k][1])));
    printf("\n");
}

int main(void)
{
    GWorldPtr gw = qd_world(16, 12, 32);
    GWorldPtr big = qd_world(40, 30, 32);
    if (!gw || !big) {
        printf("no gworld\n");
        return 0;
    }
    SetGWorld(gw, NULL);
    Rect r;
    SetRect(&r, 0, 0, 16, 12);
    EraseRect(&r);

    SetRect(&r, 1, 1, 7, 5);
    FrameRect(&r);
    PenSize(2, 1);
    SetRect(&r, 9, 1, 15, 7);
    FrameRect(&r);
    PenNormal();
    SetRect(&r, 1, 7, 4, 10);
    PaintRect(&r);
    SetRect(&r, 2, 8, 6, 11);
    InvertRect(&r);
    qd_back(0xFFFF, 0, 0);
    SetRect(&r, 9, 9, 15, 11);
    EraseRect(&r);
    qd_back(0xFFFF, 0xFFFF, 0xFFFF);
    Pattern diagonal = {{0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01}};
    SetRect(&r, 8, 7, 16, 9);
    FillRect(&r, &diagonal);
    qd_rows("rects", gw, 0, 0, 16, 12);

    SetRect(&r, 0, 0, 16, 12);
    EraseRect(&r);
    Pattern stripes = {{0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0}};
    PenPat(&stripes);
    SetRect(&r, 2, 0, 14, 2);
    PaintRect(&r);
    PenNormal();
    BackPat(&diagonal);
    SetRect(&r, 3, 3, 8, 8);
    EraseRect(&r);
    qd_fore(0, 0, 0xFFFF);
    qd_back(0xFFFF, 0, 0);
    SetRect(&r, 9, 3, 13, 5);
    FillRect(&r, &stripes);
    qd_fore(0, 0, 0);
    qd_back(0xFFFF, 0xFFFF, 0xFFFF);
    Pattern white = {{0, 0, 0, 0, 0, 0, 0, 0}};
    BackPat(&white);
    qd_rows("patterns", gw, 0, 0, 16, 8);

    SetGWorld(big, NULL);
    Rect all, oval;
    SetRect(&all, 0, 0, 40, 30);
    SetRect(&oval, 4, 2, 36, 22);
    static const short oval_points[][2] = {{20, 12}, {4, 2}, {35, 2}, {4, 21}, {35, 21}, {5, 3}};
    EraseRect(&all);
    PaintOval(&oval);
    shape_facts("PaintOval", big, 40, 30);
    points("PaintOval centre and corners", big, oval_points, 6);

    EraseRect(&all);
    PenSize(3, 2);
    FrameOval(&oval);
    PenNormal();
    shape_facts("FrameOval", big, 40, 30);
    static const short frame_points[][2] = {{20, 12}, {4, 11}, {6, 11}, {7, 11}, {35, 12}, {33, 12}, {32, 12},
                                            {19, 2}, {19, 3}, {19, 4}, {20, 21}, {20, 20}, {20, 19}};
    points("FrameOval centre, left run, right run, top run, bottom run", big, frame_points, 13);

    EraseRect(&all);
    PaintRoundRect(&oval, 12, 8);
    shape_facts("PaintRoundRect", big, 40, 30);
    static const short round_points[][2] = {{20, 2}, {4, 12}, {35, 12}, {20, 21}, {4, 2}, {5, 2}, {35, 21}, {34, 21}};
    points("PaintRoundRect edges and corners", big, round_points, 8);

    static const short quadrants[][2] = {{28, 6}, {28, 17}, {12, 17}, {12, 6}};
    EraseRect(&all);
    PaintArc(&oval, 0, 90);
    points("PaintArc 0 90 quadrants ur lr ll ul", big, quadrants, 4);
    EraseRect(&all);
    PaintArc(&oval, 180, -90);
    points("PaintArc 180 -90 quadrants ur lr ll ul", big, quadrants, 4);
    EraseRect(&all);
    PaintArc(&oval, -90, 180);
    points("PaintArc -90 180 quadrants ur lr ll ul", big, quadrants, 4);

    qd_fill(big, 0);
    EraseOval(&oval);
    points("EraseOval on black centre and corners", big, oval_points, 6);
    InvertOval(&oval);
    points("InvertOval after it", big, oval_points, 6);
    EraseRect(&all);
    Pattern black = {{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}};
    FillOval(&oval, &black);
    shape_facts("FillOval black", big, 40, 30);

    PolyHandle poly = OpenPoly();
    MoveTo(4, 20);
    LineTo(20, 2);
    LineTo(36, 20);
    LineTo(4, 20);
    ClosePoly();
    if (!qd_valid(poly)) {
        printf("no polygon\n");
        return 0;
    }
    PolyPtr p = *poly;
    printf("polygon size %d handle %ld bbox %d %d %d %d points", p->polySize, (long)GetHandleSize((Handle)poly),
           p->polyBBox.top, p->polyBBox.left, p->polyBBox.bottom, p->polyBBox.right);
    int count = (p->polySize - 10) / 4;
    for (int k = 0; k < count && k < 8; ++k) printf(" %d,%d", p->polyPoints[k].h, p->polyPoints[k].v);
    printf("\n");
    static const short poly_points[][2] = {{20, 14}, {6, 4}, {34, 4}, {20, 20}, {36, 20}};
    EraseRect(&all);
    PaintPoly(poly);
    int outside = 0;
    for (int y = 0; y < 30; ++y)
        for (int x = 0; x < 40; ++x)
            if (qd_rgb(big, x, y) == 0 && (y < 2 || y >= 20 || x < 4 || x >= 36)) ++outside;
    printf("PaintPoly pixels outside polyBBox %d\n", outside);
    points("PaintPoly inside, outside, below, right", big, poly_points, 5);
    EraseRect(&all);
    FramePoly(poly);
    points("FramePoly inside, outside, below, right", big, poly_points, 5);
    OffsetPoly(poly, 1, 2);
    p = *poly;
    printf("offset bbox %d %d %d %d first %d,%d\n", p->polyBBox.top, p->polyBBox.left, p->polyBBox.bottom,
           p->polyBBox.right, p->polyPoints[0].h, p->polyPoints[0].v);
    KillPoly(poly);
    return 0;
}
