// sdk: 10.6
/* QuickDraw phase 2: regions in full and clipping. docs/specs/quickdraw.md, "Phase 2".
   Expected output written from the documentation:
   - Inside Macintosh: Imaging With QuickDraw (1994), ch. 2 "Region" (rgnSize is 10 for
     rectangular and empty regions, rgnBBox encloses the region), ClipRect, PortSize ("all
     drawing occurs only in the intersection of the boundary rectangle and the port rectangle,
     after being cropped to the visible region and the clipping region"), BitMapToRegion
     (pixmapTooDeepErr -148 for deeper pixel maps).
   - ch. 3 "Creating and Managing Regions": OpenRgn/CloseRgn (framed shapes and closed line
     loops form the outline), Union/Sect/Diff/XorRgn, OffsetRgn, InsetRgn (moves every boundary
     point inward; on a rectangle it is InsetRect), MapRgn, EqualRgn, EmptyRgn, SetEmptyRgn,
     PtInRgn (the pixel below and right of the point), RectInRgn (may answer from the bounding
     box, so only clear cases are checked), FrameRgn (built from CopyRgn, InsetRgn and DiffRgn,
     so it is the region minus the region inset by the pen size), PaintRgn, EraseRgn,
     InvertRgn, FillRgn.
   - QuickdrawAPI.h: RgnToHandle/HandleToRgn, QDRegionToRects (messages Init, Parse,
     Terminate), IsPortClipRegionEmpty, SectRegionWithPortClipRegion; MacMemory.h HandToHand
     copies a handle's contents, so a copied region handle is the same region. */
#include <Carbon/Carbon.h>
#include "qd_check.h"

static unsigned short rgn_size(RgnHandle rgn) { return *(unsigned short *)*(Handle)rgn; }

static void facts(const char *label, RgnHandle rgn)
{
    Rect b = {0, 0, 0, 0};
    if (!qd_valid(rgn)) {
        printf("%s null\n", label);
        return;
    }
    GetRegionBounds(rgn, &b);
    printf("%s bbox %d %d %d %d rect %d empty %d\n", label, b.top, b.left, b.bottom, b.right,
           IsRegionRectangular(rgn), EmptyRgn(rgn));
}

static void pts(const char *label, RgnHandle rgn, const short (*p)[2], int n)
{
    printf("%s", label);
    for (int k = 0; k < n; ++k) {
        Point pt;
        pt.h = p[k][0];
        pt.v = p[k][1];
        printf(" %d", PtInRgn(pt, rgn));
    }
    printf("\n");
}

static RgnHandle rect_rgn(short l, short t, short r, short b)
{
    RgnHandle rgn = NewRgn();
    SetRectRgn(rgn, l, t, r, b);
    return rgn;
}

static OSStatus print_rect(UInt16 message, RgnHandle rgn, const Rect *r, void *data)
{
    (void)rgn;
    (void)data;
    if (message == kQDRegionToRectsMsgInit) printf("rects init\n");
    else if (message == kQDRegionToRectsMsgParse) printf("rects parse %d %d %d %d\n", r->top, r->left, r->bottom, r->right);
    else if (message == kQDRegionToRectsMsgTerminate) printf("rects terminate\n");
    return noErr;
}

