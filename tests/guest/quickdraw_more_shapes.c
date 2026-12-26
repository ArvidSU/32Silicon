// sdk: 10.6
// The shape verbs of QuickDraw that the other quickdraw tests leave out: arcs, polygons, round rectangles and pattern fills.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "qd_check.h"

enum { W = 24, H = 16 };
static GWorldPtr gw;

static void clean(void)
{
    Rect all = {0, 0, H, W};
    qd_fore(0, 0, 0);
    qd_back(0xFFFF, 0xFFFF, 0xFFFF);
    PenNormal();
    EraseRect(&all);
}

static void black(void)
{
    Rect all = {0, 0, H, W};
    clean();
    PaintRect(&all);
}

static void show(const char *label) { qd_rows(label, gw, 0, 0, W, H); }

static PolyHandle triangle(void)
{
    PolyHandle poly = OpenPoly();
    MoveTo(3, 13);
    LineTo(12, 2);
    LineTo(21, 13);
    LineTo(3, 13);
    ClosePoly();
    return poly;
}

static void polygon(const char *label, PolyHandle poly)
{
    int n = ((*poly)->polySize - 10) / 4;
    printf("%s size %d box %d %d %d %d:", label, (*poly)->polySize, (*poly)->polyBBox.top, (*poly)->polyBBox.left, (*poly)->polyBBox.bottom, (*poly)->polyBBox.right);
    for (int k = 0; k < n; ++k) printf(" (%d %d)", (*poly)->polyPoints[k].v, (*poly)->polyPoints[k].h);
    printf("\n");
}

int main(void)
{
    gw = qd_world(W, H, 32);
    if (!gw) return 1;
    SetGWorld(gw, NULL);
    Rect r = {2, 2, 14, 22};
    Pattern stripes = {{0xCC, 0xCC, 0x33, 0x33, 0xCC, 0xCC, 0x33, 0x33}}, solid = {{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}};

    clean();
    FrameRoundRect(&r, 8, 6);
    show("FrameRoundRect 8 6");
    clean();
    PenSize(3, 2);
    FrameRoundRect(&r, 12, 12);
    show("FrameRoundRect pen 3 2");
    black();
    EraseRoundRect(&r, 8, 6);
    show("EraseRoundRect");
    clean();
    InvertRoundRect(&r, 40, 40);
    show("InvertRoundRect oval larger than the rectangle");
    clean();
    FillRoundRect(&r, 6, 6, &stripes);
    show("FillRoundRect");
    clean();
    FrameRoundRect(&r, 0, 0);
    show("FrameRoundRect 0 0");

    black();
    EraseArc(&r, 45, 90);
    show("EraseArc 45 90");
    clean();
    FillArc(&r, 0, -120, &stripes);
    show("FillArc 0 -120");
    clean();
    InvertArc(&r, 180, 400);
    show("InvertArc 180 400");
    clean();
    InvertArc(&r, 30, 0);
    show("InvertArc 30 0");

    PolyHandle poly = triangle();
    polygon("polygon", poly);
    black();
    ErasePoly(poly);
    show("ErasePoly");
    clean();
    FillPoly(poly, &stripes);
    show("FillPoly");
    clean();
    InvertPoly(poly);
    show("InvertPoly");
    Rect from = {0, 0, 16, 24}, to = {4, 6, 12, 18};
    MapPoly(poly, &from, &to);
    polygon("MapPoly", poly);
    KillPoly(poly);

    PixPatHandle colour = NewPixPat();
    RGBColor red = {0xFFFF, 0, 0};
    MakeRGBPat(colour, &red);
    clean();
    FillCRoundRect(&r, 8, 6, colour);
    show("FillCRoundRect");
    clean();
    FillCOval(&r, colour);
    show("FillCOval");
    clean();
    FillCArc(&r, 0, 180, colour);
    show("FillCArc");
    poly = triangle();
    clean();
    FillCPoly(poly, colour);
    show("FillCPoly");
    RgnHandle rgn = NewRgn(), hole = NewRgn();
    SetRectRgn(rgn, 2, 2, 20, 12);
    SetRectRgn(hole, 6, 4, 12, 9);
    DiffRgn(rgn, hole, rgn);
    clean();
    FillCRgn(rgn, colour);
    show("FillCRgn");
    PixPatHandle copy = NewPixPat();
    CopyPixPat(colour, copy);
    printf("CopyPixPat type %d same type %d\n", (*copy)->patType, (*copy)->patType == (*colour)->patType);
    DisposePixPat(colour);
    clean();
    FillCRgn(hole, copy);
    show("FillCRgn with the copy");
    DisposePixPat(copy);

    clean();
    StdArc(kQDGrafVerbPaint, &r, 90, 90);
    show("StdArc paint");
    clean();
    StdPoly(kQDGrafVerbFrame, poly);
    show("StdPoly frame");
    clean();
    BackPat(&stripes);
    StdPoly(kQDGrafVerbErase, poly);
    show("StdPoly erase with a background pattern");
    BackPat(&(Pattern){{0}});
    KillPoly(poly);
    clean();
    qd_fore(0, 0, 0xFFFF);
    qd_back(0xFFFF, 0xFFFF, 0);
    FillRoundRect(&r, 4, 4, &solid);
    FillArc(&r, 0, 90, &stripes);
    show("colours");
    clean();
    char text[] = "xHHHHx";
    MoveTo(2, 12);
    Point before, after;
    GetPen(&before);
    TextFont(kFontIDGeneva);
    TextSize(9);
    DrawText(text, 1, 2);
    GetPen(&after);
    printf("DrawText moved %d by the width %d\n", after.h > before.h && after.v == before.v, after.h - before.h == TextWidth(text, 1, 2));
    DisposeRgn(rgn);
    DisposeRgn(hole);
    DisposeGWorld(gw);
    return 0;
}
