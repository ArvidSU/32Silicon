// sdk: 10.6
/* QuickDraw phase 1: the graphics pen. docs/specs/quickdraw.md, "Phase 1".
   Expected output written from the documentation, not from a run:
   - Inside Macintosh: Imaging With QuickDraw (1994), ch. 1 "Images": the pen hangs below and
     to the right of the defining points; ch. 3 "The Graphics Pen": initial size (1,1), black
     pattern, patCopy; a pen of width or height 0 does not draw.
   - ch. 3 reference: PenSize, PenMode ("If you specify a source mode ... no drawing is
     performed"), PenNormal, HidePen/ShowPen (pnVis counts nesting, negative = invisible),
     GetPenState/SetPenState, LineTo, Line (calls LineTo(h+dh, v+dv)); Table 3-1 (patXor inverts
     where the pattern is black).
   - QuickdrawAPI.h: GetPortPenSize, GetPortPenMode, GetPortPenVisibility, SetPortPenSize,
     SetPortPenMode. */
#include <Carbon/Carbon.h>
#include "qd_check.h"

static void pen_line(const char *label)
{
    PenState ps;
    memset(&ps, 0x55, sizeof ps);
    GetPenState(&ps);
    printf("%s loc %d,%d size %d,%d mode %d pat %02x%02x%02x%02x%02x%02x%02x%02x\n", label, ps.pnLoc.h, ps.pnLoc.v,
           ps.pnSize.h, ps.pnSize.v, ps.pnMode, ps.pnPat.pat[0], ps.pnPat.pat[1], ps.pnPat.pat[2], ps.pnPat.pat[3],
           ps.pnPat.pat[4], ps.pnPat.pat[5], ps.pnPat.pat[6], ps.pnPat.pat[7]);
}

int main(void)
{
    GWorldPtr gw = qd_world(12, 10, 32);
    if (!gw) {
        printf("no gworld\n");
        return 0;
    }
    SetGWorld(gw, NULL);
    Rect all;
    SetRect(&all, 0, 0, 12, 10);
    EraseRect(&all);
    pen_line("initial");

    MoveTo(1, 1);
    LineTo(6, 1);
    PenSize(2, 3);
    MoveTo(8, 2);
    LineTo(8, 4);
    Point pt = {0, 0};
    GetPen(&pt);
    printf("after the thick line pen %d,%d\n", pt.h, pt.v);

    PenSize(1, 1);
    HidePen();
    printf("hidden vis %d\n", GetPortPenVisibility(gw));
    HidePen();
    ShowPen();
    MoveTo(0, 8);
    LineTo(11, 8);
    GetPen(&pt);
    printf("hidden twice, shown once: vis %d pen %d,%d\n", GetPortPenVisibility(gw), pt.h, pt.v);
    ShowPen();
    printf("shown again vis %d\n", GetPortPenVisibility(gw));

    PenMode(patXor);
    MoveTo(0, 1);
    LineTo(3, 1);
    PenNormal();
    pen_line("after PenNormal");

    MoveTo(1, 3);
    LineTo(5, 7);
    MoveTo(10, 9);
    Line(0, 0);

    PenMode(srcCopy);
    MoveTo(0, 9);
    LineTo(4, 9);
    PenNormal();

    PenSize(0, 4);
    MoveTo(0, 0);
    LineTo(11, 0);
    PenNormal();

    qd_rows("row", gw, 0, 0, 12, 10);

    PenState set = {{4, 3}, {6, 5}, patOr, {{0xFF, 0, 0xFF, 0, 0xFF, 0, 0xFF, 0}}};
    SetPenState(&set);
    pen_line("set");
    Point size = {0, 0};
    GetPortPenSize(gw, &size);
    printf("port pen size %d,%d mode %ld\n", size.h, size.v, (long)GetPortPenMode(gw));
    Point bigger = {7, 8};
    SetPortPenSize(gw, bigger);
    SetPortPenMode(gw, notPatCopy);
    pen_line("port setters");
    PenNormal();
    pen_line("normal again");
    return 0;
}