int main(void)
{
    GWorldPtr gw = qd_world(16, 12, 32);
    if (!gw) {
        printf("no gworld\n");
        return 0;
    }
    SetGWorld(gw, NULL);
    Rect all, r;
    SetRect(&all, 0, 0, 16, 12);
    EraseRect(&all);

    RgnHandle rgn = NewRgn();
    facts("new", rgn);
    OpenRgn();
    SetRect(&r, 1, 1, 6, 5);
    FrameRect(&r);
    CloseRgn(rgn);
    facts("one framed rect", rgn);
    printf("region size %d handle %ld\n", rgn_size(rgn), (long)GetHandleSize((Handle)rgn));
    OpenRgn();
    SetRect(&r, 1, 1, 4, 4);
    FrameRect(&r);
    SetRect(&r, 6, 2, 9, 5);
    FrameRect(&r);
    CloseRgn(rgn);
    facts("two framed rects", rgn);
    printf("bigger than 10 %d, size is the handle size %d\n", rgn_size(rgn) > 10,
           (long)rgn_size(rgn) == (long)GetHandleSize((Handle)rgn));
    static const short two[][2] = {{1, 1}, {3, 3}, {5, 3}, {6, 2}, {8, 4}, {9, 4}};
    pts("two framed rects at", rgn, two, 6);
    OpenRgn();
    MoveTo(10, 1);
    LineTo(14, 1);
    LineTo(14, 5);
    LineTo(10, 5);
    LineTo(10, 1);
    CloseRgn(rgn);
    facts("line loop", rgn);
    qd_rows("unchanged by the open region", gw, 0, 1, 16, 1);

    RgnHandle a = rect_rgn(0, 0, 8, 8), b = rect_rgn(4, 4, 12, 12), d = NewRgn();
    static const short probe[][2] = {{2, 2}, {6, 6}, {10, 10}, {10, 2}, {2, 10}, {6, 2}};
    UnionRgn(a, b, d);
    facts("union", d);
    pts("union at", d, probe, 6);
    SectRgn(a, b, d);
    facts("sect", d);
    DiffRgn(a, b, d);
    facts("diff", d);
    pts("diff at", d, probe, 6);
    XorRgn(a, b, d);
    facts("xor", d);
    pts("xor at", d, probe, 6);
    RgnHandle far = rect_rgn(20, 20, 30, 30);
    SectRgn(a, far, d);
    facts("disjoint sect", d);
    RgnHandle left = rect_rgn(0, 0, 4, 8), right = rect_rgn(4, 0, 8, 8);
    UnionRgn(left, right, d);
    facts("two halves", d);
    printf("halves equal the square %d, square equals the union %d\n", EqualRgn(d, a), EqualRgn(a, d));
    UnionRgn(a, b, d);
    OffsetRgn(d, 2, 1);
    facts("offset union", d);
    CopyRgn(a, d);
    InsetRgn(d, 2, 1);
    facts("inset square", d);
    SetRectRgn(d, 2, 2, 6, 6);
    InsetRgn(d, -1, -1);
    facts("outset", d);
    MapRgn(a, &(Rect){0, 0, 8, 8}, &(Rect){10, 10, 14, 14});
    facts("mapped", a);
    SetEmptyRgn(d);
    facts("set empty", d);

    RgnHandle ell = rect_rgn(0, 0, 8, 4), foot = rect_rgn(0, 4, 4, 8);
    UnionRgn(ell, foot, ell);
    RgnHandle eroded = NewRgn();
    CopyRgn(ell, eroded);
    InsetRgn(eroded, 1, 1);
    facts("inset L", eroded);
    static const short lprobe[][2] = {{6, 2}, {6, 3}, {2, 6}, {3, 6}, {1, 1}, {5, 5}};
    pts("inset L at", eroded, lprobe, 6);
    printf("RectInRgn inside %d far %d\n", RectInRgn(&(Rect){1, 1, 3, 3}, ell), RectInRgn(&(Rect){20, 20, 25, 25}, ell));
    printf("RectInRgn in the notch %d touching it %d empty %d along the edge %d one pixel %d\n", RectInRgn(&(Rect){5, 5, 7, 7}, ell), RectInRgn(&(Rect){3, 5, 7, 7}, ell),
           RectInRgn(&(Rect){1, 1, 1, 3}, ell), RectInRgn(&(Rect){4, 4, 8, 8}, ell), RectInRgn(&(Rect){3, 3, 4, 4}, ell));

    RgnHandle small = rect_rgn(0, 0, 6, 3), small_foot = rect_rgn(0, 3, 3, 6);
    UnionRgn(small, small_foot, small);
    EraseRect(&all);
    PaintRgn(small);
    OffsetRgn(small, 8, 0);
    FrameRgn(small);
    OffsetRgn(small, -8, 6);
    Pattern stripes = {{0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA}};
    FillRgn(small, &stripes);
    OffsetRgn(small, 8, 0);
    PaintRgn(small);
    InvertRgn(small);
    OffsetRgn(small, -8, -6);
    qd_rows("draw", gw, 0, 0, 16, 12);
    qd_fill(gw, 0);
    EraseRgn(small);
    qd_rows("erase", gw, 0, 0, 8, 6);

    RgnHandle saved = NewRgn();
    GetClip(saved);
    facts("initial clip", saved);
    printf("clip empty %d\n", IsPortClipRegionEmpty(gw));
    EraseRect(&all);
    SetRect(&r, 2, 2, 6, 6);
    ClipRect(&r);
    PaintRect(&all);
    qd_rows("clipped", gw, 0, 0, 8, 7);
    RgnHandle vis = rect_rgn(4, 0, 16, 12), oldvis = NewRgn();
    GetPortVisibleRegion(gw, oldvis);
    facts("initial vis", oldvis);
    SetRect(&r, 0, 0, 16, 12);
    ClipRect(&r);
    EraseRect(&all);
    SetPortVisibleRegion(gw, vis);
    SetRect(&r, 2, 2, 8, 6);
    ClipRect(&r);
    PaintRect(&all);
    qd_rows("clip and vis", gw, 0, 1, 10, 6);
    RgnHandle probe_rgn = rect_rgn(0, 0, 4, 4);
    SectRegionWithPortClipRegion(gw, probe_rgn);
    facts("sect with clip", probe_rgn);
    SetPortVisibleRegion(gw, oldvis);
    SetClip(saved);
    EraseRect(&all);
    PortSize(5, 12);
    PaintRect(&all);
    PortSize(16, 12);
    qd_rows("port rect", gw, 0, 0, 8, 1);
    ClipRect(&(Rect){0, 0, 0, 0});
    printf("empty clip %d\n", IsPortClipRegionEmpty(gw));
    SetClip(saved);

    static unsigned char bits[] = {0xF0, 0x00, 0xF0, 0x0F, 0x00, 0x0F, 0x00, 0x00};
    BitMap bm;
    bm.baseAddr = (Ptr)bits;
    bm.rowBytes = 2;
    SetRect(&bm.bounds, 0, 0, 16, 4);
    RgnHandle fromBits = NewRgn();
    printf("BitMapToRegion %d\n", BitMapToRegion(fromBits, &bm));
    facts("from bits", fromBits);
    static const short bprobe[][2] = {{1, 0}, {13, 2}, {6, 1}, {1, 2}, {3, 1}, {12, 1}};
    pts("from bits at", fromBits, bprobe, 6);
    printf("BitMapToRegion 32-bit %d\n",
           BitMapToRegion(fromBits, (const BitMap *)*GetGWorldPixMap(gw)));

    Handle flat = NewHandle(0);
    RgnToHandle(ell, flat);
    RgnHandle back = NewRgn();
    HandleToRgn(flat, back);
    printf("through a handle equal %d\n", EqualRgn(back, ell));
    Handle copy = (Handle)ell;
    HandToHand(&copy);
    static const short cprobe[][2] = {{6, 2}, {6, 6}, {2, 6}};
    pts("HandToHand copy at", (RgnHandle)copy, cprobe, 3);
    printf("copy equal %d\n", EqualRgn((RgnHandle)copy, ell));

    RegionToRectsUPP upp = NewRegionToRectsUPP(print_rect);
    printf("QDRegionToRects %ld\n", (long)QDRegionToRects(ell, kQDParseRegionFromTopLeft, upp, NULL));
    DisposeRegionToRectsUPP(upp);
    return 0;
}
